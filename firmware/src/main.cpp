// sb20proxy ESP32 — dual-role BLE proxy (the only Arduino/NimBLE file).
//   real meter (BLE central) -> [correction] -> spoofed Stages crank (BLE peripheral) -> SB20
// Wires the platform-agnostic ProxyCore (lib/proxy) to the real BLE impls.

#include <Arduino.h>
#include <NimBLEDevice.h>
#include <new>
#include <esp_timer.h>
#include <esp_mac.h>   // esp_read_mac — the efuse base MAC the default identity derives from (#330)

#include "Config.h"
#include "ConfigStore.h"  // NVS-backed RuntimeConfig (the user's source/doubling)
#include "Correction.h"
#include "Obc.h"  // OpenBikeControl codec (encodeButtonPress) for the /obc/press Devmode hook
#include "WorkoutRuntime.h"  // live workout clock + engine (lib/proxy)
#include "PerfMonitor.h"
#include "PerfStats.h"
#include "ProxyCore.h"
#include "StatusLed.h"
#include "ble/BleCrankPeripheral.h"

#if USE_MOCK_METER
  #include "MockMeter.h"
  static sb20proxy::MockMeter meter;
#else
  #include "ble/BleMeterClient.h"
  #include "CalibrationSession.h"  // on-device meter-to-meter calibration orchestration
  #include "LoopDrain.h"           // pending-slot handoff + the ref-before-dut drain (host-tested)
  static sb20proxy::BleMeterClient meter;
  static sb20proxy::BleMeterClient refMeter;    // calibration REFERENCE (2nd BLE central; live only)
  static sb20proxy::CalibrationSession g_cal;    // the wizard's session (Idle/Collecting/Fitted)
  static bool g_calibrating = false;             // this boot is a live calibration session
  // The DUT/ref readings arrive on the NimBLE host task; g_cal is otherwise only touched from loop()
  // (the drain below + the HTTP handlers, which run inside wifi.handle()). So the notify callbacks just
  // publish the latest sample into these single-writer/single-reader slots and the loop drains them
  // into g_cal — keeping ALL g_cal access on the loop context (no cross-task race on its pairs vector).
  // CalibrationDrain also enforces ref-before-dut, which used to be a comment with nothing behind it.
  static sb20proxy::CalibrationDrain g_calDrain;
  // Set by the crank peripheral's CP-write callback when the SB20/app asks for a zero-reset (0x0C/0x10);
  // loop() drains it into meter.requestZeroOffset() so the REAL source meter (Assioma) gets zeroed —
  // off the BLE callback context, never a re-entrant central op. forward-plan §10. Coalescing: an
  // impatient double-tap forwards ONE zero, not one per write (each stalls the meter ~3.6 s).
  static sb20proxy::PendingFlag g_pendZeroReset;
#endif

#if USE_WIFI
  #include <ArduinoOTA.h>
  #include <Preferences.h>
  #include <WiFi.h>
  #include <esp_heap_caps.h>
  #include "net/WifiLink.h"
#endif

#if USE_OLED
  #include "disp/OledDisplay.h"
#endif
#if USE_LCD
  #include "LcdUi.h"              // pure head-unit UI (screens + tap routing; LCD_W x LCD_H)
  #include "WattyBird.h"          // the Easter egg: a pure power-flown Flappy core
  #include "WattyBirdRender.h"    // renders it into an LcdCanvas (blitted straight to the panel)
  #include "CompareService.h"     // #10 A/B compare seam: feed -> compare -> view + /compare JSON
  #if defined(LCD_DRIVER_CYD) && LCD_DRIVER_CYD
    #include "TouchCalRitual.h"   // pure, host-tested sequencing for the resistive touch cal
    #include "disp/CydDisplay.h"  // ILI9341/ST7789 + XPT2046 seam (ESP32-2432S028R "CYD")
  #elif defined(LCD_DRIVER_GUITION) && LCD_DRIVER_GUITION
    #include "disp/GuitionDisplay.h"  // AXS15231B QSPI + AXS15231B I2C touch (Guition JC3248W535)
  #else
    #include "disp/LcdDisplay.h"  // JD9853 LCD + AXS5106 touch seam (S3-Touch board)
  #endif
  #if defined(USE_LVGL) && USE_LVGL
    #include "ui/LvglUi.h"        // LVGL v9 UI (replaces the LcdCanvas renderer on device)
  #endif
#endif

using namespace sb20proxy;

static BleCrankPeripheral crank;
static ProxyCore proxy(meter, crank,
                       Correction{Config::CORRECTION_SCALE, Config::CORRECTION_OFFSET});

// §14 phase 4: erg-drive an FTMS trainer from the workout engine. Configured at runtime
// (cfg.trainerNameFilter, picked on the Setup screen); fed advertisers by the shared scan hub
// (live builds — mock builds never install the hub's scan callbacks, so no trainer is found).
#include "ble/FtmsErgClient.h"
static FtmsErgClient ergTrainer;
static bool g_ergConfigured = false;

// Fleet identity (#330): the name this board advertises, whether it was DERIVED from the MAC at boot
// (nothing stored) or deliberately configured, and the trainer it erg-drives — surfaced on /status and
// the ride screens so a wrong two-bike binding is visible at a glance (system-reference §7).
static std::string g_identity;
static bool g_identityDefault = false;
static std::string g_trainerName;

// OpenBikeControl fan-out (#367): every OBC Button-State message goes to BOTH transports with the same
// bytes — BLE inline (crank.notifyObc), and the mDNS/TCP consumers via a queue the loop drains, because
// presses arrive on the NimBLE host task (the shifter's notify callback) while the sockets belong to the
// loop. The queue never merges or drops a queued message (ObcApp.h, host-tested). g_obcName / g_obcId
// are this board's OBC identity (FleetIdentity.h), the same on both transports.
static std::string g_obcName;
static std::string g_obcId;
#if USE_WIFI
#include "ObcApp.h"
#include "net/ObcNet.h"
static ObcNet obcNet;
static bool g_obcNetWanted = false;  // cfg.obcEnabled at boot: the TCP transport is on with OBC
static uint16_t g_obcPort = OBC_DEFAULT_PORT;
static ObcOutbox<32> g_obcOutbox;
static portMUX_TYPE g_obcOutboxMux = portMUX_INITIALIZER_UNLOCKED;
#endif
static void obcEmit(const uint8_t* b, size_t n) {
    crank.notifyObc(b, n);
#if USE_WIFI
    if (!obcNet.up()) return;  // no network transport this boot: nothing to queue for
    portENTER_CRITICAL(&g_obcOutboxMux);
    g_obcOutbox.push(b, n);
    portEXIT_CRITICAL(&g_obcOutboxMux);
#endif
}

// "Sink the SB20's own shifter buttons -> broadcast as OBC" (obcSinkShifter). A central to the SB20's
// vendor button char (BleShifterClient) feeds each press through the pure ObcShifterSource, which emits
// OBC ButtonState messages straight to the crank's OBC notify char. Live builds only (needs the shared
// scan hub + a real central to the SB20). See code/findings/obc-protocol.md + shifter-ble-protocol.md.
#include "ObcShifterSource.h"
#include "ble/BleShifterClient.h"
static BleShifterClient shifter;
static ObcShifterSource shifterSrc;
static bool g_shifterConfigured = false;  // the SB20 central has been started this boot
static bool g_shifterEnabled = false;     // emit presses (runtime toggle from the web app)
static int16_t g_ergBias = 0;  // SB20 shifter -> local erg-target nudge (± W), clamped; applied below

// Start the SB20-shifter central (idempotent). The emit is gated by g_shifterEnabled so the web app can
// toggle sinking live (over /obc/buttons.json) without restarting the radio.
static void shifterEnsureStarted(const RuntimeConfig& cfg) {
#if !USE_MOCK_METER
    if (g_shifterConfigured) return;
    shifterSrc.setBindings(cfg.obcButtons);  // the web-configured per-button action binding
    shifter.onNotify([](const uint8_t* d, size_t n) {
        if (!g_shifterEnabled) return;  // sink toggled off — connected but silent
        shifterSrc.feed(
            d, n,
            [](const uint8_t* b, size_t m) { obcEmit(b, m); },          // OBC re-broadcast
            [](int8_t deltaW) {                                         // local erg nudge
                int v = g_ergBias + deltaW;
                g_ergBias = (int16_t)(v < -200 ? -200 : (v > 200 ? 200 : v));
            });
    });
    BleMeterClient::setShifterScanSink(&shifter);
    shifter.beginShared("Stages Bike");  // the SB20's advertised-name substring
    g_shifterConfigured = true;
    Serial.println("[shifter] SB20 central started (hunting 'Stages Bike')");
#else
    (void)cfg;
#endif
}
// Boot: start the SB20 central + enable sinking only if it's configured on.
static void shifterBegin(const RuntimeConfig& cfg) {
    if (!cfg.obcSinkShifter) return;
    g_shifterEnabled = true;
    shifterEnsureStarted(cfg);
}

// Start the erg client when a trainer is configured. Skipped on calibration boots (two meter
// centrals already share the radio there) and while the fresh-onboarding portal is up.
static void ergBegin(const RuntimeConfig& cfg) {
    if (cfg.trainerNameFilter.empty() || cfg.calibrating) return;
#if USE_MOCK_METER
    // No meter central on mock builds -> no shared scan hub; the erg client owns the scan.
    ergTrainer.begin(cfg.trainerNameFilter.c_str());
#else
    BleMeterClient::setFtmsScanSink(&ergTrainer);
    ergTrainer.beginShared(cfg.trainerNameFilter.c_str());
#endif
    g_ergConfigured = true;
    Serial.printf("[erg] trainer configured: '%s' (workout targets will drive it)\n",
                  cfg.trainerNameFilter.c_str());
}

#if USE_WIFI
static WifiLink wifi;
#include "WorkoutStore.h"            // NVS-backed workout JSON (the loaded structured workout)
#endif

#if USE_WIFI || USE_LCD
static WorkoutRuntime g_wk;          // the live workout clock the /workout screen + LCD drive
// One recursive mutex guards g_wk (+ the LCD UI state) so a screen tap and an HTTP /workout control
// never mutate the runtime concurrently. Null (no-op) until the LCD task creates it; on WiFi-only
// builds it stays null and the lock is a no-op (single-threaded access via the loop task).
static SemaphoreHandle_t g_lcdMux = nullptr;
static inline void lcdLock() { if (g_lcdMux) xSemaphoreTakeRecursive(g_lcdMux, portMAX_DELAY); }
static inline void lcdUnlock() { if (g_lcdMux) xSemaphoreGiveRecursive(g_lcdMux); }
#endif

#if USE_OLED
static OledDisplay oled;
#endif

// --- perf instrumentation (Phase A/B) -----------------------------------------
static PerfMonitor perf;
volatile uint32_t g_loopBeat = 0;  // bumped each loop AND during OTA; the stall watchdog watches it

#if USE_WIFI
static uint32_t g_rebootCount = 0;       // persisted across reboots (NVS)
static int g_resetReason = 0;            // (int)esp_reset_reason() captured at boot
static std::string g_swReason;           // why the last sw-reset happened ("loop_stall" / "")
static uint32_t g_perfWindowStartMs = 0; // for /stats window_ms (reset by /stats/reset)
static esp_timer_handle_t s_stallTimer = nullptr;

// GET /stats — fill the pure PerfStats from the real esp_* reads (the seam), render via PerfStats.h.
static std::string perfStatsJson() {
    PerfStats p;
    p.loop = perf.summary();
    p.windowMs = millis() - g_perfWindowStartMs;
    p.freeHeap = ESP.getFreeHeap();
    p.minFreeHeap = ESP.getMinFreeHeap();
    p.largestBlock = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
    p.loopStackHwm = uxTaskGetStackHighWaterMark(nullptr) * sizeof(StackType_t);  // calling = loop task
    // CPU idle %: ulTaskGetIdleRunTimeCounter() isn't linkable in this Arduino FreeRTOS build, so
    // idle_pct stays -1 and we use loops/sec (loop_count / window_ms) as the headroom proxy instead
    // (computed in perf_soak.py — fewer loops/sec under load = less headroom).
    p.rebootCount = g_rebootCount;
    p.resetReasonCode = g_resetReason;
    p.swReason = g_swReason;
    p.uptimeMs = millis();
    return renderPerfJson(p);
}

// Phase B — software loop-stall watchdog. Runs from the esp_timer task (alive even when the Arduino
// loopTask is wedged): if loop() hasn't advanced for a full period, the device is hung — record why
// (so /stats shows it after the reboot) and restart. OTA-safe: ArduinoOTA.onProgress also bumps
// g_loopBeat, so a slow OTA transfer doesn't read as a stall.
static void stallWatchdogCb(void*) {
    static uint32_t lastBeat = 0;
    static bool primed = false;
    uint32_t beat = g_loopBeat;
    if (primed && beat == lastBeat) {
        Preferences p;
        if (p.begin("sb20perf", false)) {
            p.putString("swreason", "loop_stall");
            p.end();
        }
        esp_restart();
    }
    lastBeat = beat;
    primed = true;
}
#endif  // USE_WIFI

#if USE_OLED
// Dedicated OLED task: keeps the ~94 ms I2C render OFF the hot loop. Polls the live state and only
// redraws when the 4 displayed rows actually change (render-on-change). The full-buffer I2C send
// blocks THIS task (the IDF i2c driver yields on the transfer), so loop() no longer stalls on the
// panel — the per-render cost moves off the path that services BLE/WiFi.
static void oledTask(void*) {
    std::array<std::string, 4> last = {};
    for (;;) {
        // Fill the SHARED view-model (the same RideView/ProvisionView the LCD boards fill) and
        // project it to the 4 OLED rows — one model feeds both panel families (U3). The projection
        // itself is the shared pure projectRideView(), so this panel and the LCD cannot drift.
        RideView ride;
        RideInputs ri;
        ri.out = proxy.lastOutput();
        ri.src = proxy.lastSource();
        ri.identity = g_identity;  // row 4 on the 0.96" panels: the crank id this board IS (#330)
        ri.trainerName = g_trainerName;
        ri.trainerConnected = ergTrainer.connected();
        ProvisionView prov;
        std::string ip;
        bool wifiUp = true;  // no-WiFi build: treat as connected (show power/cadence)
#if USE_WIFI
        wifiUp = wifi.isUp();
        prov.portal = wifi.inPortal();
        if (prov.portal) {
            prov.apSsid = WifiLink::apSsid();
            prov.pin = wifi.setupPin();       // shown so the rider can join the AP
        }
        ip = wifiUp ? std::string(WiFi.localIP().toString().c_str()) : std::string();
        ri.wifiUp = wifiUp;
        ri.rssi = WiFi.RSSI();
#endif
        projectRideView(ri, ride);
        auto lines = formatOledLines(prov, ride, wifiUp, ip);
        if (lines != last) {
            oled.drawLines(lines);
            last = lines;
        }
        vTaskDelay(pdMS_TO_TICKS(250));  // poll 4x/s; render only on change
    }
}
#endif  // USE_OLED

#if USE_LCD
// The LCD head-unit (S3-Touch JD9853 or the CYD's ILI9341/ST7789). The pure UI (lib/proxy/LcdUi.h)
// renders into a canvas from view structs built from live state; this task blits it over SPI +
// reads touches. Runs on core 1 so the SPI blit never competes with BLE/loop on core 0. All shared
// state (g_wk, g_lcdUi) is touched only under g_lcdMux, shared with the WiFi /workout hooks so a
// tap and an HTTP control can't race.
#if defined(LCD_DRIVER_CYD) && LCD_DRIVER_CYD
using PanelDisplay = CydDisplay;
#elif defined(LCD_DRIVER_GUITION) && LCD_DRIVER_GUITION
using PanelDisplay = GuitionDisplay;
#else
using PanelDisplay = LcdDisplay;
#endif
static PanelDisplay lcd;
static LcdUiState g_lcdUi;

// --- Watty Birds Easter egg -----------------------------------------------------------------
// Fit to this panel (172x320 S3 / 240x320 CYD). Touch = flap (desk-playable now); on the bike the
// meter's live power flies the bird. Rendered into its own canvas, blitted straight to the panel
// (bypasses LVGL while active). WATTY_DEMO=1 boots straight into the game; else toggle via `WATTY`.
#ifndef WATTY_DEMO
#define WATTY_DEMO 0
#endif
static WattyBird g_watty(wattyBirdPanelConfig());
// The game frame is allocated ON DEMAND, never in a global ctor. A full-frame 16-bit canvas is
// LCD_W*LCD_H*2 bytes = 150 KB on the CYD (240x320) — larger than any single contiguous DRAM block a
// classic ESP32 can hand out with no PSRAM. As a global it ran during do_global_ctors, `operator new`
// threw, and with -fno-exceptions in play that is std::terminate -> abort(): the CYD boot-looped
// before printing a single log line (hardware, 2026-07-25). Watty is an Easter egg; it must cost
// nothing — not memory, and certainly not a boot — unless someone actually turns it on.
static LcdCanvas* g_wbFrame = nullptr;
static volatile bool g_wattyActive = false;  // never auto-on at boot; wattySetActive() gates on memory

// Turn the game on/off, allocating (and handing back) its frame. On a board whose largest contiguous
// block can't take the frame we say so and stay off — the head-unit keeps working, minus an Easter egg.
// Returns the state actually reached, which is NOT always what was asked for.
static bool wattySetActive(bool on) {
    if (on && !g_wbFrame) {
        const size_t need = (size_t)LCD_W * LCD_H * sizeof(uint16_t);
        const size_t largest = ESP.getMaxAllocHeap();
        // Check before allocating: LcdCanvas's std::vector throws on failure, and a throw here is
        // abort(). The pre-check is what keeps a memory shortage a message instead of a reboot.
        if (largest < need + 8192) {  // 8 KB headroom so we don't leave the heap with nothing
            Serial.printf("[watty] needs %u B contiguous, largest block is %u B - staying off\n",
                          (unsigned)need, (unsigned)largest);
            g_wattyActive = false;
            return false;
        }
        g_wbFrame = new (std::nothrow) LcdCanvas();
        if (!g_wbFrame) {
            Serial.println("[watty] frame alloc failed - staying off");
            g_wattyActive = false;
            return false;
        }
    }
    g_wattyActive = on;
    if (!on && g_wbFrame) {  // hand the frame back the moment the egg is closed
        delete g_wbFrame;
        g_wbFrame = nullptr;
    }
    return on;
}
static volatile bool g_wbAuto = (WATTY_DEMO != 0);  // on-device sim-power "rider" flies the bird
static volatile int  g_wbInjectW = -1;              // WBPWR: inject a fixed sim-meter power (-1 = off)
static volatile bool g_wbShotReq = false;           // WBSHOT: dump the next rendered frame over serial

// The on-device "rider": modulate power toward the next gap centre (mirrors the host-sim autopilot),
// so a simulated power source flies the bird well for the demo + screenshots.
static int wattyAutoPower() {
    const WattyBirdConfig& cf = g_watty.cfg();
    float targetY = cf.worldH * 0.42f;
    for (const auto& p : g_watty.pipes())
        if (p.x + cf.pipeW > (float)(cf.birdX - cf.birdR)) { targetY = (float)p.gapCenterY; break; }
    float w = (float)g_watty.hoverWatts() + 1.6f * (g_watty.birdY() - targetY) + 1.5f * g_watty.vy();
    if (w < 0) w = 0;
    if (w > 360) w = 360;
    return (int)(w + 0.5f);
}

// Dump the current game frame over USB-serial as framed base64 RGB565 (captured on the host -> PNG).
static void wbB64Write(const uint8_t* d, size_t n) {
    static const char T[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    char o[4];
    size_t i = 0;
    for (; i + 3 <= n; i += 3) {
        uint32_t v = ((uint32_t)d[i] << 16) | ((uint32_t)d[i + 1] << 8) | d[i + 2];
        o[0] = T[(v >> 18) & 63]; o[1] = T[(v >> 12) & 63]; o[2] = T[(v >> 6) & 63]; o[3] = T[v & 63];
        Serial.write((const uint8_t*)o, 4);
    }
    if (i < n) {
        int rem = (int)(n - i);
        uint32_t v = (uint32_t)d[i] << 16;
        if (rem == 2) v |= (uint32_t)d[i + 1] << 8;
        o[0] = T[(v >> 18) & 63]; o[1] = T[(v >> 12) & 63];
        o[2] = rem == 2 ? T[(v >> 6) & 63] : '='; o[3] = '=';
        Serial.write((const uint8_t*)o, 4);
    }
}
static void wbDumpFrame() {
    if (!g_wbFrame) { Serial.print("\nWBSHOT none\n"); return; }  // the egg isn't running
    Serial.printf("\nWBSHOT %d %d\n", (int)LCD_W, (int)LCD_H);
    wbB64Write((const uint8_t*)g_wbFrame->px.data(), g_wbFrame->px.size() * 2);
    Serial.print("\nWBEND\n");
}
// LCD_BANDS: on no-PSRAM boards (the classic-ESP32 CYD) the full frame can't sit beside WiFi+BLE,
// so the canvas holds one horizontal band and the render loop sweeps it down the frame (the pure
// renderer is band-agnostic — proven pixel-identical by test_lcd_banded_render_matches_full).
#ifndef LCD_BANDS
#define LCD_BANDS 1
#endif
static_assert(LCD_H % LCD_BANDS == 0, "LCD_BANDS must divide LCD_H");
// The framebuffer is allocated LAZILY (first use, at runtime) — a std::vector this large in a
// global constructor runs during C++ static init, before the Arduino heap is fully ready on the S3,
// and aborts the boot. A function-local static defers it to the LCD task's first iteration.
static LcdCanvas& g_lcdFrame() {
#if LCD_BANDS > 1
    static LcdCanvas frame(LCD_H / LCD_BANDS);
#else
    static LcdCanvas frame;
#endif
    return frame;
}
static std::string g_lcdIdentity, g_lcdSource, g_lcdMeterAddr;  // captured from cfg at boot
static bool g_lcdSetupDirty = false;  // a Setup row was tapped: there is something to Save
static std::string g_lcdTrainerName, g_lcdTrainerAddr;  // FTMS trainer pick (name persisted;
                                                        // addr is session-local, for the badge)
static bool g_lcdCorrector = false;
static int16_t g_lcdHist[160] = {0};       // power-history ring for the Ride sparkline
static int g_lcdHistN = 0;
static volatile int g_lcdInjX = -1, g_lcdInjY = -1;  // synthetic tap from the serial bench console

#if defined(LCD_DRIVER_CYD) && LCD_DRIVER_CYD
// --- resistive touch calibration ritual (TouchCalRitual.h) — CYD only; the S3 is capacitive ---
// Old-school tap-the-crosshair: 4 corner targets -> per-axis least-squares fit -> NVS. Runs in
// the LCD task INSTEAD of the normal UI while active. Auto-runs on first boot (no stored cal);
// serial: CALTOUCH re-runs it, RAWTAP <rx> <ry> injects a synthetic raw press (headless twin
// test of the whole ritual), CALINFO prints the active fit.
//
// The sequencing (press debounce, dropout ride-through, blip rejection, close-out timing) is a
// pure host-tested state machine in lib/proxy/TouchCalRitual.h — see test/test_touchcal. What
// stays here is only what needs hardware: reading the film, NVS, Serial, and the raw->screen map.
static TouchCalRitual g_tcal;

// RAWTAP injection: a synthetic press fed to the ritual instead of the film. The ritual cannot
// tell the difference, which is exactly what makes the whole flow drivable headlessly.
static volatile int g_tcalInjLeft = 0;
static volatile uint16_t g_tcalInjRx = 0, g_tcalInjRy = 0;

static void touchCalSave(const TouchCalFit& f) {
    Preferences p;
    if (p.begin("sb20touch", false)) {
        p.putFloat("sx", f.sx); p.putFloat("ox", f.ox);
        p.putFloat("sy", f.sy); p.putFloat("oy", f.oy);
        p.putBool("valid", f.valid);
        p.end();
    }
}
static TouchCalFit touchCalLoad() {
    TouchCalFit f;
    Preferences p;
    if (p.begin("sb20touch", true)) {
        f.sx = p.getFloat("sx", 0); f.ox = p.getFloat("ox", 0);
        f.sy = p.getFloat("sy", 0); f.oy = p.getFloat("oy", 0);
        f.valid = p.getBool("valid", false);
        p.end();
    }
    return f;
}

// One 20 ms tick: sample (real film or injected), advance the pure ritual, then carry out
// whatever it asks for. Every branch below is I/O; no sequencing decisions are made here.
static void touchCalTick() {
    uint16_t rx = 0, ry = 0, z = 0;
    bool down;
    if (g_tcalInjLeft > 0) { down = true; rx = g_tcalInjRx; ry = g_tcalInjRy; --g_tcalInjLeft; }
    else down = lcd.readRaw(rx, ry, z);

    TouchCalTickResult r = g_tcal.tick(down, (float)rx, (float)ry, millis());

    if (r.pointIndex >= 0) {
        int tx, ty;
        touchCalTarget(r.pointIndex, tx, ty);
        Serial.printf("[tcal] point %d/%d raw=(%.0f,%.0f) target=(%d,%d)\n", r.pointIndex + 1,
                      TOUCH_CAL_POINTS, (double)r.rawX, (double)r.rawY, tx, ty);
    }

    switch (r.action) {
        case TouchCalAction::Fitted:
            lcd.setCal(r.fit);
            touchCalSave(r.fit);
            Serial.printf("[tcal] SAVED sx=%.4f ox=%.1f sy=%.4f oy=%.1f\n", (double)r.fit.sx,
                          (double)r.fit.ox, (double)r.fit.sy, (double)r.fit.oy);
            break;
        case TouchCalAction::Rejected:
            Serial.println("[tcal] fit REJECTED (taps too clustered) - retrying");
            break;
        case TouchCalAction::TestTap: {
            int x = -1, y = -1;
            lcd.rawToScreen((uint16_t)r.rawX, (uint16_t)r.rawY, x, y);
            g_tcal.setTestTap(x, y);
            break;
        }
        default:
            break;
    }
}
#endif  // LCD_DRIVER_CYD

// Fill the view structs from live proxy/meter/workout/wifi state. Called under lock.
// ---- #10 A/B meter compare — the CompareService seam (lib/proxy/CompareService.h) --------------
// main.cpp only picks the ADAPTERS; the service owns the lifecycle (feed -> rolling compare -> view
// projection -> /compare JSON). Meter A = the live source, falling back to a synthetic rider so the
// torque bands fill on a bare bench.
//
// Meter B IS FABRICATED (B := A x g_cmpRatioMilli/1000) and flagged `simulated` all the way to the
// surfaces, so they report a stand-in rather than a verdict. Feeding it the REAL second central is
// NOT a one-line swap — refMeter today (a) only connects while g_calibrating, (b) has its address
// cleared when the wizard finishes, (c) hands its reading to a single-occupancy callback the wizard
// owns, and (d) exposes no lastReading() for a pull Source to sample. Un-gate its lifecycle, make
// the callback multicast (or cache the last reading), then `CompareService(a, refMeterSource())`.
static int g_cmpRatioMilli = 1110;           // bench: B reads this/1000 of A (1.110 = real SB20 vs Assioma)
static volatile bool g_cmpShowReq = false;   // serial CMP -> jump to the Compare screen (from the LCD task)
static CompareService g_cmpSvc = []() {
    CompareService::Source ramp = rampSource();
    CompareService::Source a = [ramp](uint32_t nowMs) {
        const PowerReading r = proxy.lastSource();
        return r.power_w > 0 ? r : ramp(nowMs);
    };
    return CompareService(a, scaledSource(a, &g_cmpRatioMilli));
}();

static void buildLcdViews(LcdViews& v) {
    RideView& r = v.ride;
    RideInputs ri;
    ri.out = proxy.lastOutput();
    ri.src = proxy.lastSource();
    ri.identity = g_lcdIdentity;
    ri.trainerName = g_trainerName;
    ri.trainerConnected = ergTrainer.connected();
#if USE_MOCK_METER
    ri.meterConnected = true;
    ri.meterName = "mock meter";
#else
    ri.meterConnected = meter.connected();
    if (ri.meterConnected) ri.meterName = meter.sourceName();
#endif
#if USE_WIFI
    ri.wifiUp = wifi.isUp();
    ri.rssi = WiFi.RSSI();
#endif
    projectRideView(ri, r);  // shared with the OLED task — see UiModel.h

    r.version = std::string(Config::FIRMWARE_VERSION) + " " + Config::BUILD_SHA;  // semver + git SHA
    r.hist = g_lcdHist;
    r.nHist = g_lcdHistN;
    r.histMax = 300;
    r.freeHeap = ESP.getFreeHeap();
    r.uptimeMs = millis();
#if USE_WIFI
    v.more.ip = wifi.isUp() ? std::string(WiFi.localIP().toString().c_str()) : std::string("no wifi");
    // Captive portal up -> the LCD shows the QR onboarding screen instead of the normal UI
    v.prov.portal = wifi.inPortal();
    if (v.prov.portal) {
        v.prov.apSsid = WifiLink::apSsid();
        v.prov.pin = wifi.setupPin();
        v.prov.url = Config::SETUP_PORTAL_URL;
    }
#endif

    // #10: the Compare screen's view-model (bias by torque band). Projecting it walks the whole
    // rolling window, and this runs at 5 Hz on EVERY screen — so only pay for it when Compare is
    // actually up. tick() keeps accumulating regardless, and /compare renders straight from the
    // service, so nothing is lost by skipping the projection.
#if defined(USE_LVGL) && USE_LVGL
    if (lvglUiCurrentScreen() == LcdScreen::Compare) g_cmpSvc.fillView(v.compare);
#else
    if (g_lcdUi.screen == LcdScreen::Compare) g_cmpSvc.fillView(v.compare);
#endif

    // Workout (from the shared runtime)
    WorkoutView& w = v.wk;
    w.loaded = !g_wk.workout.segments.empty();
    w.running = g_wk.running;
    w.paused = g_wk.paused;
    w.w = w.loaded ? &g_wk.workout : nullptr;
    w.st = g_wk.state(millis());
    w.nowW = proxy.lastOutput().power_w;
    w.nowCad = proxy.lastOutput().cadence_rpm;
    w.ergConfigured = g_ergConfigured;
    if (g_ergConfigured) {
        w.ergConnected = ergTrainer.connected();
        w.ergControlled = ergTrainer.controlled();
        w.ergTarget = ergTrainer.lastSent();
    }

    // Ride's live-workout strip mirrors the workout state
    r.wkRunning = w.running;
    r.wkPaused = w.paused;
    r.wkTarget = w.st.targetW;
    r.wkRemainS = w.st.segRemainingS;

    // Setup: scanned candidates (live builds only)
    SetupView& s = v.setup;
#if !USE_MOCK_METER
    s.devices = meter.pickerCandidates();
#endif
    s.meterAddr = g_lcdMeterAddr;
    s.dirty = g_lcdSetupDirty;
    s.trainerAddr = g_lcdTrainerAddr;  // session pick (the [erg] badge); the NAME is what persists

    // More / Settings summary
    MoreView& m = v.more;
    m.mode = g_lcdCorrector ? "Corrector" : "Crank spoof";
    m.identity = g_lcdIdentity;
#if USE_MOCK_METER
    m.source = g_lcdSource;
#else
    m.source = moreSourceLabel(meter.connected(), meter.sourceName(), g_lcdSource);
#endif
    m.trainer = g_trainerName.empty() ? "not set" : g_trainerName;  // was hard-coded "not set": the
                                                                     // row never showed the configured trainer
    m.version = std::string(Config::FIRMWARE_VERSION);
    m.brightness = g_lcdUi.brightness;

    // Calibrate wizard view (live builds carry the session; bench shows the idle prompt).
    // Shared projection with GET /calibrate — see CalibrationPage.h::projectCalWizard.
#if !USE_MOCK_METER
    {
        // g_calibrating mirrors the NVS flag; reading ConfigStore here meant an nvs_open per
        // 200 ms frame (5 flash reads/s + a NOT_FOUND error log each on never-configured boards).
        CalWizardInputs ci;
        ci.calibrating = g_calibrating;
        ci.session = &g_cal;
        ci.dutConnected = meter.connected();
        ci.refConnected = refMeter.connected();
        const std::vector<SourceCandidate> cands = meter.pickerCandidates();
        ci.devices = &cands;
        // DUT/Ref selection from the LCD lands with the erg/calibrate-action PR; use the phone
        // wizard (/calibrate) meanwhile.
        projectCalWizard(ci, v.cal);
    }
#endif
}

// Execute a device-level action produced by a tap. Called under lock, on the LCD task.
static void lcdExecute(const UiAction& a, const LcdViews& v) {
    switch (a.type) {
        case UiAction::WorkoutPreset:
            if (a.index >= 0 && a.index < (int)workoutPresets().size()) {
                const std::string j = workoutPresets()[a.index].json;
                Workout w = parseWorkout(j);
                if (!w.segments.empty()) {
                    g_wk.load(w);
#if USE_WIFI
                    WorkoutStore::save(j);
#endif
                }
            }
            break;
        case UiAction::WorkoutStart:  g_wk.start(millis()); break;
        case UiAction::WorkoutPause:  g_wk.pause(millis()); break;
        case UiAction::WorkoutResume: g_wk.resume(millis()); break;
        case UiAction::WorkoutSkip:   g_wk.skip(millis()); break;
        case UiAction::WorkoutStop:   g_wk.stop(); break;
        case UiAction::WorkoutUnload:
            g_wk.unload();
#if USE_WIFI
            WorkoutStore::clear();  // else the NVS copy re-loads it on the next boot
#endif
            break;
        case UiAction::SetupScan:
#if !USE_MOCK_METER
            meter.clearCandidates();
            // Force a scan window: on a fully-connected board the shared scan has STOPPED, so
            // clearing alone left the picker empty until reboot (owner, S3 bench 2026-07-05).
            BleMeterClient::pickerScanBoost(15000);
#endif
            break;
        case UiAction::SetBrightness:
            lcd.setBrightness((uint8_t)a.index);
            g_lcdUi.brightness = (uint8_t)a.index;  // the More row reads this back (#346): without it
            break;                                  // the label stuck at 100% and every tap sent 25
#if defined(LCD_DRIVER_CYD) && LCD_DRIVER_CYD
        case UiAction::TouchCalStart:
            g_tcal.start();
            break;
#endif
        case UiAction::SetupPick: {
            const auto ds = lcdPickerList(v.setup.devices);  // MUST match the rendered list
            if (a.index >= 0 && a.index < (int)ds.size()) {
                g_lcdSetupDirty = true;
                if (ds[a.index].isFtms) {  // an erg-able trainer -> the workout's erg target
                    g_lcdTrainerName = ds[a.index].name;
                    g_lcdTrainerAddr = ds[a.index].address;
                } else {
                    g_lcdMeterAddr = ds[a.index].address;
                    g_lcdSource = ds[a.index].name.empty() ? ds[a.index].address : ds[a.index].name;
                }
            }
            break;
        }
        case UiAction::SetupSave:
            if (!g_lcdMeterAddr.empty() || !g_lcdTrainerName.empty()) {
                RuntimeConfig c = ConfigStore::load();
                if (!g_lcdMeterAddr.empty()) c.meterAddress = g_lcdMeterAddr;
                if (!g_lcdTrainerName.empty()) c.trainerNameFilter = g_lcdTrainerName;
                ConfigStore::save(c);
                Serial.println("[lcd] setup saved; rebooting to apply");
                delay(300);
                esp_restart();
            }
            break;
        // Calibrate actions are wired in the FTMS/erg PR (they need the live g_cal session).
        default: break;
    }
}

#if defined(USE_LVGL) && USE_LVGL
// LVGL variant of the LCD task: LVGL owns rendering + touch (via the driver hooks); we feed it
// fresh views at 5 Hz and drain widget-emitted UiActions into the same lcdExecute paths.
static volatile bool g_lvglDumpReq = false;  // SCREEN cmd -> dump runs in THIS task (lv not threadsafe)
static bool lvglTouchHook(int& x, int& y) {
    static int injTicks = 0;
    static int ix = 0, iy = 0;
    if (g_lcdInjX >= 0) { ix = g_lcdInjX; iy = g_lcdInjY; g_lcdInjX = -1; injTicks = 3; }
    if (injTicks > 0) { --injTicks; x = ix; y = iy; return true; }  // synthetic TAP: brief press
#if defined(LCD_DRIVER_CYD) && LCD_DRIVER_CYD
    if (g_tcal.active()) return false;  // the ritual owns the raw film; block UI clicks
#endif
    return lcd.readTouchState(x, y);
}
static void lvglFlushHook(int x1, int y1, int x2, int y2, const uint16_t* px) {
    lcd.blitArea(x1, y1, x2, y2, px);
}

static void lcdTask(void*) {
    LvglDriverHooks hooks{lvglFlushHook, lvglTouchHook};
    Serial.println("[lvgl] init...");
    lvglUiInit(hooks, LCD_W, LCD_H);
    Serial.println("[lvgl] init done");
    LcdViews views;
    uint32_t lastData = 0;
    bool wasCal = false;
#if defined(LCD_DRIVER_CYD) && LCD_DRIVER_CYD
    pinMode(0, INPUT_PULLUP);       // the CYD's BOOT button (active low)
    uint32_t bootHeldSince = 0;
#endif
    for (;;) {
#if defined(LCD_DRIVER_CYD) && LCD_DRIVER_CYD
        // BOOT button held ~1s -> start the touch-cal ritual. Touch-INDEPENDENT: this is the
        // recovery path when the film is so mis-calibrated the More->Touch cal row can't be hit.
        if (digitalRead(0) == LOW) {
            if (bootHeldSince == 0) bootHeldSince = millis();
            else if (millis() - bootHeldSince > 1000 && !g_tcal.active()) {
                Serial.println("[tcal] BOOT button held - ritual started");
                g_tcal.start();
            }
        } else {
            bootHeldSince = 0;
        }
        if (g_tcal.active()) {
            touchCalTick();
            lvglUiCalShow(g_tcal.step(), g_tcal.doneState(), g_tcal.testX(), g_tcal.testY());
            wasCal = true;
        } else if (wasCal) {
            wasCal = false;
            lvglUiCalShow(-1, -1, -1, -1);  // ritual over: restore the regular screen
        }
#endif
        // --- Watty Birds takeover: render the game instead of the UI while active ---------------
        {
            static bool wbWas = false;
            if (g_wattyActive && !wbWas) g_watty.reset(millis());  // (re)enter at the attract screen
            wbWas = g_wattyActive;
        }
        if (g_wattyActive && g_wbFrame) {
            lcdLock();
            buildLcdViews(views);
            lcdUnlock();
            int tx = 0, ty = 0;
            const bool touched = lcd.readTouchState(tx, ty);
            const int climbW = g_watty.hoverWatts() * 9 / 5;       // touch => a strong climb
            int base;                                              // the "power" flying the bird:
            if (g_wbInjectW >= 0)      base = g_wbInjectW;         //   a serial-injected sim value, or
            else if (g_wbAuto)         base = wattyAutoPower();    //   the on-device sim-power rider, or
            else                       base = views.ride.watts;    //   the real live meter power
            const int inputW = touched ? climbW : base;            // touch always overrides (hand-play)
            const uint32_t nowm = millis();
            static uint32_t wbLast = 0;
            uint32_t dt = wbLast ? (nowm - wbLast) : 33;
            wbLast = nowm;
            if (dt > 80) dt = 80;                                   // clamp scheduler hiccups
            static bool wbPrevTouch = false;
            if (g_watty.mode() == WbMode::Dead && touched && !wbPrevTouch) g_watty.start(nowm);  // retry
            wbPrevTouch = touched;
            g_watty.step(dt, inputW, views.ride.cadence);
            renderWattyBird(*g_wbFrame, g_watty);
            lcd.blit(*g_wbFrame);
            if (g_wbShotReq) { g_wbShotReq = false; wbDumpFrame(); }  // grab this exact frame
            vTaskDelay(pdMS_TO_TICKS(5));
            continue;
        }
        uint32_t now = millis();
        if (now - lastData >= 200 && !wasCal) {
            lastData = now;
            lcdLock();
            g_cmpSvc.tick(now);     // #10: accumulate one A/B sample (self-throttling)
            buildLcdViews(views);
            lvglUiUpdate(views);
            g_lcdUi.screen = lvglUiCurrentScreen();  // keep STATE/serial in sync
            g_lcdUi.rideDetails = lvglUiRideDetails();
            lcdUnlock();
        }
        UiAction a;
        while (lvglUiPollAction(a)) {
            lcdLock();
            buildLcdViews(views);
            lcdExecute(a, views);
            lcdUnlock();
        }
        if (g_lvglDumpReq) {  // serial SCREEN: dump from the LVGL thread (lv is not thread-safe)
            g_lvglDumpReq = false;
            lvglUiScreenDumpBegin();
        }
        if (g_cmpShowReq) {   // serial CMP: navigate to the Compare screen (from the LVGL thread)
            g_cmpShowReq = false;
            lvglUiShowScreen(LcdScreen::Compare);
        }
        lvglUiTick();
        {   // liveness heartbeat: proves this task is pumping (S3 stall diagnosis, 2026-07-03)
            static uint32_t hb = 0;
            if (millis() - hb >= 5000) {
                hb = millis();
                Serial.printf("[lvgl] alive scr=%d heap=%u stack=%u\n", (int)lvglUiCurrentScreen(),
                              (unsigned)ESP.getFreeHeap(), (unsigned)uxTaskGetStackHighWaterMark(nullptr));
            }
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
#else  // !USE_LVGL — the LcdCanvas renderer path
static void lcdTask(void*) {
    LcdViews views;
    uint32_t lastRender = 0;
    for (;;) {
#if defined(LCD_DRIVER_CYD) && LCD_DRIVER_CYD
        // Touch-calibration ritual: replaces the normal UI while active.
        if (g_tcal.active()) {
            touchCalTick();
            const int rows = LCD_H / LCD_BANDS;
            for (int b = 0; b < LCD_BANDS; ++b) {
                g_lcdFrame().setBand(b * rows);
                g_lcdFrame().clear();
                renderTouchCalScreen(g_lcdFrame(), g_tcal.step(), g_tcal.doneState(),
                                     g_tcal.testX(), g_tcal.testY());
                lcd.blit(g_lcdFrame());
            }
            lastRender = 0;  // force a fresh UI paint when the ritual ends
            vTaskDelay(pdMS_TO_TICKS(20));
            continue;
        }
#endif
        // 1) touch (real digitiser OR a synthetic tap injected over serial)
        int tx = -1, ty = -1;
        if (g_lcdInjX >= 0) { tx = g_lcdInjX; ty = g_lcdInjY; g_lcdInjX = -1; }
        else lcd.readTap(tx, ty);
        if (tx >= 0) {
            lcdLock();
            buildLcdViews(views);
            UiAction a = lcdHandleTap(g_lcdUi, views, tx, ty);
            lcdExecute(a, views);
            lcdUnlock();
            lastRender = 0;  // force an immediate repaint after a tap
        }
        // 2) render at ~5 Hz (or right after a tap). With LCD_BANDS>1 the canvas is one
        // horizontal slice: sweep it down the frame, rendering + blitting per band (the pure
        // renderer clips out-of-band writes, so it just re-runs per band).
        uint32_t now = millis();
        if (now - lastRender >= 200) {
            lastRender = now;
            const int rows = LCD_H / LCD_BANDS;
            for (int b = 0; b < LCD_BANDS; ++b) {
                lcdLock();
                buildLcdViews(views);
                g_lcdFrame().setBand(b * rows);
                g_lcdFrame().clear();
                lcdRender(g_lcdFrame(), g_lcdUi, views);
                lcdUnlock();
                lcd.blit(g_lcdFrame());
            }
        }
        vTaskDelay(pdMS_TO_TICKS(20));  // 50 Hz touch poll
    }
}
#endif  // USE_LVGL

// Serial bench console (headless overnight verification, no WiFi/creds needed):
//   SCREEN  -> base64(BMP) of the current frame, one line, wrapped in <BMP.. ..BMP>
//   TAP x y -> inject a synthetic touch
//   STATE   -> a compact JSON of screen + key live values
static const char kB64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
static void lcdSerialConsole() {
    static std::string line;
    while (Serial.available()) {
        char ch = (char)Serial.read();
        if (ch == '\r') continue;
        if (ch != '\n') { line += ch; if (line.size() > 64) line.clear(); continue; }
        std::string cmd = line; line.clear();
        if (cmd == "SCREEN") {
#if defined(USE_LVGL) && USE_LVGL
            // LVGL path: request a dump; the LVGL task performs it (lv is not thread-safe).
            g_lvglDumpReq = true;
        } else if (false) {
#else
            // Stream a TOP-DOWN 24bpp BMP (negative biHeight) band by band, so it works with
            // the banded no-PSRAM canvas too (no full-frame buffer is ever allocated).
            const int rowBytes = ((LCD_W * 3 + 3) / 4) * 4;
            const uint32_t dataSize = (uint32_t)rowBytes * LCD_H;
            uint8_t hdr[54] = {0};
            auto w32 = [&](int off, uint32_t v) {
                hdr[off] = v & 0xFF; hdr[off + 1] = (v >> 8) & 0xFF;
                hdr[off + 2] = (v >> 16) & 0xFF; hdr[off + 3] = (v >> 24) & 0xFF;
            };
            hdr[0] = 'B'; hdr[1] = 'M';
            w32(2, 54 + dataSize); w32(10, 54); w32(14, 40);
            w32(18, (uint32_t)LCD_W); w32(22, (uint32_t)(-LCD_H));  // negative = top-down rows
            hdr[26] = 1; hdr[28] = 24; w32(34, dataSize);
            uint32_t acc = 0; int bits = 0;
            // batch the base64 stream (per-byte Serial.write takes a UART lock each call), and
            // FEED THE LOOP-STALL WATCHDOG from the emit path — a full-screen stream blocks
            // loop() for ~30 s at 115200, well past the 15 s stall window (found on the CYD:
            // the watchdog restarted the board mid-SCREEN).
            static uint8_t obuf[512]; size_t on = 0;
            auto emit = [&](char c) {
                obuf[on++] = (uint8_t)c;
                if (on == sizeof(obuf)) { Serial.write(obuf, on); on = 0; ++g_loopBeat; }
            };
            auto put = [&](uint8_t b) {
                acc = (acc << 8) | b; bits += 8;
                while (bits >= 6) { bits -= 6; emit(kB64[(acc >> bits) & 0x3F]); }
            };
            Serial.print("<BMP");
            for (int i = 0; i < 54; ++i) put(hdr[i]);
            const int rows = LCD_H / LCD_BANDS;
            LcdViews views;
            for (int b = 0; b < LCD_BANDS; ++b) {
                // hold the lock across the band's render AND row stream: the lcdTask shares
                // this canvas and would re-band/re-render it under our feet otherwise.
                lcdLock();
                buildLcdViews(views);
                g_lcdFrame().setBand(b * rows);
                g_lcdFrame().clear();
                lcdRender(g_lcdFrame(), g_lcdUi, views);
                for (int y = b * rows; y < (b + 1) * rows; ++y) {
                    for (int x = 0; x < LCD_W; ++x) {
                        uint16_t v = g_lcdFrame().get(x, y);
                        put((uint8_t)((v & 0x1F) << 3));           // B
                        put((uint8_t)(((v >> 5) & 0x3F) << 2));    // G
                        put((uint8_t)(((v >> 11) & 0x1F) << 3));   // R
                    }
                    for (int p = LCD_W * 3; p < rowBytes; ++p) put(0);
                }
                lcdUnlock();
            }
            if (bits > 0) emit(kB64[(acc << (6 - bits)) & 0x3F]);
            if (on) Serial.write(obuf, on);
            Serial.println("BMP>");
#endif  // !USE_LVGL
        } else if (cmd.rfind("TAP ", 0) == 0) {
            int x = 0, y = 0;
            if (sscanf(cmd.c_str() + 4, "%d %d", &x, &y) == 2) {
                g_lcdInjX = x; g_lcdInjY = y;
                Serial.printf("[lcd] tap injected %d,%d\n", x, y);
            }
        } else if (cmd.rfind("TRAINER", 0) == 0) {  // TRAINER <name> -> set the erg target + reboot
            RuntimeConfig c = ConfigStore::load();   // ("TRAINER" alone clears it)
            c.trainerNameFilter = cmd.size() > 8 ? cmd.substr(8) : std::string();
            ConfigStore::save(c);
            Serial.printf("[erg] trainer filter = '%s'; rebooting\n", c.trainerNameFilter.c_str());
            delay(300);
            esp_restart();
#if USE_LCD
        } else if (cmd == "WATTY") {              // toggle the Watty Birds Easter egg
            wattySetActive(!g_wattyActive);       // may refuse (and say why) if the frame won't fit
            Serial.printf("[watty] %s\n", g_wattyActive ? "ON - tap to flap; pedal to fly" : "off");
        } else if (cmd == "WBAUTO") {             // toggle the on-device sim-power rider
            g_wbAuto = !g_wbAuto;
            Serial.printf("[watty] auto=%d\n", (int)g_wbAuto);
        } else if (cmd.rfind("WBPWR", 0) == 0) {  // inject a fixed sim-meter power ("WBPWR 200"; -1=off)
            g_wbInjectW = (cmd.size() > 5) ? atoi(cmd.substr(5).c_str()) : -1;
            Serial.printf("[watty] inject=%d\n", g_wbInjectW);
        } else if (cmd == "WBSTATE") {            // the bird's response to the power (for a scripted test)
            Serial.printf("WBSTATE y=%d vy=%d mode=%d score=%d watts=%d\n", (int)g_watty.birdY(),
                          (int)g_watty.vy(), (int)g_watty.mode(), g_watty.score(), g_watty.watts());
        } else if (cmd == "WBSHOT") {             // grab the current frame over serial (base64 RGB565)
            g_wbShotReq = true;
#endif
#if defined(LCD_DRIVER_CYD) && LCD_DRIVER_CYD
        } else if (cmd == "CALTOUCH") {           // (re)run the touch-calibration ritual
            g_tcal.start();
            Serial.println("[tcal] ritual started");
        } else if (cmd.rfind("RAWTAP ", 0) == 0) {  // synthetic raw press (headless cal test)
            unsigned rx = 0, ry = 0;
            if (sscanf(cmd.c_str() + 7, "%u %u", &rx, &ry) == 2) {
                g_tcalInjRx = (uint16_t)rx; g_tcalInjRy = (uint16_t)ry;
                g_tcalInjLeft = 8;               // ~8 pressed ticks then release
                Serial.printf("[tcal] raw press injected %u,%u\n", rx, ry);
            }
        } else if (cmd == "CALINFO") {
            const TouchCalFit& f = lcd.cal();
            Serial.printf("{\"cal_valid\":%d,\"sx\":%.5f,\"ox\":%.1f,\"sy\":%.5f,\"oy\":%.1f,"
                          "\"ritual\":%d,\"point\":%d}\n", f.valid, (double)f.sx, (double)f.ox,
                          (double)f.sy, (double)f.oy, g_tcal.active(), g_tcal.step());
        } else if (cmd == "RAWZ") {  // one raw pressure sample: is the film phantom-pressed?
            uint16_t rx = 0, ry = 0, z = 0;
            const bool down = lcd.readRaw(rx, ry, z);
            Serial.printf("{\"down\":%d,\"rx\":%u,\"ry\":%u,\"z\":%u,\"z1\":%u,\"z2\":%u}\n",
                          down, rx, ry, z, lcd.dbgZ1(), lcd.dbgZ2());
        } else if (cmd.rfind("INV ", 0) == 0) {   // live panel tweak: inversion on/off
            lcd.setInvert(cmd.back() == '1');
            Serial.println("[lcd] inversion set");
        } else if (cmd.rfind("MAD ", 0) == 0) {   // live panel tweak: MADCTL byte (hex)
            lcd.setMadctl((uint8_t)strtoul(cmd.c_str() + 4, nullptr, 16));
            Serial.println("[lcd] madctl set");
        } else if (cmd == "CALCLEAR") {           // wipe the stored cal + restart the ritual
            Preferences p;
            if (p.begin("sb20touch", false)) { p.clear(); p.end(); }
            lcd.setCal(TouchCalFit{});
            g_tcal.start();
            Serial.println("[tcal] cleared - ritual restarted");
#endif
        } else if (cmd == "STATE") {
            lcdLock();
            Serial.printf("{\"screen\":%d,\"details\":%d,\"power\":%d,\"cad\":%d,"
                          "\"wk_loaded\":%d,\"wk_running\":%d,\"wk_target\":%d,\"touch\":%d}\n",
                          (int)g_lcdUi.screen, g_lcdUi.rideDetails, proxy.lastOutput().power_w,
                          proxy.lastOutput().cadence_rpm, !g_wk.workout.segments.empty(),
                          g_wk.running, g_wk.state(millis()).targetW, lcd.touchAlive());
            lcdUnlock();
        }
#if defined(USE_LVGL) && USE_LVGL
        else if (cmd == "CMP") {                // #10: jump to the Compare screen (then SCREEN grabs it)
            g_cmpShowReq = true;                // (navigation is LVGL-only; the ratio knob below isn't)
        }
#endif
        // Guarded with the SERVICE, not the renderer: g_cmpSvc exists on every USE_LCD build, so an
        // LVGL-less one used to ship the knob's variable with no way to turn it.
        else if (cmd.rfind("CMPRATIO", 0) == 0) {  // simulated meter-B = A * ratio/1000 (demo knob)
            g_cmpRatioMilli = (cmd.size() > 8) ? atoi(cmd.substr(8).c_str()) : 1000;
            Serial.printf("[cmp] sim B ratio = %d/1000\n", g_cmpRatioMilli);
        }
    }
}
#endif  // USE_LCD

// Diagnostic breadcrumb (S3 bring-up): persist how far setup() got, so a crash/hang is pinpointed by
// dumping NVS afterwards — native-USB serial is flaky on these boards, but NVS survives the reboot.
// No-op in production (guarded by S3_DIAG, set only by the esp32s3-min diagnostic env) so a normal
// boot never spends an NVS write on it. See findings/advanced-board-s3-touch.md "bring-up status".
#if defined(S3_DIAG) && USE_WIFI
static void bootStage(const char* s) {
    Preferences p;
    if (p.begin("sb20perf", false)) { p.putString("bootstage", s); p.end(); }
    Serial.printf("[boot] %s\n", s);
}
#else
static inline void bootStage(const char*) {}
#endif

void setup() {
    Serial.begin(115200);
#if defined(ARDUINO_USB_CDC_ON_BOOT) && ARDUINO_USB_CDC_ON_BOOT
    Serial.setTxTimeoutMs(0);  // USB-CDC only: never block if no host is reading (raedian gotcha)
#endif
    delay(200);
    Serial.println("[sb20proxy] BLE crank proxy starting");
    Serial.printf("[sb20proxy] build %s  %s  %s\n", Config::FIRMWARE_VERSION, Config::BUILD_SHA,
                  Config::BUILD_TIME);  // which build is on this board (git SHA + build time)
#ifdef S3_DIAG
    for (int i = 0; i < 8; i++) { Serial.printf("[diag] alive %d heap=%u\n", i, (unsigned)ESP.getFreeHeap()); delay(250); }
    Serial.println("[diag] stage: pre-config");
#endif
    bootStage("setup-start");

#if USE_WIFI
    // Capture reboot evidence ASAP (before anything can hang): the IDF reset reason + a persisted
    // reboot counter + the sw-reset detail the stall watchdog may have left last time.
    g_resetReason = (int)esp_reset_reason();
    {
        Preferences prefs;
        if (prefs.begin("sb20perf", false)) {
            g_rebootCount = prefs.getUInt("reboots", 0) + 1;
            prefs.putUInt("reboots", g_rebootCount);
            g_swReason = std::string(prefs.getString("swreason", "").c_str());
            prefs.remove("swreason");  // consume it; only the most recent sw-reset detail persists
            prefs.end();
        }
    }
    g_perfWindowStartMs = millis();
#endif

#if USE_OLED
    oled.begin();  // bring the panel up early so it can show portal / connecting
#endif

    // Load the user's saved config FIRST (NVS, set from the web UI) so the BLE stack + crank come up
    // under the configured identity. Defaults to compile-time Config when nothing is stored.
    RuntimeConfig cfg = ConfigStore::load();
    // Identity: a STORED name is used exactly as saved (including a deliberate real-crank id for a
    // crank rescue); an ABSENT one — fresh board, --erase-nvs, a legacy line, a form saved blank — is
    // derived from this board's base MAC so no two boards, and no board and bike 1's real crank, share
    // a name by default (#330). The MAC is the seam's only contribution; the rule is host-tested
    // (FleetIdentity.h, RuntimeConfig::resolveIdentity). Same MAC the "Setup-XXXX" SSID is cut from.
    {
        uint8_t mac[6] = {0};
        esp_read_mac(mac, ESP_MAC_WIFI_STA);
        g_identityDefault = cfg.resolveIdentity(mac);
        g_obcName = defaultObcName(mac);  // "OBC-SB20-NNNN": the OBC name on BLE (devmode) + mDNS (#367)
        g_obcId = obcDeviceId(mac);       // the mDNS TXT id=
    }
#ifdef S3_DIAG
    Serial.printf("[diag] stage: config loaded, spoof=%s\n", cfg.spoofName.c_str());
#endif
#if defined(CORRECTOR_DEMO) && CORRECTOR_DEMO
    // Bench/demo only (the *-corrector-bench env): seed a CORRECTOR config so the corrector identity +
    // run-mode correction can be validated on real hardware before the calibration wizard (M4) exists.
    // A flat 1.10× curve makes the rebroadcast easy to verify (200 W in → 220 W out). Never in prod.
    cfg.mode = ProxyMode::Corrector;
    cfg.spoofName = Config::CORRECTOR_NAME;
    cfg.curve = CorrectionCurve{};
    cfg.curve.add(50.0f, 1.10f);
    cfg.curve.add(600.0f, 1.10f);
#endif
    g_identity = cfg.spoofName;
    g_trainerName = cfg.trainerNameFilter;
    Serial.printf("[cfg] identity '%s' (%s)\n", cfg.spoofName.c_str(),
                  g_identityDefault ? "derived from this board's MAC: nothing stored" : "stored");

    bootStage("pre-ble");
#ifdef S3_DIAG
    Serial.println("[diag] stage: pre-NimBLE-init");
#endif
    NimBLEDevice::init(cfg.spoofName.c_str());
#ifdef S3_DIAG
    Serial.println("[diag] stage: NimBLE-init done");
#endif  // the device name = our advertised identity
    crank.setMode(cfg.mode);                    // SPOOF crank vs CORRECTOR (own honest CPS identity)
    crank.setIdentity(cfg.spoofName, cfg.spoofSerial);  // advertised name + DIS serial
    crank.setObcEnabled(cfg.obcEnabled || cfg.obcDevmode || cfg.obcSinkShifter);  // OBC BLE service
    crank.setObcDevmode(cfg.obcDevmode);        // Devmode: advertise as the OBC controller (listener test)
    crank.setObcName(g_obcName);                // ... under this board's own OBC name
#if USE_WIFI
    // OBC over mDNS/TCP too (started in loop once WiFi is up) — but only with a press SOURCE on
    // (devmode or the shifter sink). obcEnabled alone is invisible over HTTP and no route clears it
    // (devmode/on sets it, devmode/off leaves it), so a board that once ran devmode would otherwise open
    // a socket + mDNS service after this reflash with no switch to turn it off. The two source toggles
    // are the existing, visible off-switches until /app grows the per-transport ones.
    g_obcNetWanted = cfg.obcEnabled && (cfg.obcDevmode || cfg.obcSinkShifter);
    g_obcPort = cfg.obcPort;
#endif

    // The correction between source and crank: CORRECTOR applies the fitted calibration curve
    // (DUT → reference) — and with an EMPTY curve falls through to identity (1.0×), NEVER the spoof's
    // linear scale / single-sided ×2 (those belong to SPOOF mode: a surviving R crank → total).
    Correction corr;
    if (cfg.mode == ProxyMode::Corrector) {
        corr.curve = cfg.curve;  // empty -> Correction.apply uses scale 1.0 / offset 0.0 (passthrough)
    } else {
        corr.scale = Config::CORRECTION_SCALE * (cfg.singleSidedDouble ? 2.0f : 1.0f);
        corr.offset = Config::CORRECTION_OFFSET;
    }
    proxy.setCorrection(corr);
#if !USE_MOCK_METER
    meter.setMatch(cfg.meterAddress, cfg.meterNameFilter);
    meter.setSpoofName(cfg.spoofName);  // keep the loop guard in sync with the runtime identity

    // The SB20/app's calibrate (CP 0x10) should perform a REAL zero on the source meter. The crank
    // peripheral's CP callback flags it; loop() drains it into meter.requestZeroOffset() (forward-plan §10).
    crank.setZeroResetHandler([]() { g_pendZeroReset.publish(); });

    // Calibration wiring: the DUT (primary meter) feeds the session via the proxy tap; the reference
    // (2nd central) feeds it directly. Both no-op unless a session is collecting, so this is inert in
    // normal spoof/corrector runs. On a calibration boot (cfg.calibrating, set by /calibrate/start)
    // the reference is pinned + begun and the session starts — both meters then stream into it.
    // Stash each reading (NimBLE-task context) for the loop to drain into g_cal — never touch g_cal here.
    proxy.setTap([](const PowerReading& r) { g_calDrain.publishDut(r.power_w, r.t_ms); });
    refMeter.onReading([](const PowerReading& r) { g_calDrain.publishRef(r.power_w, r.t_ms); });
    g_calibrating = cfg.calibrating;
    if (g_calibrating) {
        refMeter.setMatch(cfg.refMeterAddress, cfg.refMeterNameFilter);
        refMeter.setSpoofName(cfg.spoofName);  // never read our own crank as the reference
        g_cal.start();
    }
#endif

    // NOTE: proxy.begin() (BLE up) happens AFTER wifi.begin() below — see the portal gate there.

    Serial.printf("[sb20proxy] %s as '%s'; source=%s%s%s\n",
                  cfg.mode == ProxyMode::Corrector ? "corrector" : "spoofing", cfg.spoofName.c_str(),
                  USE_MOCK_METER ? "MOCK"
                                 : (cfg.meterAddress.empty() ? cfg.meterNameFilter.c_str()
                                                             : cfg.meterAddress.c_str()),
                  cfg.singleSidedDouble ? " (single-sided ×2)" : "",
                  USE_MOCK_METER ? "" : " [configurable]");

#if USE_WIFI
    pinMode(Config::STATUS_LED_PIN, OUTPUT);  // onboard status LED (active-low)
    bootStage("pre-wifi");
    // Join WiFi + bring up OTA and the status HTTP server. The provider renders live state
    // from the ProxyCore each request (curl http://<ip>/ — the reliable window into the C3).
    // Hostname is per-BOARD so all three head-units can sit on one LAN at once (three boards
    // named sb20proxy collide on mDNS/DHCP): C3 keeps the canonical name; CYD/S3 get suffixes.
#ifndef SB20_HOSTNAME
#if defined(LCD_DRIVER_CYD) && LCD_DRIVER_CYD
#define SB20_HOSTNAME "sb20proxy-cyd"
#elif defined(LCD_DRIVER_GUITION) && LCD_DRIVER_GUITION
// The Guition is ALSO an S3, so it would otherwise answer to sb20proxy-s3 alongside the
// Waveshare board — two boards, one mDNS name (2026-09-23). Name it by board, not by chip.
#define SB20_HOSTNAME "sb20proxy-guition"
#elif defined(CONFIG_IDF_TARGET_ESP32S3)
#define SB20_HOSTNAME "sb20proxy-s3"
#else
#define SB20_HOSTNAME "sb20proxy"
#endif
#endif
    wifi.begin(SB20_HOSTNAME,
               [identity = cfg.spoofName,
                corrector = (cfg.mode == ProxyMode::Corrector),
                sourcePin = cfg.meterAddress, sourceFilter = cfg.meterNameFilter,
                trainerName = cfg.trainerNameFilter, bleOff = cfg.bleOff]() {
        ProxyStatus s;
        s.identity = identity;   // the OUT name we advertise (stable until a reboot)
        s.identityDefault = g_identityDefault;  // derived from the MAC (nothing stored) vs configured
        s.sourcePin = sourcePin;                // the binding a two-bike room must get right (#330):
        s.sourceFilter = sourceFilter;          // which pedals, which bike, under which name
        s.trainerName = trainerName;
        s.bleOff = bleOff;                      // radio held down on purpose, not broken
        s.corrector = corrector;
#if USE_MOCK_METER
        s.mock = true;
#else
        s.sourceConnected = meter.connected();  // real BLE-central link to the meter (goal #1)
        if (meter.connected()) s.srcName = meter.sourceName();  // show which meter on the dashboard
#endif
        s.forwarded = proxy.forwarded();
        s.srcPowerW = proxy.lastSource().power_w;        // received from the meter
        s.srcCadenceRpm = proxy.lastSource().cadence_rpm;
        s.srcBalanceHalfPct = proxy.lastSource().balance_half_pct;
        s.lastPowerW = proxy.lastOutput().power_w;        // broadcast to the crank
        s.lastCadenceRpm = proxy.lastOutput().cadence_rpm;
        s.lastBalanceHalfPct = proxy.lastOutput().balance_half_pct;
        s.rssi = WiFi.RSSI();
        s.freeHeap = ESP.getFreeHeap();
        s.uptimeMs = millis();
        return s;
    });
    if (wifi.inPortal()) {
        Serial.printf("[sb20proxy] WiFi not configured; setup portal up on AP '%s' -> %s\n",
                      WifiLink::apSsid(), Config::SETUP_PORTAL_URL);
    } else {
        Serial.printf("[sb20proxy] WiFi connected; status at http://%s/\n",
                      WiFi.localIP().toString().c_str());
    }
#endif

    // BLE comes up AFTER (and only outside) the setup portal — for BOTH fresh onboarding and the
    // join-failed recovery portal. Active BLE (crank advertising, and especially the OBC/shifter
    // scan) starves the SoftAP: on the classic-ESP32 CYD it kills the data path (association + DHCP
    // squeak through, but ARP/TCP never flow), and on the ESP32-C3 the OBC-era BLE load starves the
    // AP *beacon* itself — the portal is up (OLED shows it) but never becomes visible/connectable, so
    // you can neither re-provision nor reach ride mode (2026-07-11: confirmed on a C3 sitting in the
    // join-fail portal while advertising OBC-SB20). A working portal (which offers both /setup and the
    // /wifi/off ride-mode escape) beats an auto-BLE portal you can't reach — so hold BLE off whenever
    // the portal is up. Onboarding ends in an esp_restart (/save, /forget, /wifi/off all reboot or
    // drop the radio), so BLE starts on the next boot. NimBLEDevice::init above (no adv/scan) is fine
    // — only active advertising/scanning starves the AP, which is exactly what we gate here.
    // cfg.bleOff is the second reason to hold the radio down, alongside the portal: an operator
    // parked this board quiet with POST /ble/off so another board could be tested without it
    // answering. Unlike /wifi/off it is recoverable remotely - HTTP stays up, POST /ble/on reboots
    // back into a live radio - and /status carries `ble_off` so the silence is legible.
#if USE_WIFI
    if (!wifi.inPortal() && !cfg.bleOff) {
        proxy.begin();  // crank advertises; source begins (scan, or nothing for mock)
#if !USE_MOCK_METER
        if (g_calibrating) refMeter.begin();  // 2nd central joins the shared scan
#endif
        ergBegin(cfg);  // FTMS erg drive, when a trainer is configured (§14 phase 4)
        shifterBegin(cfg);  // sink SB20 shifter buttons -> OBC, when obcSinkShifter is on
    } else {
        Serial.println("[ble] held off while the setup portal is up (starts after provisioning)");
        // Classic-ESP32 portal stability: NimBLEDevice::init above left the BT controller running, and a
        // live BT controller forces WiFi modem-sleep for coex. With no BLE traffic to keep the radio
        // awake (the portal holds advertising/scanning off), modem-sleep makes the SoftAP miss the
        // client's packets between beacons — the phone associates but can't reach 172.29.4.1 and drops
        // (a CYD-specific regression; the C3's newer core tolerates it). Fully release BT so we can turn
        // modem-sleep OFF and give the AP the radio to itself. Provisioning ends in an esp_restart, so
        // BT comes back on the next boot. (setSleep(false) with BT still up hard-faults the classic core
        // — see WifiLink's coex note — hence the deinit FIRST.)
        NimBLEDevice::deinit(true);
        WiFi.setSleep(false);
        Serial.println("[wifi] portal: BT released + modem-sleep off (stable SoftAP)");
    }
#else
    if (!cfg.bleOff) proxy.begin();  // no WiFi in this build: BLE starts immediately
    // (a bleOff board with no WiFi cannot be recovered over HTTP - USB reflash only. The flag
    //  is honoured anyway so the stored config means the same thing on every build.)
#if !USE_MOCK_METER
    if (g_calibrating) refMeter.begin();
#endif
    ergBegin(cfg);
    shifterBegin(cfg);  // sink SB20 shifter buttons -> OBC, when obcSinkShifter is on
#endif
#if USE_WIFI

    // Phase A/B: wire GET /stats + /stats/reset, and arm the loop-stall watchdog.
    wifi.setPerf(perfStatsJson, []() {
        perf.reset();
        g_perfWindowStartMs = millis();
    });
#if USE_LCD
    // GET /compare -> the #10 deep-dive payload (summary + torque bands + power×cadence grid + pairs)
    // the web Compare view renders. Locked: the LCD task ticks g_cmpSvc on its data cycle.
    wifi.setCompare([]() {
        lcdLock();
        std::string j = g_cmpSvc.json();
        lcdUnlock();
        return j;
    });
#endif
    // Source-setup UI (GET/POST /setup): pick the meter / surviving crank over WiFi, persist to NVS,
    // reboot to apply. Decoupled via hooks — the candidate list + rescan come from the live central;
    // a mock build has no sources to offer. (Trainer-field preservation for old form bodies lives
    // in the /setup/save route itself — formHasField — so the save hook is a plain persist again.)
    wifi.setConfigUi(
        []() { return ConfigStore::load(); },
#if USE_MOCK_METER
        []() { return std::vector<sb20proxy::SourceCandidate>{}; },
        [](const RuntimeConfig& c) { ConfigStore::save(c); },
        []() {});
#else
        []() { return meter.pickerCandidates(); },
        [](const RuntimeConfig& c) { ConfigStore::save(c); },
        []() {
            meter.clearCandidates();
            BleMeterClient::pickerScanBoost(15000);  // refill even when fully connected
        });
#endif
    // POST /curve: import a portable calibration profile LIVE (the shared SPA's cross-device curve
    // load). Persist to NVS, and apply to the running proxy now — in CORRECTOR mode the curve is the
    // correction; in SPOOF mode it's stored for when the device is switched to corrector (SPOOF's own
    // linear scale / single-sided ×2 stays live so the crank spoof isn't disturbed mid-ride).
    wifi.setCurveHandler([](const CorrectionCurve& curve) {
        RuntimeConfig c = ConfigStore::load();
        c.curve = curve;
        ConfigStore::save(c);
        Correction corr;
        if (c.mode == ProxyMode::Corrector) {
            corr.curve = curve;
        } else {
            corr.scale = Config::CORRECTION_SCALE * (c.singleSidedDouble ? 2.0f : 1.0f);
            corr.offset = Config::CORRECTION_OFFSET;
        }
        proxy.setCorrection(corr);
    });
    // OBC Devmode: GET /obc/press fires a virtual button — encode it (Obc.h) + notify the OBC char, so
    // an OBC listener (qz) can be driven with no shifter hardware. See code/findings/obc-protocol.md.
    wifi.setObcPressHook([](uint8_t id, uint8_t state) {
        uint8_t buf[sb20proxy::OBC_MAX_MSG];
        const size_t n = sb20proxy::encodeButtonPress(id, state, buf, sizeof(buf));
        if (n > 0) obcEmit(buf, n);  // both transports, same bytes
    });
    // /obc/buttons.json: persist the sink-enable + per-button binding, apply both live (no reboot) —
    // bindings take effect immediately; enabling starts the SB20 central in place.
    wifi.setObcButtonsHook([](bool enabled, const Sb20ButtonMap& m) {
        RuntimeConfig c = ConfigStore::load();
        c.obcSinkShifter = enabled;
        c.obcButtons = m;
        ConfigStore::save(c);
        shifterSrc.setBindings(m);   // bindings apply live
        g_shifterEnabled = enabled;  // emit gate applies live
        if (enabled) shifterEnsureStarted(c);  // start the SB20 central if it wasn't yet
    });
    // The tester /diag report's raw meter frames (the bytes we add a new meter from). Live only.
#if USE_MOCK_METER
    wifi.setDiagFrames([]() { return std::vector<std::string>{}; });
#else
    wifi.setDiagFrames([]() { return meter.recentFrames(); });

    // The meter-to-meter calibration wizard (GET /calibrate). The view reflects the live session;
    // start/save/cancel persist + reboot (the wizard moves in/out of a calibration boot). Live only.
    wifi.setScanActive([]() { return BleMeterClient::pickerScanActive(); });
    wifi.setCalibrationUi(
        []() {  // build the wizard view from the live session + meter state
            CalWizardView v;
            CalWizardInputs ci;
            ci.calibrating = ConfigStore::load().calibrating;
            ci.session = &g_cal;
            ci.dutConnected = meter.connected();
            ci.refConnected = refMeter.connected();
            const std::vector<SourceCandidate> cands = meter.pickerCandidates();
            ci.devices = &cands;
            projectCalWizard(ci, v);  // shared with the LCD frame builder
            return v;
        },
        [](const std::string& dut, const std::string& ref) -> bool {  // start: persist a calibration boot
            if (ConfigStore::load().calibrating) return false;   // already calibrating — don't discard it
            RuntimeConfig c = ConfigStore::load();
            c.calibrating = true;
            c.meterAddress = dut; c.meterNameFilter = "";       // primary meter = DUT
            c.refMeterAddress = ref; c.refMeterNameFilter = "";  // reference = ref
            ConfigStore::save(c);
            return true;
        },
        []() { return g_cal.finish(); },                         // fit the collected pairs
        [](const std::string& name) -> bool {                    // save: persist the corrector config
            if (!g_cal.fitted()) return false;                   // never ship an un-fit (1.0×) corrector
            RuntimeConfig c = ConfigStore::load();
            c.mode = ProxyMode::Corrector;
            c.spoofName = name.empty() ? std::string(Config::CORRECTOR_NAME) : name;
            c.curve = correctionToCurve(g_cal.fit());            // store the fit as a curve
            c.calibrating = false;
            c.refMeterAddress = ""; c.refMeterNameFilter = "";   // (meterAddress stays = the DUT)
            ConfigStore::save(c);
            return true;
        },
        []() {                                                   // cancel: clear the calibration marker
            RuntimeConfig c = ConfigStore::load();
            c.calibrating = false;
            c.refMeterAddress = ""; c.refMeterNameFilter = "";   // clear the stale calibration ref pins
            ConfigStore::save(c);
        },
        []() {
            meter.clearCandidates();
            BleMeterClient::pickerScanBoost(15000);  // refill even when fully connected
        });                      // scan: refresh the candidate list
#endif

    // Workout screen (GET /workout): the live engine + presets driven over the web UI. Loading is
    // live (no reboot — a workout is data, not identity) and persisted to NVS so it survives a
    // power-cycle. The FTMS erg write of g_wk's target is the next phase (bench-gated).
    {
        const std::string saved = WorkoutStore::load();
        if (!saved.empty()) g_wk.load(parseWorkout(saved));
    }
    // The /workout hooks share g_wk with the LCD task (USE_LCD builds) — take the UI mutex so an
    // HTTP control and a screen tap can never mutate the runtime concurrently. lcdLock() is a no-op
    // (null mutex) on non-LCD builds.
    wifi.setWorkoutUi(
        []() { lcdLock(); std::string j = g_wk.json(millis()); lcdUnlock(); return j; },
        [](const std::string& json) -> bool {
            Workout w = parseWorkout(json);
            if (w.segments.empty()) return false;  // reject malformed / empty
            lcdLock(); g_wk.load(w); lcdUnlock();
            WorkoutStore::save(json);
            return true;
        },
        [](const std::string& action) { lcdLock(); g_wk.control(action, millis()); lcdUnlock(); });

    ArduinoOTA.onProgress([](unsigned int, unsigned int) { ++g_loopBeat; });  // keep WD fed during OTA
    esp_timer_create_args_t wdArgs = {};
    wdArgs.callback = &stallWatchdogCb;
    wdArgs.dispatch_method = ESP_TIMER_TASK;
    wdArgs.name = "stallwd";
    if (esp_timer_create(&wdArgs, &s_stallTimer) == ESP_OK) {
        esp_timer_start_periodic(s_stallTimer, (uint64_t)Config::LOOP_STALL_WINDOW_MS * 1000);
    }
#endif

#if USE_OLED
    // Render the OLED on its own task so the I2C transfer never blocks the hot loop.
    xTaskCreate(oledTask, "oled", 4096, nullptr, 1, nullptr);
#endif

#if USE_LCD
    g_lcdMux = xSemaphoreCreateRecursiveMutex();
    g_lcdIdentity = cfg.spoofName;
    g_lcdCorrector = (cfg.mode == ProxyMode::Corrector);
    g_lcdMeterAddr = cfg.meterAddress;
    g_lcdTrainerName = cfg.trainerNameFilter;  // (addr fills in when the scan sees it)
    g_lcdSource = cfg.meterAddress.empty() ? cfg.meterNameFilter : cfg.meterAddress;
    g_lcdUi.brightness = 100;
    bootStage("pre-lcd");
    lcd.begin();
    bootStage("post-lcd");
    if (WATTY_DEMO) wattySetActive(true);  // demo build boots into the egg — after the heap exists
#if defined(LCD_DRIVER_CYD) && LCD_DRIVER_CYD
    Serial.printf("[lcd] CYD %dx%d up (%d band%s); touch(XPT2046)=%s\n", LCD_W, LCD_H, LCD_BANDS,
                  LCD_BANDS > 1 ? "s" : "", lcd.touchAlive() ? "alive" : "DEAD");
    {   // stored touch calibration -> apply; none yet -> run the tap-the-crosshair ritual
        TouchCalFit f = touchCalLoad();
        if (f.valid) {
            lcd.setCal(f);
            Serial.printf("[tcal] loaded sx=%.4f ox=%.1f sy=%.4f oy=%.1f\n", (double)f.sx,
                          (double)f.ox, (double)f.sy, (double)f.oy);
        } else if (lcd.touchAlive()) {
            Serial.println("[tcal] no stored calibration - entering the ritual (CALTOUCH re-runs)");
            g_tcal.start();
        }
    }
#elif defined(LCD_DRIVER_GUITION) && LCD_DRIVER_GUITION
    Serial.printf("[lcd] AXS15231B %dx%d QSPI up; touch(AXS15231B)=%s\n", LCD_W, LCD_H,
                  lcd.touchAlive() ? "alive" : "DEAD");
#else
    Serial.printf("[lcd] JD9853 %dx%d up; touch(AXS5106)=%s\n", LCD_W, LCD_H,
                  lcd.touchAlive() ? "alive" : "DEAD");
#endif
    // Render on core 1 so the SPI blit never competes with BLE on core 0. Priority 1 = SAME as
    // the Arduino loop task: at prio 2 the render loop preempted loop()'s WebServer sends
    // mid-response and multi-KB pages stalled on the classic core (CYD, 2026-07-04).
    xTaskCreatePinnedToCore(lcdTask, "lcd", 12288, nullptr, 1, nullptr, 1);
#endif
    bootStage("setup-done");
}

void loop() {
    ++g_loopBeat;                       // feed the stall watchdog (Phase B)
#ifdef S3_DIAG
    { static uint32_t hb = 0; if (millis() - hb >= 1000) { hb = millis();
        Serial.printf("[diag] loop alive t=%lus\n", (unsigned long)(millis() / 1000)); } }
#endif
    perf.sample(esp_timer_get_time());  // record this loop's period (Phase A)
    proxy.loop();

    // §14 phase 4: feed the workout engine's live target into the FTMS erg client. The client
    // dedups + rate-limits its control-point writes; we just keep desired power current. A
    // stopped/paused workout sets 0 W (the trainer drops resistance rather than holding stale).
    if (g_ergConfigured) {
#if USE_WIFI || USE_LCD  // g_wk (the workout engine) only exists on these builds
        static uint32_t ergSyncMs = 0;
        const uint32_t nowMs = millis();
        if (nowMs - ergSyncMs >= 500) {
            ergSyncMs = nowMs;
            lcdLock();
            const bool running = g_wk.running && !g_wk.paused;
            const int16_t target = running ? g_wk.state(nowMs).targetW : -1;
            lcdUnlock();
            int desired = target > 0 ? target : 0;
            if (running) { desired += g_ergBias; if (desired < 0) desired = 0; }  // SB20 shifter bias
            ergTrainer.setDesiredPower((int16_t)desired);
        }
#endif
        ergTrainer.loop();
    }
    if (g_shifterConfigured) shifter.loop();  // service the SB20-shifter central (sink -> OBC)
#if !USE_MOCK_METER
    if (g_calibrating) {
        refMeter.loop();  // service the 2nd central during a calibration session
        // Drain the meters' stashed readings into g_cal HERE (loop context), before wifi.handle()
        // reads it — CalibrationDrain applies ref first so the accumulator has a reference when the
        // DUT sample pairs.
        g_calDrain.drain(g_cal);
    }
    // Drain a pending zero-reset: the SB20/app asked our spoof to calibrate -> forward a REAL zero to the
    // source meter HERE in loop() (off the CP-write callback, so no re-entrant central BLE op).
    if (g_pendZeroReset.take()) {
        meter.requestZeroOffset();
    }
#endif

#if !USE_MOCK_METER
    // Meter just dropped -> clear the last readings so the OLED / /stats don't show stale numbers
    // (source already flips to "searching"; this stops a stale power_w lingering alongside it).
    // FallingEdge fires once per transition — not every loop while disconnected, and not on a boot
    // that starts disconnected (LoopDrain.h, host-tested).
    static FallingEdge meterDropped;
    if (meterDropped.update(meter.connected())) proxy.reset();
#endif

#if USE_WIFI
    wifi.handle();  // service HTTP + OTA, promote to healthy

    // OBC over mDNS/TCP (#367): only when OBC is enabled (default off), started once the station link
    // is up (never in the setup portal), then serviced each pass: accept / read app messages / status,
    // and drain the press queue to every consumer in order.
    if (g_obcNetWanted && !obcNet.up() && wifi.isUp() && !wifi.inPortal())
        obcNet.begin(g_obcPort, SB20_HOSTNAME, g_obcName, g_obcId);
    if (obcNet.up()) {
        obcNet.loop();
        uint8_t m[OBC_MAX_MSG];
        size_t n = 0;
        while (true) {
            portENTER_CRITICAL(&g_obcOutboxMux);
            const bool got = g_obcOutbox.pop(m, n);
            portEXIT_CRITICAL(&g_obcOutboxMux);
            if (!got) break;
            obcNet.send(m, n);
        }
    }

    // Onboard status LED: fast blink = setup portal / joining, slow pulse = connected.
    const LinkState ls = wifi.isUp() ? LinkState::Connected : LinkState::Searching;
    digitalWrite(Config::STATUS_LED_PIN, StatusLed::lit(ls, millis()) ? LOW : HIGH);  // active-low
#endif

    // (OLED / LCD render on their own tasks — see oledTask / lcdTask — so neither blocks this loop.)

#if USE_LCD
    lcdSerialConsole();  // headless bench window: SCREEN / TAP x y / STATE over USB serial
    // sample the broadcast power into the Ride sparkline ring at ~2 Hz
    static uint32_t lastHist = 0;
    if (millis() - lastHist >= 500) {
        lastHist = millis();
        const int N = (int)(sizeof(g_lcdHist) / sizeof(g_lcdHist[0]));
        if (g_lcdHistN < N) g_lcdHist[g_lcdHistN++] = proxy.lastOutput().power_w;
        else {
            memmove(g_lcdHist, g_lcdHist + 1, (N - 1) * sizeof(g_lcdHist[0]));
            g_lcdHist[N - 1] = proxy.lastOutput().power_w;
        }
    }
#endif

#if USE_MOCK_METER
    // Drive the mock source at 1 Hz with a gentle 100..300..100 W ramp so the spoofed
    // crank can be witnessed on a phone/Garmin with no real meter present.
    static uint32_t last = 0;
    static int t = 0;
    uint32_t now = millis();
    if (now - last >= 1000) {
        last = now;
        t = (t + 1) % 40;
        int p = 100 + (t < 20 ? t : 40 - t) * 10;
        meter.emit((int16_t)p, 85, now);
        Serial.printf("[proxy] mock=%dW -> crank=%dW\n", p, proxy.lastOutput().power_w);
    }
#endif
    delay(5);
}
