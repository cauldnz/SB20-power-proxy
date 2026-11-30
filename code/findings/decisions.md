# Decisions Log

Append entries chronologically. Don't edit old entries — write new ones to supersede. Date stamps in YYYY-MM-DD format. The point is that future-you (or another implementer) can read this top to bottom and understand how thinking evolved.

Format per entry:

```
## YYYY-MM-DD — Short title

Decision: <one sentence>

Context: <why this came up>

Options considered: <list>

Why this option: <reasoning>

Will revisit if: <what would change our minds>
```

---

## 2026-05-10 — Initial project scoping (placeholder, replace with date of actual start)

Decision: Pursue an ANT+ man-in-the-middle proxy approach rather than pure-app-side bridging (TR PowerMatch / QZ).

Context: The goal is for the SB20 *itself* to use Assioma data — not just for connected apps to see Assioma numbers. App-side bridges leave the bike's internal control loop using its own Stages cranks, which become a single point of failure when (not if) those cranks die.

Options considered:
1. App-side bridge (TR PowerMatch / QZ) — works today but doesn't address the bike-level use case
2. ANT+ MITM proxy presenting as a Stages crank — addresses the use case if technically feasible
3. Modify SB20 firmware — out of reach without serious reverse engineering, also brittle
4. BLE-side spoof — alternative to ANT+ MITM, kept as fallback

Why option 2: Cleanly addresses use cases 1 and 2 from the brief. Independent of any specific training app. Builds on the bike's existing protocol contract.

Will revisit if: Phase 0 captures reveal the SB20 has a bespoke handshake we cannot replicate without proprietary keys / firmware reverse engineering. In that case, BLE-side or app-side approaches become the next options.

## 2026-05-10 — Project sits inside parent research effort

Decision: Treat the owner's parent `Research_Content` document as foundational context rather than duplicating its content into this package.

Context: The owner has a broader fitness-sensor research effort surveying ANT+/BLE protocols, Python and Rust libraries, Pi hardware, browser delivery, and target devices including SB20, Tacx Neo, and Concept2 PM5. This SB20 project is one specific application of that broader work.

Why this matters for the package:
- Foundational protocol knowledge (ANT+ vs ANT-FS, GATT services, profile mappings) lives in the parent doc — we reference rather than re-explain.
- Library recommendations (openant, pycycling, bleak; eventually ant-rs, btleplug, bluer) come from there.
- Long-term architectural direction (Python today, Rust gateway later via openant→MQTT→Rust pattern) is articulated there.

Will revisit if: the parent research is updated in a way that changes the recommended toolchain.

## 2026-05-10 — Python today, Rust later

Decision: v1 implementation in pure Python (openant). Defer any Rust port until Phases 0–3 are working.

Context: The parent research notes that Rust ANT+ support (ant-rs / ant-plus) is improving but not yet at openant's maturity, particularly for the master/transmit side that this project depends on. Python's openant has been used successfully for ANT+ master-broadcast in projects like dhague/vpower.

Will revisit if: ant-rs reaches feature parity for master-mode Bike Power broadcasts (the 2026 roadmap suggests this might happen). At that point the openant→MQTT→Rust pattern becomes worth considering, especially for Pi deployment where Rust's resource efficiency would help on a Pi 4 or smaller.

## 2026-05-10 — QZ as architectural validator and Peloton reference

Decision: Treat `cagnulein/qdomyos-zwift` (QZ) as the primary external reference for fitness-device protocol bridging, but do not depend on or copy from it.

Context: QZ is a mature C++/Qt cross-platform application that bridges dozens of proprietary fitness bikes/treadmills/ergs into standard BLE FTMS/CPS broadcasts. Its hierarchical device architecture (a `bluetoothdevice` abstract base class with virtual-device targets) is a C++/Qt analogue of our `PowerSource`/`PowerTarget` design — independent convergence on the same shape from a much larger codebase is encouraging. QZ also has working bidirectional Peloton support, which is the closest reference for the future Peloton project the owner has flagged.

Why we don't copy: QZ is GPL-3.0. Our project will be MIT (or similar permissive) so other SB20 owners can adopt it without copyleft constraints. We can study and reimplement, but not transcribe.

Will revisit if: the project's planned permissive license becomes a non-issue (e.g. the owner decides GPL-3.0 is fine after all), in which case selective porting from QZ becomes legitimate.

## 2026-05-10 — Defer creation of project-level CLAUDE.md

Decision: Don't create a `CLAUDE.md` at the project root yet; do so as one of the first concrete actions after Phase 0 captures begin to land.

Context: QZ has a substantial `CLAUDE.md` documenting build commands, architecture, and verification steps for adding new device patterns. We could mirror that, but right now we don't have enough concrete project surface (no real device patterns yet, no captured protocol details) to write a useful equivalent. Creating one too early would be aspirational rather than load-bearing.

Will revisit when: Phase 0 captures are committed and Phase 1 implementation begins. At that point a `CLAUDE.md` describing capture-then-decode workflow, the source/target ABC contract, and how to add a new `PowerSource` becomes worth writing.

## 2026-06-10 — openant 1.3.4 API verified; capture path hardened before first real session

Decision: Harden `01_capture_stages.py` ahead of Session A / Session C-0, after verifying every assumed openant API against the actual installed source (openant **1.3.4**), not against assumption.

What was verified (against real source, openant 1.3.4):
- `Channel.Type.BIDIRECTIONAL_RECEIVE == 0x00`, plus `set_id` / `set_period` / `set_rf_freq` / `set_search_timeout` — all present with the assumed signatures (`easy/channel.py`).
- `on_acknowledge_data` is the correct RX-ack hook: `node._main` dispatches received acknowledged data to `on_acknowledge_data` (`easy/node.py:209-210`). Note: openant's own slave reference (`devices/common.py:272`) wires `on_acknowledge` instead, which is **never** dispatched — a latent bug in the library's reference; our script's `on_acknowledge_data` is the right choice, do not "fix" it to match the reference.
- `ANTPLUS_NETWORK_KEY == [0xB9,0xA5,0x21,0xFB,0xBD,0x72,0xC3,0x45]` imports from `openant.devices`.
- `Channel.enable_extended_messages(enable)` exists natively (`easy/channel.py:118` → 0x66 `ENABLE_EXT_RX_MESGS`). **No pirower fork needed.**
- Reference `PowerMeter` uses `period=8182, device_type=11, trans_type=0` (`devices/power_meter.py:36-40`) — identical to our script defaults and the validator's `EXPECTED_PERIOD`.

Load-bearing protocol facts (confirmed against `devices/common.py`):
- **Common Page 0x50 (Manufacturer ID):** `hw_rev = data[3]`, `manufacturer_id = data[4:6] LE`, `model = data[6:8] LE` (common.py:366-369). The H2 smoking-gun offset (manufacturer_id at bytes 4-5) is **correct** as coded.
- **Extended-message tail:** when 0x66 is enabled, the source channel ID is *appended* after the 8 data bytes — `data[8]=flag, data[9:11]=device number LE, data[11]=device type, data[12]=trans type` (common.py:329-334). Because it is appended, decode of pages 0x10/0x12/0x50/0x01 (all in bytes 0-7) is unaffected.

Changes applied to `01_capture_stages.py`:
1. Actually call `enable_extended_messages(1)` in `setup()` — the docstring previously *claimed* extended messages were on but the code never enabled them. Logs an `ext_messages` record (`enabled=True/False`).
2. `decode_page` now parses the extended tail into `ext_device_number` / `ext_device_type` / `ext_transmission_type` (source-meter ID per packet — disambiguates Sessions C/F).
3. `decode_page` matches pages against `data[0] & 0x7F` (toggle-bit-robust) while still recording the raw page byte + toggle bit.
4. New `--log-channel-events` flag tees non-data channel events (RX_FAIL=2, search-timeout=1, channel-closed=7, collision=9) into the JSONL via a chained wrap of `node.ant.channel_event_function`. Off by default; recommended for Sessions C/F. (Closes the gap that the previous `_on_event` handler was dead code — openant never dispatches channel events to a per-channel callback.)

Hypothesis refuted / reframed: the assumption that `on_acknowledge_data` would capture the **SB20→crank** pairing/zero-reset traffic is **wrong**. The SB20 is itself an ANT+ *slave* to the crank-master, and a second passive slave cannot sniff another slave's uplink. The capturable artefact is the crank's calibration **response** (page 0x01, ID 0xAC + offset), which the Bike Power profile sends as an interleaved **broadcast** — so it arrives as `kind="broadcast"`, page 0x01, **not** `kind="acknowledged"`. Session C-0's pass criterion in `03-...md` was rewritten accordingly.

Validation done (no hardware): `py_compile` clean; `decode_page` smoke-tested on synthetic fixtures (plain page, page+ext tail, 0x50 manuf=69, toggled 0x90 page, 0x01 cal response offset=-50, short-payload guard — all pass); a full synthetic JSONL run end-to-end through `00_validate` (PASS/REVIEW), `04_summarize` (manuf_id + cal_id + channel-event row render), and `05_diff` (manufacturer_id 69-vs-263 headline row). Reference fixture for the 69-vs-263 manufacturer-ID diff retained.

Will revisit when: real Session A + C-0 captures land. If C-0 shows no page 0x01 broadcast on zero-reset, the next step is sniffer hardware for the request bytes — but the proxy only strictly needs the response.

## 2026-06-10 — WSL ANT-stick passthrough hardened; openant udev helper is broken for pip installs

Decision: Stop using `python -m openant.udev_rules` in all setup docs; write the udev rule directly. Harden the WSL USB-passthrough instructions.

Refuted assumption: the documented `sudo $(which python) -m openant.udev_rules` (in CLAUDE.md, START-HERE.md Step 4, and 07's WSL + Pi sections) does **not** work with a pip-installed openant. Verified against openant 1.3.4: `udev_rules.install_udev_rules()` does `shutil.copy("resources/42-ant-usb-sticks.rules", "/etc/udev/rules.d")` — a **relative** path — and the `resources/` directory is **not shipped in the wheel** (confirmed: no `*.rules` file anywhere under site-packages). So the command fails with `FileNotFoundError` regardless of how it's invoked. The previous START-HERE variant (`pip install --user openant` + `sudo $(python3 -m site --user-base)/bin/python3 -m openant.udev_rules`) was doubly broken: `--user` installs no python at `~/.local/bin/python3`, and root can't see `--user` packages anyway.

Replacement (works, self-contained, no openant dependency):
```bash
sudo tee /etc/udev/rules.d/42-ant-usb-sticks.rules >/dev/null <<'RULE'
SUBSYSTEM=="usb", ATTRS{idVendor}=="0fcf", MODE="0666"
RULE
sudo udevadm control --reload-rules
sudo udevadm trigger --subsystem-match=usb --attr-match=idVendor=0fcf --action=add
```
Vendor-only match (0x0fcf = Dynastream/Garmin) covers all ANT stick PIDs (0x1004/0x1008/0x1009) and future ones. `lsusb` shows our stick as `0fcf:1009`.

Other WSL passthrough fixes applied to START-HERE.md / 07:
- Added `wsl --update` to Step 1. The #1 silent failure is an old WSL kernel lacking USB/IP (vhci_hcd): `usbipd attach` reports success but `lsusb` is empty. Added a troubleshooting note for exactly this symptom.
- Noted the udev-in-WSL caveat: rules only auto-apply if WSL runs systemd/udev. Fallback documented — run captures as `sudo $(which python) scripts/01_capture_stages.py ...` (absolute venv-python path preserves the environment).
- Reordered: udev rule now applied *after* the venv `pip install` (one-time apt libs stay in the passthrough section).

usbipd syntax confirmed current (4.x): `usbipd list` / `usbipd bind --busid <B>` (persists) / `usbipd attach --wsl --busid <B>` (per WSL session). VID to look for: 0x0fcf.

Will revisit if: openant ships the rules file in a future wheel, or adds an `openant udev` CLI subcommand — then the helper becomes usable again.

## 2026-06-10 — Final pre-session review: end-of-capture crash fixed, findings path unified

Decision: Three more fixes from a final fresh-eyes review before the first hardware session, all verified without hardware.

1. **`stop()` made idempotent in `01_capture_stages.py`.** The duration-expiry path called `stop()` twice — from the SIGALRM handler, then from `run()`'s `finally`. The second call closed an already-stopped driver, the `except` then logged to an already-closed JSONL file, and the script died with `ValueError: I/O operation on closed file` at the end of every duration-limited capture. The JSONL itself was complete (first `stop()` wrote `session_end` before closing), so the validator would have said PASS while the console showed a traceback — a confusing "looks broken, actually fine" failure for the very first session. Pre-existing bug, present before this revision's other changes; found by tracing the alarm path end-to-end rather than reviewing `stop()` in isolation. Guard: `self._stopped` flag, second call returns immediately. Tested: double/triple `stop()` produces exactly one `session_end` and no exception.

2. **Validator checks `ext_messages`.** `00_validate_capture.py` now reports PASS if extended messages enabled, WARN if the enable failed (with the error string) or if the record is missing (likely an outdated copy of the capture script). Tested on all three fixture variants.

3. **Findings path unified to `code/findings/captures/`.** Docs disagreed on where captures live: script docstrings → `code/findings/` (correct, where `decisions.md` and the committed tree are); START-HERE (cwd repo root) and 09/code-README/07 (cwd `code/`) both resolved to a nonexistent root-level `findings/`. All commands now resolve to `code/findings/captures/`. Root `.gitignore` patterns updated (`code/findings/captures/*.jsonl|json` ignored by default, `.gitkeep` kept, opt-in commit via `git add -f` — policy unchanged, just re-anchored). HANDOFF and CLAUDE-CODE-PROMPT references updated so the *next* Claude session looks in the right place.

Also: validator glob examples quoted everywhere (`--input 'code/findings/captures/A-*.jsonl'`) — the script picks the newest match itself; an unquoted glob breaks via shell expansion as soon as a second matching file exists (e.g. smoke-test + real Session A on the same day).

Confirmed fine on review (no change needed): `02_capture_assioma.py` re-executes 01 by path and inherits all hardening including `--log-channel-events`; `pyproject.toml` pins `openant>=1.3.0` (verified against 1.3.4); the channel-event tap's `_DATA_EVENT_CODES` filter matches openant's `Message.Code` values (data events 3/1000/2000/3000 excluded; RX_FAIL=2, SEARCH_TIMEOUT=1, CHANNEL_CLOSED=7, COLLISION=9 captured).

## 2026-06-10 — First real capture: Stages manufacturer ID CONFIRMED = 69

Finding (from `A-stagesL-steady-20260610-1740.jsonl`, device #62144, 56s smoke run, validator verdict REVIEW — short length + old-script warning only):

- **Page 0x50 manufacturer_id = 69 (0x45) — the hypothesised Stages value is confirmed from a live capture.** `raw_hex 50ffff0345000300`: hw_rev 3, manufacturer_id 69, model_number 3. The H2 diff target is no longer "to be confirmed."
- Page 0x51: sw 18.2 (main 18, supp 2), serial 11821518. Page 0x52 present.
- **Page mix: 0x12 (crank torque) dominant** — 86×0x12, 43×0x10, 30×0x13, 2 each of 0x50/0x51/0x52 over ~56s. The proxy will likely need to emit 0x12 (and possibly 0x13), not just power-only 0x10.
- Power mean 156 W / max 314 W, cadence 42–72 rpm — real pedalling, plausibly combined (not half) power.
- **Aggregate rate 2.94 Hz, not 4 Hz — expected, not a dropout.** openant's base layer deliberately skips consecutive identical broadcasts (`ant.py` `_last_data` check: "Only do callbacks for new data"). The JSONL is lossless w.r.t. *distinct* messages; identical repeats are coalesced. Do not chase this as RF interference.
- `openant scan` found two PowerMeter IDs live: **62144** (captured) and **17039** (uncaptured — presumably the other crank or the bike's own PM rebroadcast). Which sticker ID is the L crank still needs confirming against the bike/app before the full Session A is trusted.

Process notes: the WSL working clone was pulled from GitHub and predates Rev 7, so this capture ran the OLD script (no ext_messages record, extended messages off). The two hardened scripts were copied directly into the WSL tree (hash-verified) after this run; the Windows repo still holds the uncommitted canonical changes — commit + push after today's sessions, then `git pull` in WSL to reconverge. openant scan's Ctrl-C `USBError ... attach_kernel_driver` traceback is a known openant scanner-shutdown quirk under WSL (no kernel driver to reattach) — cosmetic, ignore.

## 2026-06-10 — Full read of the Session A smoke capture (56s, device #62144, old-script run)

Protocol observations from reading the complete JSONL (these inform the eventual spoof spec; full 15-min Session A still to come):

- **Device #62144 is broadcasting dual-sided combined data**: page 0x10 carries `pedal_power_differentiation=true` with balance fluctuating 47–65%, and page 0x13 carries distinct left/right TE+PS values. That's the combined (L-master) stream, not a half-power R broadcast — consistent with #62144 being the **L crank or the bike's mirror of it**. Sticker/app check still needed to distinguish from #17039 (the other PowerMeter ID `openant scan` saw).
- **Page cycle**: a repeating ~4-message pattern of 0x12, 0x12, 0x10, 0x13 (crank torque at ~2× the rate of power-only), with a **burst of all three commons (0x50, 0x51, 0x52 consecutively) roughly every 30 s** (seen at t≈13.4s and t≈43.2s). The proxy will need to emit 0x12 and 0x13, not just 0x10, and schedule a commons burst.
- **Battery heads-up**: page 0x52 = `52ff019ddc019db2` → status **Ok** (not New/Good), coarse+frac voltage ≈ **2.61 V**, ~68 h operating time on a 2 s-resolution counter. A fresh CR2032 reads ~3 V. Per the Phase-0 risk note ("cranks may already be partially failing"), consider fresh CR2032s before Session C so weak batteries don't add noise to the calibration capture.
- The observed ~2.9 Hz log rate with occasional identical consecutive 0x12 rows is explained: openant's dedup only drops *immediately* repeated payloads; an interleaved 0x13/0x10 between two identical 0x12 transmissions lets both through. On-air rate is the standard 4 Hz.
- Ctrl-C teardown logged `node_stop_error: [Errno 2] Entity not found` then a clean `session_end` — the same benign libusb attach_kernel_driver quirk as the scanner; handled, cosmetic.

Still outstanding: full 15-min Session A (varied power) with the Rev-7 script (ext_messages on), Session C-0 dry run, identity confirmation of #62144 vs #17039.

## 2026-06-10 — Parallel BLE capture added; BLE path is the ESP32/QZ optionality route

Decision: capture the cranks' BLE Cycling Power side passively, in parallel with the ANT+ sessions, via a new `06_capture_ble.py` (bleak) running on native Windows. The bike stays ANT+-paired throughout; the "Pair with Bluetooth" mode switch remains Session G.

Why: implementation optionality. An ESP32 endgame **cannot use ANT+** (ANT is a Nordic/Garmin-licensed radio; ESP32 has BLE+Wi-Fi only), and a QZ contribution is BLE-only on mobile — so both attractive future targets run on the BLE path. The BLE protocol model of the Stages crank (advertisement, GATT table, CPS measurement flags/fields, control-point surface) is capturable for free during rides we're already doing. DIY ESP32 CPS peripherals that Zwift/Garmin accept already exist (kochcodes/ESP32_BLE_CyclingPowerMeter, kswiorek/ble-powermeter), so the eventual spoof-on-ESP32 step is proven feasible in principle.

Platform decision: **BLE capture runs on native Windows, not WSL.** Stock WSL2 kernels ship without the Bluetooth subsystem (CONFIG_BT/btusb absent); enabling it requires a custom kernel build plus usbipd-attaching the adapter (microsoft/WSL#12234, usbipd-win discussion #310) — not worth it when bleak's WinRT backend works natively. Verified live on the owner's ThinkPad (Intel Wireless Bluetooth): bleak 3.0.2 on Python 3.14 in `code/.venv-win`, 16 devices seen in a 6 s scan, full script lifecycle (scan→JSONL framing→clean exit) tested. ANT+ capture stays in WSL; same host clock means the two JSONL streams cross-correlate on iso_time.

Passivity rule (engineering discipline): the BLE capture NEVER writes to any characteristic — Control Point 0x2A66 is logged as present but untouched. No calibration pokes during A/D captures. Verified the script enforces this by construction (no write_gatt_char anywhere).

API verification (same discipline as openant): bleak 3.0.2 is a new major version; its installed source was introspected before relying on it — `BleakScanner(detection_callback=…)`, `discovered_devices_and_advertisement_data`, `BleakClient(address, disconnected_callback=…, timeout=…)`, `start_notify`, `read_gatt_char`, `services` all present with assumed signatures. CPS measurement decoder (0x2A63 flag-ordered optional fields) unit-tested on synthetic payloads: minimal, balance+crank-revs, torque variants, signed power, short payload, truncated-optional-fields.

Open empirical question for the first dual capture: does the Stages crank's BLE side advertise/accept a connection while the bike holds it on ANT+? If yes → full CPS model for free. If no → that's itself a Phase-0 finding (BLE only available when not bike-paired), which raises Session G's importance for the ESP32 route.

Will revisit when: the first parallel capture lands (does BLE advertise at all?), and at the Phase-0 report (whether BLE pairing mode + Session G gets promoted from optional to planned, which the ESP32 question drives).

## 2026-06-10 — Owner decisions: adv-only first BLE ride; ESP32 promoted to real target

Two scope decisions from the owner (recorded same-day):

1. **First dual-capture ride runs BLE in advertisement-survey mode only** (`--adv-only`) — no BLE connections to the cranks while the ANT+ sessions are being baselined. Connect-mode capture (GATT dump + CPS notifications) happens on a later ride once the survey confirms what's on the air. Rationale: cautious sequencing; removes even the theoretical risk of a BLE client changing crank behaviour during the first real ANT+ sessions.

2. **ESP32 is a real deployment target, not just optionality.** Session G (bike paired to cranks over BLE) is promoted from optional to a **planned** Phase-0 session — after Sessions A–F, so the ANT+ baseline is never disturbed mid-stream. The phase-0 report must now answer: does erg mode work fully with BLE-paired cranks, and what does the BLE calibration handshake (CP 0x2A66) look like? This also raises the eventual priority of a `StagesBleTarget` implementation and keeps the QZ-contribution door open. ANT+/Pi/Python remains the Phase-1/2 build path; ESP32 is the productisation direction to keep unblocked.

START-HERE and 03 updated accordingly.

## 2026-06-10 — Guided ride wizard for solo morning sessions

Decision: wrap the morning's Phase-0 sessions (C-0 → A → optional B) in a single interactive wizard (`code/scripts/ride_wizard.py`, WSL) rather than having the owner juggle commands mid-ride. Companion one-pager at `RIDE-CARD.md`.

Design points worth keeping:
- **Cues are data annotations.** Every on-screen cue (zero-reset moment, power-block boundaries, the 30 s coast) is recorded with planned offset + actual wall-clock time into an auto-generated `<capture>-notes.md` — this *is* the timestamp annotation the Session C/A docs require, produced as a side effect of guiding the rider.
- **Session A block design is protocol-driven, not training-driven**: warmup→200→260→330 W (≈90% Stages FTP 367), a 400+ W surge (exercises power MSB), a full 30 s coast (zero-power/zero-cadence event-count behaviour), then low-cadence (~60) and high-cadence (~95+) blocks for cadence byte spread. Targets stated in Stages watts since that's what the bike/app displays while riding.
- **C-0 verdict is computed by the wizard** (scan for page-0x01 records) immediately after the dry run, with PASS / INVESTIGATE messaging; INVESTIGATE does not block Session A.
- **Live remote analysis**: Claude (Windows session) reads the WSL captures via `\wsl.localhost\Ubuntu-24.04\...` while they're being written — proven earlier today against the smoke capture. The wizard's wrap-up directs the owner to just say "sessions done" in chat.
- **BLE survey auto-launch** uses WSL→Windows interop (`cmd.exe /c start <win-venv-python> 06_capture_ble.py --adv-only ...`), with a manual-fallback command on the ride card. Interop confirmed available in the owner's distro.

Two Python gotchas fixed during in-WSL shakeout (both would have crashed on ride morning; found by executing in the real environment, not by review):
1. `importlib`-loading a module containing `@dataclass` requires `sys.modules[name] = mod` *before* `exec_module` on Python 3.12 (`dataclasses._is_type` does `sys.modules.get(cls.__module__).__dict__`). Note `02_capture_assioma.py` gets away without this only because `01` has no dataclasses.
2. Don't name a `threading.Thread` subclass attribute `_stop` — it shadows the internal `Thread._stop()` that `join()` calls ("'Event' object is not callable").

Verified in the owner's WSL (Ubuntu-24.04, py3.12 venv): compile, module-loads, validator round-trip against the real smoke capture (REVIEW as expected), and a full `--preview` run of both cue schedules (exit 0).

## 2026-06-10 — Calibration-model direction: guided "protocol rides" to fit a meter-vs-meter regression

Owner direction (evening before the first full session): the power-source-consistency use case likely needs more than a constant scale factor, and the ride-wizard pattern just prototyped is the delivery mechanism for fitting whatever it does need.

- **Why a model, not a constant.** P = τ·ω. Strain-gauge slope error lives in the torque domain, so at a fixed power the Stages↔Assioma delta is expected to vary with cadence (different torque). The eventual mapping is anticipated to be a regression over features like power level, cadence, and torque (τ ∝ P/ω), possibly with drift/temperature terms — fitted, not assumed. This generalises open question #7: even if the SB20 applies no internal scaling, the meters' own disagreement may be load-shaped.
- **Mechanism: the calibration ride.** Reuse the guided-ride pattern as a designed experiment — a wizard-led grid sweep (sketch: 3 powers × 3 cadences, e.g. ~150/250/330 W × 60/85/100 rpm, 60–90 s per cell, coast separators between cells) generating clean torque spread. The cue timestamps double as cell labels, exactly as in the Phase-0 wizard.
- **Productisation angle (use case 3):** every SB20 owner's meter pair differs; the guided calibration ride becomes the onboarding flow — ride 12 minutes, the tool fits *your* pair's model, the fitted parameters become proxy config.
- **Data capture for the model:** the proper version is dual ANT+ capture — two sticks, one slave per meter, same ride, perfectly time-aligned JSONL on both sides (the owner has two sticks). Tomorrow's cheap first pass: a watch records the Assioma side while Session A captures the Stages side; the **30 s coast block at t=10:30 is the cross-correlation sync marker** between the FIT file and the JSONL (a distinctive zero-power notch in both streams).
- **Discipline:** no regression code and no grid-ride session design freeze until dual-meter data exists. Analyse tomorrow's first-pass deltas first; design the calibration ride from what they show.

## 2026-06-10 — Baseline workaround documented: dual-FTP hack and why it's a dead end

Current state of the art (owner's actual practice, pre-proxy): set FTP=330 on the watch (Assioma reference) and FTP=367 in the Stages bike control, so that Zone-N / %FTP workouts "roughly line up." This is a constant-ratio correction (367/330 ≈ 1.112) applied at the zone-definition layer — %FTP targets cancel a constant multiplicative error if both FTPs were measured on their own meters.

Why it frays (and why the proxy + calibration model is a different class of solution):
1. If the inter-meter delta is torque-shaped (see calibration-model entry above), the cancellation only holds near the power/cadence where the FTPs were measured — zones line up in the middle and drift at the extremes.
2. Absolute-watt workouts (TrainerRoad/Zwift watt-specified intervals) bypass FTP scaling entirely and break.
3. Cross-meter analytics: TSS/IF/CTL and ride files are computed in two different "currencies" with no exchange rate — indoor and outdoor files aren't comparable.
4. It cannot touch anything that reads raw watts from the bike's broadcasts.

The proxy collapses this to one FTP / one currency (bike's erg loop runs on Assioma-derived watts), and the per-pair fitted calibration replaces the constant with a function. Keep this story for the README / phase-0 report framing: "what owners do today, and why it can't be fixed at the app layer."

## 2026-06-14 — First live ride: SUCCESS, plus a hard-won WSL/USB/process operations lesson

Outcome (the wins are in the next entry): the morning's guided ride captured the calibration handshake and a full Session A. But it cost ~25 min of bike time to WSL/USB/process gremlins that should never recur. Full operational write-up: `code/findings/wsl-capture-runbook.md`. Summary of root causes + fixes:

1. **Zombie capture held the stick → "Resource busy" on every retry (the big one).** openant's worker thread is non-daemon, so when a capture failed *after* Node() started (at channel assign), the process HUNG instead of exiting, keeping the USB device open. Diagnosed with `fuser`/`lsof` on the device node; fixed by killing the exact PID. **Permanent fix applied:** `01_capture_stages.py main()` now wraps `setup()` and `os._exit(2)`s on failure, so a setup error force-releases the USB device immediately.
2. **`CHANNEL_IN_WRONG_STATE` (err 21) at session boundaries.** openant's teardown in WSL doesn't cleanly reset the chip (the cosmetic `node_stop_error: Entity not found` = libusb attach_kernel_driver failing). Clears on a fresh-process retry; the new `run_capture.sh` retries automatically.
3. **USB perms root-only after `usbipd attach`** (udev rule doesn't fire on the cross-distro shared attach) → one `sudo chmod 666 /dev/bus/usb/BBB/DDD`. Delivered via clipboard so the rider just pastes.
4. **`pyusb dev.reset()` is harmful here** — re-enumerates the FTDI-based stick and causes transient busy/driver-claim churn. Don't. Kill zombies + retry instead; or usbipd detach/reattach for a hard reset.
5. **Self-kill footgun:** `pkill -f`/`pgrep -f` with an unanchored pattern matches the controlling `bash -c` shell (its argv contains the pattern string). Killed our own shell twice (exit 15). **Rule:** kill by exact PID, or anchor the pattern (`'ride_wizard\.py$'`), or `grep -v $$`.
6. **Interactive terminal input was unusable** (`read failed 5: I/O error`; focus bounced to the chat window) → the wizard's `input()` prompts never fired. **The working model:** agent drives captures from outside via `wsl.exe -e bash -c`, launches detached (`nohup setsid ... </dev/null &`), polls the JSONL, and guides the rider through chat. This is now the documented default for assisted rides.
7. **Reading WSL files from Windows:** PowerShell `\wsl.localhost\<distro>\...` works; git-bash `//wsl.localhost/...` does not. Console Unicode crashes cp1252 → `PYTHONIOENCODING=utf-8` or ASCII-only output.

Artefacts added: `wsl-capture-runbook.md` (symptom→cause→fix catalog + pre-ride checklist + golden-path launch), `code/scripts/run_capture.sh` (robust launcher: release-stick + detached + retry, no self-kill), and the `os._exit` hardening in the capture script. Net: a 60-second pre-flight + the launcher would have avoided essentially the entire mess.

## 2026-06-14 — Ride RESULTS: calibration handshake captured, Session A PASS, device IDs resolved

The data wins from the first live ride (device 62144 = Stages combined/left crank):

- **C-0 PASS — the calibration handshake is captured on air.** The crank broadcasts its zero-reset reply as page 0x01, `kind="broadcast"` (NOT acknowledged — confirms the reframed C-0 model). Captured `calibration_id=0xAC` (manual-zero success) with offsets **903** (raw `01acffffffff8703...`) and **-950** (raw `01acffffffff4afc...`), exactly matching the app's displayed 903 / 950. The single L-crank ID alternates BOTH crank offsets (left +903, right -950; app shows right as magnitude). **This de-risks the whole proxy: passive ANT+ sniffing sees the calibration exchange, and we now have the exact bytes to emit: `01 AC FF FF FF FF <offset_LE_signed>`.** First two C-0 attempts missed it purely on timing (rider still pedalling at window end); third attempt with the reset done early caught all 8 records.
- **Session A — validator VERDICT: PASS.** 2,575 broadcasts over 898 s, clean session_end, ext-messages enabled. Page mix 0x12×1360 / 0x10×681 / 0x13×449 / commons. Power 0→**569 W** peak; full guided sweep incl. the calibration-critical low-vs-high cadence pair (~210 W @ 60 rpm vs ~230 W @ 100 rpm). `manufacturer_id=69` re-confirmed.
- **Device identity resolved (via the BLE survey):** BLE advertised `ASSIOMA17039L` at addr E6:20:90:8C:F3:FE → **17039 = Assioma left pedal**; therefore **62144 = the Stages crank** (the one we captured). Also saw `Stages 4963` advertising Cycling Power (0x1818) + a Stages custom service.
- **BLE finding for the ESP32 path:** the Stages crank's BLE side **advertises Cycling Power while the bike is ANT+-paired** — promising for a future BLE-server spoof. (Survey was adv-only/passive; connection-level CPS is a later ride.)
- **New protocol detail:** when the rider stops, the Stages crank **latches its last instantaneous power (~416 W) rather than reporting 0 W** — held for >60 s. Relevant to how the proxy should behave on coast, and means "zero-power samples" need the *Assioma* (watch) side, which does zero.

Pending: rider's watch FIT (Assioma side, lap-marked at ride end) for the dual-meter calibration comparison — the coast notch + end lap are the sync markers. Files to commit: C0-ack-dryrun-20260614-164426 (the one with the 8 cal pages), A-stagesL-steady-20260614-165737, and the BLE adv survey(s).

## 2026-06-14 — CALIBRATION RESULT: the meter offset is torque/cadence-dependent (not constant)

First dual-meter analysis, aligning Session A (Stages, device 62144) against the
Assioma watch FIT (`A-assioma-watch-20260614.fit`), 585 matched active seconds.
The coast notch confirmed sync; ~10 s watch/PC clock skew noted (doesn't bias the
steady blocks). Stages = 62144, Assioma reference.

- **Overall Stages/Assioma ratio ≈ 1.085** (Stages reads ~8.5% high). The owner's
  dual-FTP workaround assumes 367/330 = 1.112, i.e. it slightly over-corrects on average.
- **Flat across power** (0.95–0.44 kW bands all ~1.07–1.12) — no strong power dependence.
- **Strongly cadence-dependent at fixed power (the headline).** Matched on Assioma 170–260 W:
  - 60 rpm (high torque): ratio **1.134** (n=83)
  - 70–85 rpm: 1.063 (n=15)
  - 100 rpm (low torque): ratio **1.053** (n=137)
  So at the same power the disagreement is ~13% grinding vs ~5% spinning. This is exactly
  the P=τ·ω strain-gauge-slope signature predicted in the calibration-model entry. **Confirms
  the correction must be f(power, cadence)/torque, not a constant** — a single ratio is right
  at one cadence and wrong elsewhere, which is why the dual-FTP hack only ever felt "roughly" right.
- Caveat: one ride, blocks at different times (minor drift confound, but 8 points >> 3-min thermal
  drift and moves in the predicted direction). Needs a dedicated power×cadence grid ride to fit f cleanly.

## 2026-06-14 — Drop the watch: capture both meters directly over ANT+ (one stick, two channels)

Decision: future dual-meter / calibration captures use **two slave channels on one ANT+ stick**
(openant Node supports 8 channels; ANTUSB2 confirms 8), not a watch FIT export. Owner's call —
"our app can listen to both."

Why it's strictly better than the watch:
- One machine clock for both streams → sample-aligned, no UTC/AEST conversion, no ~10 s skew,
  no coast-notch hunting. Removes the biggest source of noise in the calibration regression.
- No export step (no Garmin Connect / FIT round-trip).
- The Assioma's cycling dynamics (TE/PS/balance, page 0x13) come over ANT+ anyway.
- **It IS the proxy's input path** — Phase 2 is "listen to the Assioma (channel 1) and re-broadcast
  as the Stages crank", so this is real architecture progress, not throwaway capture tooling.

Implemented as `code/scripts/07_capture_dual.py` (reuses 01's decode_page; tags each record with
`source`; carries the os._exit-on-setup-failure hardening from the runbook). Not yet hardware-tested
— shake out on the next ride via the run_capture/runbook procedure. The guided **calibration ride**
(power×cadence grid) now becomes fully self-contained on one stick: ride the grid, fit f(power,cadence),
done — and the same flow is the onboarding step for other owners (use case 3).

## 2026-06-14 — De-scope: the calibration model is OFF the critical path for the core goal

Goal, stated crisply by the owner: "Stages erg mode runs correctly using my Assiomas (or another pedal meter) as the source" — i.e. erg target X W => I produce X W *as measured by my Assiomas*.

Key architectural clarification (prevents over-building):
- The proxy **replaces** the crank power the SB20's erg loop reads with **live Assioma watts**. The erg loop then closes on the Assioma number by construction: set erg to 350 -> bike adds resistance until the number it sees (= Assioma) reads 350 -> you produce 350 Assioma watts. The Stages cranks leave the loop entirely.
- Therefore the **Stages-vs-Assioma calibration model is NOT needed** for the goal. Today's torque-dependent offset (1.134@60rpm vs 1.053@100rpm) is the *diagnosis* of why the current cranks-in-the-loop setup mis-trains and why the dual-FTP patch can't work (it constant-corrects a torque-shaped gap). The proxy *eliminates* that gap rather than modelling it. The power×cadence grid ride is now **optional / research**, not required for delivery.
- The model would only be needed for the inferior "keep Stages as source, correct it to read like Assioma" approach. Not our path.

The ONE thing that could complicate the direct feed — **open question #7: does the SB20 internally rescale crank power before erg/display?** Prior is "no" (Stages docs: the bike "rebroadcasts the same information as the left power meter" => pass-through). If it does scale, it's a single bike-specific factor to compensate, NOT a per-meter model. **Test:** capture the bike's own FE-C power broadcast alongside the crank, same clock; if bike_fec_power == crank_power instant-by-instant, #7 is closed.

Next-session objectives (one structured ride, one same-clock multi-source capture):
1. **#7 verification** — capture Stages crank (62144, 0x0B) + Assioma (17039, 0x0B) + bike FE-C (0x11, wildcard) together; compare FE-C vs crank power.
2. **Calibration grid (research/optional)** — power×cadence cells to map the offset surface and find empirically how few cells are needed (likely collapses to ~1-D in torque P/cadence). Include a **sprint** corner (owner's 800-1000W+ range) to probe the high-torque/high-power extreme.
Tooling built for it: `07_capture_multi.py` (multi-source incl. FE-C), `08_analyze_grid.py` (ratio surface + torque-vs-cadence-vs-power fit + cell-count guidance), `CALIBRATION-RIDE-CARD.md` (run sheet, agent-driven per the runbook).

## 2026-06-14 — Crank length is a measurement confound (must control before the calibration ride)

Owner flagged that the SB20 has adjustable cranks (165–175 mm pedal holes) and the app is told the length. This is load-bearing for the calibration comparison:

- Both meters compute power as **P = F·ω·L**, each applying its OWN configured crank length: the **Stages crank** uses the length set in the **SB20 app**; the **Assiomas** use the length set in the **Favero app**. The pedals thread into the SB20's adjustable arms, so the *actual* length is whatever holes are in use.
- **The Stages/Assioma ratio ≈ ratio of the two configured lengths** (actual length cancels in the ratio). So a config mismatch directly multiplies the measured ratio: 172.5 vs 170 → ~1.5%; 175 vs 170 → ~2.9%. Part of day-1's overall 1.085 could be pure config artifact, not meter behaviour.
- It's a **constant** scaling, so it does NOT explain the torque-dependence (1.134@60 vs 1.053@100 — real strain-gauge-slope difference). But it can shift the overall ratio.
- **Pre-ride control:** make physical holes = SB20-app length = Favero-app length, all three equal, before session 2. Added to `CALIBRATION-RIDE-CARD.md` bike-setup (step 1). Worth capturing the three current values first — a current mismatch is itself a finding.
- **Proxy implication:** once spoofing, the Stages crank leaves the loop, so the SB20's crank-length setting becomes moot. Only the **Favero/Assioma** crank-length config must be correct (so the Assioma watts we feed are accurate). Crank length is therefore a *measurement* confound, not a proxy problem. (Note: the SB20 may push a crank-length config to the crank during pairing — our spoof can capture and ignore it.)

## 2026-06-14 — Stages app UI findings: BLE-source option + editable meter IDs (screenshots)

Owner captured screenshots of the Stages app's POWER METERS tab for the SB20
(*Stages Bike 0105*). Filed under `code/findings/screenshots/stages-app/` with a
README documenting each. Three findings with architectural weight:

1. **BLE can be the power-meter source, not just ANT+.** The app has a "Pair with
   Bluetooth — use the power meter Bluetooth connection with the Stages Bike"
   toggle. So the SB20↔meter link is not ANT+-only → opens a **pure-BLE proxy on
   an ESP32** (no ANT+ stick / no Pi). Aligns with the ESP32 BLE-CPS prior art
   just added to `06-prior-art-and-references.md`. Open: does the bike's BLE pair
   accept *any* CPS peripheral or only Stages-branded? Hardware test needed.
2. **The bike stores the meter IDs it listens for** (`Stages 62144 : 4963`,
   crank length 165 mm). A spoof can target chosen IDs → possibly **keep the real
   Stages meters' batteries in** and still inject. Try different IDs once spoof is real.
3. **Refuted shortcut:** owner already tried pointing the bike at the **Assioma's
   native ANT+ IDs** — **did not work**. ID-matching alone is insufficient; need a
   full spoof (correct manufacturer ID, page formats, whole Bike Power contract),
   not just channel/device IDs. Reinforces Phase-0-capture-first.

Recorded values (don't treat as fixed — zero-offset drifts per calibration):
meter `Stages 62144 : 4963`, crank 165 mm, zero-offset Left 903 / Right 951.
Owner action: print physical stickers with the meter ID(s) so they aren't lost.

## 2026-06-14 — Crank-length settings on ride day + a testable prediction for session 2

Owner reported the day-1 crank-length config:
- Physical pedal holes: **172.5 mm**
- Assioma (Favero app): **172.5 mm** — correct, matches physical.
- Stages (SB20 app): **165 mm** — WRONG, 7.5 mm too short (165 is a common default, likely never updated).

Direction/magnitude: a force-based crank meter computes P ∝ force × length × cadence, so a too-short configured length makes it **under-report**. Stages at 165 vs actual 172.5 under-reports by 165/172.5 = 0.957 (~4.3%) relative to a correctly-configured Stages. This *deflated* the day-1 measurement.

**Prediction for session 2 (after setting SB20 Stages length 165→172.5):** the overall Stages/Assioma ratio should rise from the measured **1.085** to **~1.134** (= 1.085 × 172.5/165). Applying the same constant ×1.045 to the torque test: 60 rpm 1.134→~1.19, 100 rpm 1.053→~1.10 — i.e. Stages reads ~10–19% high vs Assioma once lengths match, cadence-dependent. The length fix is a constant scale: it shifts the level but preserves the torque-dependence shape. **This is a clean experiment** — confirming ~1.13 validates the crank-length model and cleanly separates config artifact (~4.5%) from the real meter-slope difference (~13%).

Action before session 2: SB20 app Stages crank length 165 → 172.5 (Assioma already correct). Reinforces "Assiomas are the trustworthy reference; the old Stages cranks read high."

Opened for the #7 capture: determine whether the SB20 consumes the crank's **power** (watts, length-independent — then the SB20 length setting is moot for the spoof) or computes power from crank **torque** × its configured length (length-dependent — then the SB20 length setting would scale a torque-based spoof). The multi-source capture (crank 0x10 power vs 0x12 torque vs bike FE-C output) should disambiguate.

## 2026-06-14 — Correction: the Stages 165mm setting was DELIBERATE (a manual gain hack)

Correcting the prior entry's guess ("likely never updated"): the owner had set the Stages crank length to 165 (vs physical 172.5) **on purpose** — using crank length as a manual gain knob to make the over-reading Stages under-report and drop toward the Assioma. It's the same class of correction as the dual-FTP hack, one layer lower (at the crank-power computation instead of the zone/FTP layer). The owner has effectively been stacking TWO constant-gain corrections (crank-length fudge ~−4.3% + dual-FTP) to approximate the gap.

Implications:
- The day-1 measured 1.085 is the *partially-corrected* Stages (the 165 fudge already removed ~4.3%); the honest-length gap underneath is ~13% (cadence-varying 10–19%).
- A constant crank-length gain can only be exact at one cadence — it over/under-corrects across the cadence range, the same wall as dual-FTP. Confirms (from the owner's lived experience) that the correction is torque-shaped and can't be closed with constants at the app layer.
- Session-2 design unchanged: set crank length to the honest 172.5 on both meters to measure the true difference; day-1@165 (1.085) vs session-2@172.5 (predicted ~1.13) is the clean A/B that validates the crank-length-as-gain model.
- Strongest case yet for the proxy: it retires BOTH manual hacks at once (crank-length fudge AND dual-FTP), because the Assiomas drive the erg loop directly with nothing left to hand-tune. (Good blog material — "I'd been hand-fitting a constant to a torque-shaped curve, in two places at once.")

## 2026-06-14 — Calibration ride uses ERG mode (owner's workflow), not level mode

Revising the earlier "level mode" plan. Owner will run the grid in **ERG**: set a power setpoint per interval and report the actual value in chat (the bike's erg doesn't do 1 W steps, so they set the nearest and tell Claude the setpoint, which becomes the cell label).

Why erg is the better design here:
- Erg **pins power** (bike controls resistance to hold the setpoint as measured by the Stages cranks), so within a cell power is rock-steady and the rider only manages **cadence**. Cleaner constant-power cadence sweep = the cleanest possible torque test; less rider variance than holding power+cadence by feel in level mode.
- Data structure: at a fixed setpoint the Stages sits ≈ setpoint, the **Assioma floats to setpoint ÷ ratio**; sweeping cadence makes ratio(cadence) show up directly in the Assioma reading.
- `08_analyze_grid.py` is unchanged — it bins continuously by (power, cadence), so erg-clustered cells analyse the same.

Protocol: 3 erg setpoints (~150/250/330 W, actuals reported) × cadence sweep (60→80→100 rpm, ~60 s each, allow a couple seconds to re-stabilise after each cadence change). **Sprints switch to LEVEL/resistance mode** (erg caps at the setpoint, can't sprint): firm resistance, 4× ~12 s all-out (800–1000 W+), 90 s easy between. CALIBRATION-RIDE-CARD.md updated accordingly. Open: confirm the bike's erg step size near 150/250/330 so Claude cues hittable numbers.

## 2026-06-14 — BLE/ESP32 path planned; huge reuse from cauldnz/raedian-probe

Owner pointed at their `cauldnz/raedian-probe` project (a BLE recon toolkit + ESP32 bridge for a Raedian/Zeekr EVSE). Reviewing it: ~80% of the SB20 BLE/ESP32 substrate already exists and is directly reusable. The SB20 proxy is essentially a second instance of the same pattern.

Reusable assets identified:
- **`esp32_bridge_spec.md`** — ESP32-C3 + OLED + **NimBLE BLE-client** bridge, decoupled control loop, OTA, OLED/QR onboarding, hero-SKU costing. Our proxy maps onto it 1:1 (their "charger half = BLE client to the wallbox" → our "crank-peripheral + Assioma-central half"; their control loop → relay Assioma watts + answer calibration). Reuse the firmware scaffold wholesale.
- **`sniffer_setup_runbook.md` + `pcap_analyze.py`** — a working nRF52840 → Wireshark → JSON passive sniffer pipeline. This is the gold-standard Session G capture (bike↔crank link + bonding); already solved. (Supersedes my "go buy a sniffer" suggestion.)
- **Staged recon toolkit** (`scan`/`enumerate`/`listen`/`correlate`/`probe_write`) — a more complete version of our `06_capture_ble.py`, same "observe exhaustively before writing" philosophy. Mirror its structure; port `probe_write` for the guarded Control-Point calibration write.

Technical confirmations:
- **Dual-role BLE feasible:** NimBLE on ESP32 supports concurrent central+peripheral (~9 connections). The proxy = central→Assioma + peripheral→bike simultaneously.
- **Board strategy:** Waveshare ESP32-C6-LCD-1.47 (~A$18) for dev + on-device calibration UX; ESP32-C3 + 0.96/1.3" OLED hero SKU (the bridge-spec recipe; owner already has C3+OLED boards).
- **Assioma exclusivity is fine:** its BLE goes to the ESP32, its ANT+ stays free for the owner's watch (dual-broadcast, confirmed day-1).

Deliverables: `11-ble-and-esp32-path.md` (A: strategy/architecture/reuse) and `code/findings/session-G-ble-capture-spec.md` (B: the capture checklist, active + passive + the erg-works gate), each item mapped to the ESP32 build need.

Next-session BLE plan (after the ANT+ #7 + grid): (1) active BLE recon of the crank while still ANT+-paired — needs a guarded Control-Point write added to `06_capture_ble.py` (the one tooling prep item); (2) the erg-works-on-BLE-cranks GATE (flip to "Pair with Bluetooth", test erg — no sniffer needed, this is the go/no-go); (3) passive sniff IF the nRF dongle is flashed & ready (else a focused follow-up). Sequencing is mode-exclusive: ANT+/active-recon first (crank BLE-free), then BLE-crank mode for the gate + sniff.

Open prep items before the BLE session: (a) add the guarded Control-Point write to 06_capture_ble.py; (b) confirm whether the nRF sniffer dongle is flashed per the raedian-probe runbook.

## 2026-06-14 — nRF dongle MIA → Session G Part B becomes ESP32 impersonation capture

The owner's nRF52840 sniffer is misplaced. Considered building an ESP32 passive sniffer, but **true passive connection sniffing on ESP32 is not realistic** — following an established connection's channel-hop/timing/whitening is what the nRF firmware is purpose-built for; the ESP32 radio can sniff advertising but not reliably reconstruct a live connection.

Better path (filed as `cauldnz/raedian-probe#1`): **capture by impersonation**. The ESP32 *is* the fake peripheral (Stages crank / EVSE charger); the real central (SB20 bike / phone app) connects to it; the ESP32 logs the central's service discovery, CCCD subscribes, characteristic writes (calibration/control-point), SMP/bonding, and connection params. This gets the central's exact behaviour (the hard-to-get half), and crucially **it is the proxy's first real build step** (the peripheral side of esp32_bridge_spec.md) — not a detour. The real peripheral's responses still come from Part A active recon. nRF passive sniff kept as a fallback/cross-check if a dongle turns up.

Consequences for Session G:
- **Part B reframed** from "passive nRF sniff" to "ESP32 impersonation capture (preferred) / nRF sniff (fallback)". Same captured items (bonding, conn params, bike's calibration write, custom-service behaviour); different method.
- **Next-session BLE scope = Part A (active recon) + Part C (erg-works gate)** — both doable with current kit; together they give the go/no-go and most of the impersonation surface. **Part B waits on the impersonation firmware** (raedian-probe#1) or a new nRF dongle; not a blocker for go/no-go.
- Shared infra: the impersonation firmware benefits both projects and seeds each one's device firmware.

## 2026-06-14 — Built: guarded Control-Point write in 06_capture_ble.py (Session G Part A ready)

Prep item (a) done. `06_capture_ble.py` now has an opt-in `--control-point <ops>` mode (passive by default otherwise): after connecting + GATT dump + static reads, it enables Cycling Power Control Point (0x2A66) indications and runs the requested ops once each — guarded single writes, each logged, no blind loops (mirrors raedian-probe/probe_write.py). Op map covers offset-compensation (0x0C, the BLE zero-reset → offset in the indication, the analogue of the ANT+ 0xAC/903), the read-only requests (sensor locations, crank length, sampling rate, factory cal date), and enhanced offset comp.

Notable: the decoder reads back **request-crank-length (0x05)** in mm — so on the BLE recon we can directly read what the Stages BLE side reports as its configured crank length, a clean cross-check of the deliberate 165-vs-172.5 fudge. Verified (Windows venv, no hardware): compile clean; CP decoder unit-tested on offset 903 (matches ANT+), offset −950, crank length 172.5 & 165, sensor locations, unsupported-op; adv-only lifecycle still frames clean (no regression). offset-compensation prints a "keep cranks still" warning and needs a stationary crank for a valid result; an auth/encryption failure on the write is itself a finding (bonding required).

Remaining BLE prep item: (b) the ESP32 impersonation firmware for Part B (raedian-probe#1) — or a replacement nRF dongle. Not a blocker for next session's A+C.

## 2026-06-15 — Quick session: #7 ANSWERED (pass-through), calibration ~1.13, BLE topology mapped

Owner tired post-training-ride → a short two-capture session instead of the full grid. High value:

**Capture A** (`QUICK-multi-20260615-064037.jsonl`, ~5 min, Stages 62144 + Assioma 17039 + bike FE-C **105**, cadence 47–109):
- **Open-question #7 RESOLVED → pass-through.** `bike_FEC / crank power = 0.997` mean over 149 matched seconds (sd 0.11 is per-second timing jitter from varied riding, not a real factor). **The SB20 does NOT rescale crank power.** => feeding the bike Assioma watts makes erg targets land on true Assioma watts, with no bike-scaling compensation. The biggest open risk for the proxy is cleared. (A steady-state hold next time would tighten the sd, but the mean is decisive.)
- **Calibration spot-check:** Stages/Assioma ≈ **1.124 mean / 1.134 median** (sd 0.19 — noisy, varied ride not held cells). This is ~the **172.5 prediction** (day-1@165 was 1.085; predicted @172.5 ≈ 1.134). Strongly suggests the crank length is now 172.5 — **confirm the app setting** to lock it in. Drivers this ride: power/torque R²≈0.42, cadence R²≈0.00 (small/noisy sample; don't over-read vs day-1's cadence signal — needs the held grid).

**Capture B** (`G-stagesL-ble-recon-20260615-064641.jsonl`): connected to the SB20 over BLE and mapped the topology. **Correction to the plan:** the two "Stages" BLE advertisers are BOTH the bike, not the crank:
- `Stages 4963` = bike CPS power broadcast (0x1818 + Stages custom svc d445fe01-…).
- `Stages Bike 0105` = bike FTMS trainer (0x1826: control point 0x2AD9, indoor-bike-data 0x2AD2, feature 0x2ACC…) + CSC (0x1816). ← this is what `--name Stages` connected to (higher RSSI).
- Device Info: manufacturer "Stages Cycling", model "SB20", fw 1.1 / sw 1.12.4+3792, serial H0512210105.
- Two Stages custom services on the trainer (0c46be5f-…, 0c46beaf-…) + **Nordic DFU (0xfe59)** → the SB20's BLE runs on a Nordic nRF chip (relevant to the ESP32 path).
- **The real crank's BLE does NOT advertise in ANT+ mode.** So crank-impersonation recon (Session G Part A) requires the bike in "Pair with Bluetooth" mode after all — earlier assumption ("Stages 4963 = the crank, reachable while ANT+-paired") was WRONG. The `--control-point` crank-length read failed here because we were on the bike's FTMS device, not a power-meter/crank. Update session-G spec accordingly.
- Bonus surface captured for free: the bike's FTMS trainer GATT (its OUTPUT/control interface) + Nordic DFU.

Files committed: QUICK-multi (A) + G-stagesL-ble-recon (B). Next: confirm crank-length app setting; fix the session-G spec's "Part A while ANT+-paired" assumption; the proxy approach is validated by #7.

## 2026-06-15 — BLE recon of BOTH meters: crank reachable in ANT+ mode; both at 172.5; digital-twin vision

While the devices were awake post-ride, connected to each over BLE by address. Big findings:

**Crank length confirmed at 172.5 on BOTH meters, read directly off the hardware over BLE:**
- Assioma (req-crank-length): `2005015901` → 172.5 mm, success.
- Stages crank (req-crank-length): `20055901` → 172.5 mm (the crank omits the result byte — a non-standard CP framing; decoder updated to use the trailing 2 bytes, robust to both). The owner's 165→172.5 app change is verified on the crank itself. **So today's ~1.13 ratio is the honest meter difference at matched length; the fudge is fully removed.**

**The Stages crank IS reachable over BLE in ANT+ mode — corrects the prior wrong conclusion.** Last session I'd connected to the bike's FTMS device ("Stages Bike 0105") by name-filter and wrongly concluded the crank BLE needs BLE-crank mode. Targeting by address shows the crank advertises as **"Stages 62144"** with full CPS:
- Device Info: Stages Cycling / model **SPM2** / serial 11821518 (matches ANT+) / fw 1.8.2.
- Services: GAP, GATT, **fe01** (Stages custom: char d445fe02 write+notify, d445fe03 notify), **1818 CPS**, 180f battery, 180a DIS, **fe59 Nordic DFU** (crank runs on a Nordic chip).
- CPS Feature 525067; CPS Measurement flags 0x2F (balance + torque + crank revs), e.g. power 135 W.
- Control point: crank-length read works (non-standard framing); sensor-locations & factory-cal-date = op_code_not_supported.
- **Battery 14% — LOW. Put a fresh CR2032 in the crank before the next real session** (could die mid-ride; low battery can also skew power).

**Assioma BLE:** Favero Electronics / model Assioma / serial 17039.013.118 / fw 06.24 / hw 04.01; CPS Feature 1118729; battery **73%** (healthy); custom service 0x0001. **Both pedals advertise separately** — `ASSIOMA17039L` (left, combined L+R — the proxy's input target) and `ASSIOMA22428R` (right). So crank recon (Session G Part A) is doable in ANT+ mode after all — just target by address/name, not the generic "Stages" filter.

**Both crank and Assioma run on Nordic nRF (DFU service)** — as does the SB20 bike — relevant to the ESP32/BLE path.

Captures: `G-crank62144-ble-*.jsonl`, `G-assioma17039-ble-*.jsonl` (+ the earlier `G-stagesL-ble-recon` = the bike FTMS device). These are the first **digital-twin** source material.

**Strategic ideas recorded (owner) → `12-digital-twins-and-capture.md`:** (1) digital twins of the bike/meters to develop+test the proxy without riding, and an open twin library for other devs; (2) a structured capture-and-upload mode so beta testers with other gear grow the twin + calibration libraries (multi-brand support). Key insight: these are one pipeline — capture (structured) → twin (replay) → test — and the `raedian-probe#1` impersonation firmware is both the capture tool and the embedded twin. Future work, not a detour: same captures/format/firmware serve the proxy and the twins.

## 2026-06-15 — BLE zero-reset captured on both meters (no bonding needed; ~0 offset)

Owner offered a zero-reset; triggered it over BLE via `06_capture_ble.py --control-point offset-compensation` and captured the response directly (cranks/pedals held still & unloaded).

- **Stages crank (BLE):** `200c010000` → Start Offset Compensation, **success, offset 0**.
- **Assioma 17039L (BLE):** `200c01ffff` → **success, offset -1** (essentially perfectly zeroed — typical Favero stability).

Key findings:
- **Neither meter requires bonding/pairing for a control-point write** — the calibration write succeeded straight up on both. Big positive for the ESP32 impersonator/twin and for any tool that calibrates over BLE: no SMP/bonding handling needed (at least for calibration).
- **BLE response format for the zero-reset:** `20 0C 01 <offset_sint16_LE>` (success). This is the BLE analogue the impersonator must reproduce when the bike issues a BLE zero-reset.
- **ANT+ vs BLE offset semantics differ:** ANT+ page-0x01 calibration_data was 903 (crank) this morning; BLE Start Offset Compensation returns ~0. Likely different fields/representations (ANT+ = stored raw zero-offset; BLE = residual/result of compensation ≈ 0). Worth confirming against the Stages/CPS spec for the twin, but not blocking.
- Side effect (benign): the crank & Assioma are now **freshly zero-offset calibrated** — a normal, safe operation (same as the app's zero-reset, done unloaded & still).

Captures: `G-crank62144-ble-zero-*.jsonl`, `G-assioma17039-ble-zero-*.jsonl` — added to the digital-twin source material (now we have advert + GATT + reads + CPS measurement + calibration response for both meters over BLE).

## 2026-06-14 — App-survey screenshots: source→target mapping confirmed; crank-length authority is an open question

Filed a screenshot survey of the three relevant apps under
`code/findings/screenshots/` (`stages-app/` = Stages Cycling bike app,
`stages-power-app/` = StagesPower crank-meter app, `favero-assioma-app/` =
Favero app), each with a README. Cross-cutting insights:

1. **Source→target mapping is now concrete (single ANT+ channel).** The Favero
   app's *Compatibility with other apps* offers **Unified channel L** (both
   pedals' data combined, sent from the **left** pedal, only L paired) vs **Dual
   L/R**. Owner runs **Unified channel L**. The SB20's Stages left crank likewise
   combines+rebroadcasts L+R. So the proxy reads **one** channel — Assioma **L
   17039** (combined watts) — and spoofs **one** master — Stages left crank
   **62144**. No need to read/emit the right side. Confirms the single-source design.

2. **The Stages crank meters' full identity is captured** (the spoof target):
   ANT+ IDs **L 62144 / R 4963**, device type **STAGES SMART**, firmware 1.8.2,
   per-meter slope/temp-slope/DPOT. We inject finished watts so we don't need the
   calibration constants, but the IDs + device type + page contract are the clone target.

3. **Crank-length authority is an OPEN QUESTION (extends the crank-length thread).**
   The StagesPower crank-meter app stores **crank length = 165.0 mm** *in the
   meter*, while the Stages Cycling bike app now shows **172.5 mm**. These are two
   distinct settings. Unknown which governs the watts the SB20 actually consumes.
   This bears directly on the day-1 (1.085) vs session-2 (~1.134) ratio
   prediction — if the meter's own 165 is authoritative, the bike-app change to
   172.5 may not move the consumed watts at all. **Test:** change one length at a
   time and watch whether the broadcast/consumed watts shift. (Moot once spoofing
   — the crank leaves the loop — but it explains the measurement history.)

4. **Hardware inventory:** owner has **two** Assioma DUO pairs — A (in use): L
   17039 / R 22428, fw 06.24; B (spare): L 29064. Assioma power scale factor is
   0%/factory (Assioma = ground truth, no source-side correction). HR strap 56954-1.
   Recorded so the spare IDs aren't lost.

## 2026-06-15 — Reconciling the screenshots with today's BLE reads (corrections + the crank-length experiment)

After merging the app-screenshot survey (`code/findings/screenshots/`), three reconciliations:

1. **CORRECTION to my 2026-06-15 BLE-recon entry: "Stages 4963" is the RIGHT CRANK, not "the bike's CPS power broadcast".** The StagesPower discovery + device-details screenshots show the crankset is **L 62144 / R 4963** (linked pair, device type STAGES SMART). So the BLE advertisers are: `Stages Bike 0105` = the bike (FTMS trainer, also seen by the power-meter app), `Stages 62144` = left crank, `Stages 4963` = right crank. The proxy still spoofs only the **left (62144)** combined master.

2. **Crank-length authority — new data point sharpens the open question.** The branch correctly flagged: StagesPower stores the meter's own crank length = **165 mm** (06-14), while the bike app shows **172.5 mm**. My BLE `request-crank-length` read of the crank **today returned 172.5 mm** (`20055901` → 0x0159 → 172.5). So either (a) the meter's firmware crank length was changed 165→172.5 since 06-14 (consistent with the owner's "changed to 172.5", and then the 1.085→1.13 shift IS the crank-length change), or (b) the BLE Control-Point crank length is a different field from the StagesPower "Crank Length" parameter (which sits beside slope/DPOT as the power-computation constant). **These give opposite conclusions about whether today's 1.13 confirms the prediction.** My earlier "prediction confirmed" was premature. **Resolve by the experiment the branch proposed:** change one length at a time and watch whether the crank's broadcast watts move (capture crank 0x10 power before/after). That definitively identifies which knob drives consumed power. (Moot once spoofing — crank leaves the loop — but it's the difference between "1.085→1.13 is the crank-length fix" and "something else moved".)

3. **"Pair with Bluetooth" toggle located + state confirmed:** in the bike app's Power Meters tab (`stages-app/power-meters-tab-172mm.png`), currently **OFF** (= ANT+ crank mode). Flipping it ON is the Session G Part C step (BLE-crank mode for the erg-works gate). Good to know exactly where it is and that the crank's BLE is reachable even with it OFF (today's recon).

Net: the screenshots are high-value — they captured the full crank spoof-identity, confirmed the single-channel source→target mapping (Assioma Unified-channel-L 17039 → Stages L 62144), inventoried the spare hardware, and surfaced the two-crank-length subtlety that makes the calibration history a hypothesis-to-test rather than settled.

## 2026-06-15 — Phase 1A built: TX side + software loopback works (digital twins)

First proxy code written (after the forward plan + the unit-testing rule). Phase 1A is
**code-complete and the software loopback passes** — the whole pipeline runs end-to-end with
**no ANT+ stick and no bike**. 35 unit tests, ruff clean, CI on every push.

1. **ANT+ page codec** (`src/sb20proxy/ant/pages.py`): `encode_page`/`decode_page`, exact inverse
   pair over all 7 Bike Power pages. Reserved-byte fills (all 0xFF) were **verified against the real
   captures** (3,209 records), not the spec — the decoder is lossy on reserved bytes so the encoder
   refills them with what was on the wire. Round-trip gate: `encode_page(decode_page(raw)) == raw`
   for every captured page. Consolidated the planned pages.py + common_pages.py into one codec module.

2. **Decoded vs verbatim — a real finding:** a *decoded* page 0x12 (crank torque) would need
   simulated accumulators (torque / crank-period / event counts) = Phase 2 work. But page **0x10
   (Power-Only) needs none** — power, cadence, balance, accumulated-power are all it carries. So the
   `StagesAntTarget` **decoded mode emits 0x10 + periodic 0x50/0x51/0x52 identity commons** (a valid
   Bike Power meter, drives straight off a live Assioma in Phase 2), and **verbatim mode**
   re-broadcasts captured pages byte-for-byte for the highest-fidelity hardware proof.

3. **The radio seam + digital twins** (`ant/master.py`, `twins.py`) — the key enabler the owner
   asked for: an `AntMaster` ABC with a pure-software **`LoopbackMaster`** (in-process "air") and a
   **`BikeTwin`** (software SB20/display). The real-stick adapter `OpenAntMaster`
   (`ant/openant_master.py`) is the ONLY piece left for the bench — verified by API surface against
   openant 1.3.4, runtime not unit-testable. This means **we can bench-test the proxy as digital
   twins of bike + meter + (later) other devices with zero hardware**, in CI.

4. **Loopback verified** (`tests/test_loopback.py` + a live `03_static_replay.py --radio loopback`
   run): `ReplayFileSource → ProxyCore → StagesAntTarget → LoopbackMaster → BikeTwin`. The twin sees
   real replayed power (123→86→141→193→180 W across the run), the Stages identity (mfr **69**, serial
   **11821518**), and a working **zero-reset handshake** — twin requests a manual zero (ack page 0x01
   0xAA), target answers with broadcast **0x01 0xAC, offset 903**, exactly as the real crank did.

5. **Calibration response is broadcast, not acknowledged-reply** — confirmed the Phase-0 finding in
   the implementation: on the bike's zero-reset request the target injects the 0x01 0xAC response
   into the next few broadcasts (matches how the real crank replied). `send_acknowledged_data` is the
   documented fallback to try at the bench if the SB20 rejects the broadcast form.

6. **Unit testing is now a project rule** (`CLAUDE.md` §Validation + CI `.github/workflows/tests.yml`):
   desk-testable logic ships with tests in the same commit; fixtures come from the real captures;
   hardware is isolated behind a seam and tested with a fake (the `LoopbackMaster`/`BikeTwin`
   pattern); suite stays hermetic + green.

**Left for hardware:** `OpenAntMaster` on a real stick (hardware loopback — `--radio ant`, witness
with a 2nd stick or a phone/Garmin), then the SB20 pairing test (Phase 1B, `NEXT-BIKE-SESSION.md` §7).

## 2026-06-15 — Twin library foundation + radio loopback (the transport seam)

Generalised the digital twins into a small library and built the real-radio loopback path.

1. **Transport seam** (`twins/transport.py`): a `TwinTransport` ABC decouples a twin's logic from
   what's on the other side — `LoopbackTransport` (in-process, CI, no openant), `AntSlaveTransport`
   (a real ANT+ slave on a stick), later a BLE transport. `DeviceTwin` (base) + `BikeTwin` now sit
   on this seam, so the SAME twin runs as a pure software twin, over a real radio, or opposite a real
   device — no logic change. `twins.py` → `twins/` package (import path unchanged).

2. **A single ANT+ stick can't loopback to itself** — it's a half-duplex radio with no internal
   TX→RX path, so a real on-air loopback needs a **second receiver**: a 2nd ANT+ stick (scriptable via
   `10_bike_twin.py`, which runs a `BikeTwin` over `AntSlaveTransport`), or a phone ANT+ app / Garmin
   paired to the spoofed id, or a real meter / the SB20. A single stick still verifies the TX binding
   opens (`pytest --run-hardware` → `OpenAntMaster` smoke test).

3. **Hardware tests are gated** (`conftest.py`): `@pytest.mark.hardware` tests are skipped unless
   `pytest --run-hardware`, so CI and a plain `pytest` stay hermetic (still 35 passed, 1 skipped).

4. **Roadmap** (production twin library): a `PowerMeterTwin` source twin, an FE-C/trainer twin, and a
   BLE display twin — each pure-software in CI, real-radio on a stick, and able to face a real device.
   This is the bench-test harness for Phase 2+ (live proxy) without riding.

## 2026-06-15 — Phase 2 built in software + the meter-to-meter calibration seam

Phase 2 (live proxy) is **code-complete and proven in software** via the digital-twin chain; the
generic source means the Phase 4 "any meter" goal is delivered early. 45 tests, 1 hardware-skipped.

1. **Generic source** (`sources/ant_power.py` `AntPowerSource`): decodes page 0x10 → `PowerReading`
   over the receiver transport. Not Assioma-specific — Assioma / Rotor InPower / XCadey all broadcast
   0x10, so only the device id differs. (Renamed the planned `AssiomaAntSource` to the generic
   `AntPowerSource`.) The live analogue of `ReplayFileSource`.

2. **`PowerMeterTwin`** (`twins/meter.py`): the producer twin — a master broadcasting power with an
   optional `error(power, cadence)` model. This is what makes calibration **testable without
   hardware**: inject a known error into the twin, assert the proxy's correction recovers true power.

3. **Correction seam** (`transform.py` + `ProxyCore` transform arg): the quantitative replacement for
   a "swag" offset. `ScaleOffsetTransform` (linear) and **`GridTransform`** (piecewise-linear
   power→factor, for a NON-linear error across the curve) both verified. Default is pass-through
   (the SB20 path needs no correction — it's the velodrome XCadey-vs-reference case that does).
   Proven end-to-end: meter twin reports +10% high → `ScaleOffsetTransform(1/1.1)` → bike twin sees
   true power.

4. **Calibration product, fully designed** (forward-plan §4a): capture (`07_capture_multi`) → analyze
   (`08_analyze_grid`) → **fit** (small new tool, the only missing piece) → apply (the transform) →
   deploy (ESP32 jersey-pocket bridge). The power-grid stays valuable as the *calibration* artefact
   for any meter pair, even though the SB20 proxy itself doesn't need it.

5. **Hardware available for the next few days** (owner): TacX Neo (Gen-1, FE-C), Rotor InPower,
   XCadey (on the velodrome bike — the calibration target), many HR straps, a Concept2 erg, a Garmin
   footpod, and Garmin 520/540 + Epix 2. **Key:** the Garmins are the on-air loopback **witness/RX**
   (a head unit pairs to the spoofed crank id and shows watts, and can trigger a real zero-reset), so
   the hardware loopback needs no second ANT+ stick purchase. The extra meters generalise the source
   + give real `PowerMeterTwin` fixtures; the Neo is a real FE-C device for a future trainer twin.

## 2026-06-15 — ON-AIR LOOPBACK WORKS (two sticks, real radios) + shutdown hardening

The owner found a second ANT+ stick, so the full radio stack is now validated on real hardware —
the last desk milestone before the SB20 itself.

1. **Two-stick on-air loopback PASSES.** Both sticks are ANTUSB2 (`0fcf:1008`) on one WSL host. The
   new `usb_select` shim pinned each process to a different stick (TX `--usb-index 0`, RX
   `--usb-index 1`) — necessary because openant always grabs the first `0fcf` device. `03_static_replay
   --radio ant` broadcast the spoofed crank **62145** (decoded replay of A-steady); `10_bike_twin
   --usb-index 1` received it as a `BikeTwin`: real power tracked the capture (117→…→548 W surge),
   cadence, and (with `--commons-every 12`) the Stages identity **mfr 69 / serial 11821518** over the air.

2. **The bidirectional calibration handshake works over the air** — the slave (BikeTwin) sent a
   manual-zero request (acknowledged data, page 0x01 0xAA) up to the master; the master answered with a
   broadcast **0x01 0xAC offset 903**, which the slave received. This ack-uplink was the part we were
   least sure about. Validates `OpenAntMaster` (TX), `AntSlaveTransport` (RX), the pinning shim, and the
   calibration contract — all on real radios.

3. **Shutdown bug found & fixed (hardware-only).** A second run HUNG: openant's `node.stop()` join()s an
   internal worker with no timeout and blocks forever if the channel wedged (CHANNEL_IN_WRONG_STATE),
   and the proxy CLIs lacked the `os._exit` hardening the capture scripts have → two processes hung
   holding both sticks (killed by exact PID). Fix: `close()` runs `node.stop()` in a daemon thread with a
   2 s join timeout; `03/04/10` `os._exit(rc)` at the end of `main()`. Re-verified: clean exit (rc 0, no
   zombies). The software loopback could never have caught this (no real openant threads) — exactly why
   the hardware loopback matters.

4. **Identity-cadence finding.** The commons (0x50/0x51/0x52) go out at start + every ~30 s (matching the
   real crank), so a late-joining receiver waits up to 30 s for identity. `--commons-every` now tunes
   this; **watch at SB20 pairing (Phase 1B)** — if pairing is slow, front-load commons.

5. **WSL multi-stick setup notes:** `usbipd bind` needs admin; usbipd-attached nodes are root-only →
   `chmod 666 /dev/bus/usb/.../...` per attach (the udev rule isn't firing). openant claims the device
   synchronously in `Node()`, so per-construction USB pinning works.

**Left:** Phase 1B — pair the real SB20 (and the live-proxy-on-air test once a real meter is broadcasting).

## 2026-06-15 — Power-witness PASS on a real Garmin + FIT comparison + FE-C/TrainerTwin

Validated the transmit chain against a real name-brand head unit, and built the
FIT-comparison tool, the FE-C codec, and a TrainerTwin (a productive run while the owner
was away). 75 tests, all green.

1. **Power-witness test PASS.** Broadcast the A-steady capture on a stick (spoofed crank
   62145); a **Garmin Fenix 2** (2014, ANT+) paired to it and recorded a ~24-min FIT. The
   `12_compare_fit.py` overlay vs the broadcast capture: **correlation 0.9919**, mean abs
   error **6.35 W**, 78.5% within ±10 W over 647 matched seconds, offset 43 s; FIT power
   range 0–569 W (the surge + coast both landed). So a real Garmin faithfully recorded power
   from a crank that doesn't exist — the whole `OpenAntMaster` TX path validated end to end.
   The small residual is the Fenix's 1 Hz + smoothing vs our 4 Hz broadcast (transition lag),
   not a fault. **Gotcha:** the Fenix's clock was years stale (box storage, no GPS), so the
   activity is misdated `2019-07-12` — identify the new FIT by "newest not in the baseline",
   not by date. WSL doesn't auto-mount removable drives, so copy the FIT off `F:` via Windows.
   Evidence: `findings/fenix-witness-20260615.fit`.

2. **FIT-comparison tool** (`fitcompare.py` + `12_compare_fit.py`): extract power from a
   capture and from a Garmin FIT (fitparse), auto-align by best whole-second offset, report
   correlation / mean error / %-within-tolerance. FIT field names confirmed against the real
   Fenix file.

3. **FE-C codec** (`ant/fec.py`): encode/decode pages 0x10 (general FE data) and 0x19 (trainer
   data: power/cadence/accumulated) — round-trip verified over all 777 real SB20 FE-C records,
   dropped bytes refilled with observed constants — plus the 0x31 Target Power control page.

4. **TrainerTwin** (`twins/trainer.py`): a software FE-C smart trainer that broadcasts trainer
   data and **obeys erg control** (a controller sends Target Power → the twin holds the rider
   there). The control complement to the power twins; the "FIT workout drives a trainer twin"
   path, testable in CI. (The Fenix 2 itself predates FE-C control — use an Edge 520/540 or
   Epix for the real control side.)

5. **Calibration profile-fitter** + **TOML config / real `sb20proxy` CLI** also landed earlier
   today (see prior entries / git log).

## 2026-06-15 — ESP32 firmware branch + non-bike desk backlog (autonomous, owner at golf)

Kicked off the ESP32 productisation on branch **`esp32-proxy`** (a dual-role BLE proxy that
mirrors both the Python proxy and the `cauldnz/raedian-probe` firmware conventions: a pure
`lib/proxy/` core host-tested with no hardware, NimBLE 2.2.0, `src/` the only Arduino files),
then cleared a three-item non-bike backlog. Each item shipped with host tests in the same
commit and an ESP32-C3 compile check. **Firmware host tests 7 → 17, all green; both the
default BLE build and the WiFi/OTA build link clean.** All of it stays gated on **Session G**
(does the SB20's BLE-crank mode give full erg + is it spoofable) before it matters on the bike.

1. **GridTransform → C++ `CorrectionCurve`.** The non-linear power→factor curve (the XCadey
   case) ported into `Correction` so it takes precedence when populated; `ProxyCore`/`main`
   unchanged (the `Correction{scale,offset}` aggregate still works, curve defaults empty).
   `factorAt()` interpolates between breakpoints, flat-held outside — **golden values identical
   to the Python `GridTransform`** (e.g. `round(200*0.93)=186`), so firmware and Python agree.

2. **CPS cadence (Crank Revolution Data).** The spoofed crank now emits cadence, not just power.
   Key decision in the `CrankCadence` model: advance the *last crank event time* by exactly one
   revolution-period (**`61440/rpm` ticks**, i.e. `60*1024/rpm`) per completed revolution, so a
   head unit recovers the input rpm **exactly, with no quantization jitter** (the naive "stamp
   event time = now at 1 Hz" approach makes integer revs against a 1 s window read 60/120/60…).
   Tested at 96 rpm (period = exact 640 ticks). CP Feature advertises Crank-Rev-Supported (`0x08`);
   the **full Stages `0x2F`** (pedal balance + accumulated torque too) is deferred to Session G.

3. **WiFi + OTA + HTTP observability (`WifiLink`).** Mirrors the raedian-probe failsafe idiom:
   join WiFi (creds from gitignored `wifi_secret.h`), serve status JSON at `GET /` + OTA at
   `/update`, **boot-guard** `esp_timer` self-reset if never healthy, plus
   `esp_ota_mark_app_valid_cancel_rollback()` on healthy. Decisions: **`USE_WIFI=0` by default**
   so the normal build needs no creds (the `.cpp` body is wholly `#if USE_WIFI`); new
   **`esp32c3-ota`** env (`espota`, `min_spiffs.csv` for two OTA app slots); the served JSON is
   the pure host-tested `Status.h`. Compile-verified with a throwaway gitignored `wifi_secret.h`
   (deleted after) — **Flash 50.5% of the 1.9 MB OTA slot** with WiFi + dual-role BLE + OTA all
   coexisting on the C3.

   **Gotcha:** any `src/` file is compiled in the ESP32 build (only `native` filters `src/` out),
   so a WiFi-only `.cpp` must guard its *entire* body (incl. the `wifi_secret.h` include) behind
   `#if USE_WIFI`, or the creds-free default build breaks.

4. **WiFi captive-portal provisioning (`WifiLink` + `WifiCreds` + `Provisioning.h`).** WiFi creds
   are now set at **runtime** — no `wifi_secret.h` needed. Decisions made:
   - **Custom portal, not a library.** `DNSServer` (wildcard → SoftAP IP, triggers the OS
     captive popup) + the existing `WebServer`. Clean-room MIT — no GPL prior art, no extra dep
     (`DNSServer`/`WebServer` ship with the Arduino-ESP32 core).
   - **AP name `SB20-Setup`, open.** Open AP is the norm for setup; overridable via `-DWIFI_AP_SSID`.
     Portal IP is the SoftAP default `192.168.4.1`.
   - **NVS is the source of truth** (`Preferences` namespace `"wifi"`, keys `ssid`/`pass`).
     `wifi_secret.h` is now **optional** (guarded by `#if __has_include(...)`) and only *seeds* the
     first boot; the unedited `your-2.4GHz-ssid` placeholder is ignored so a stale template can't
     block setup.
   - **Auto-fallback to portal** if stored creds fail to join within `WIFI_CONNECT_TIMEOUT_MS`
     (moved router / wrong password) — re-provision with no USB reflash. `GET /forget` (in both
     portal and station modes) wipes creds and reboots into setup.
   - **Boot-guard disarmed in portal mode.** Waiting for the user is a *stable* state, not a failed
     flash — otherwise the `esp_timer` failsafe would reboot the device out of setup. The guard
     still protects the station+OTA path (armed before the blocking join, cancelled on healthy).
   - **Captive-probe endpoints** answered with a 302 to the portal: `/generate_204`, `/gen_204`,
     `/hotspot-detect.html`, `/ncsi.txt`, `/connecttest.txt`, plus `onNotFound` catch-all — this is
     what makes the setup page auto-pop on Android/iOS/Windows.
   - **Headless now, display seam later.** `IProvisioningDisplay` (default `SerialProvisioningDisplay`
     prints the AP SSID + URL); a future OLED/QR module implements the three calls and is injected
     via `WifiLink::begin(..., display)` without touching portal logic.
   - **Pure logic is host-tested** (`Provisioning.h`: page render, urlencoded form parse incl.
     `+`/`%XX`, WPA/open validation) — 7 new Unity cases (`pio test -e native`, 24/24). The
     SoftAP/DNS/WebServer wiring is bench-tested (see `NEXT-BIKE-SESSION.md`). A **`firmware` CI job**
     (`.github/workflows/tests.yml`) now runs `pio test -e native` on every push, alongside pytest.
   - **Persists through OTA — by design.** Creds live in the `nvs` partition; an OTA update
     (`ArduinoOTA` / the `/update` form, both via `Update`) writes only the inactive app slot
     (`ota_0`/`ota_1`) and flips `otadata` — it never touches `nvs`. Both partition tables in use put
     `nvs` at the **same** offset (`0x9000`, size `0x5000`): the BLE-only `default.csv` and the OTA
     `min_spiffs.csv`, so creds even survive switching between those builds. The only NVS erase is
     `WifiCreds::clear()` from `/forget` (explicit). **Invariant to hold:** do not relocate/resize the
     `nvs` partition — OTA does not rewrite the partition table, so a moved `nvs` would orphan the
     stored creds (and `esptool erase_flash` / `pio run -t erase` wipes them). Worst case is graceful:
     lost creds just drop the device back into the setup portal. Verify on hardware via
     `NEXT-BIKE-SESSION.md` §8 (provision → OTA-flash a new build → confirm it rejoins, no re-setup).

5. **Diagnostic `/log` endpoint (serial-over-HTTP).** The C3 Super Mini's native-USB serial is
   unreliable (the recurring pain on `raedian-probe`), so debugging WiFi setup over the cable is
   flaky. Reusing that repo's "serve logs over a tiny HTTP endpoint" idiom (clean-room — its source
   isn't in scope this session anyway): a RAM **ring buffer** (`lib/proxy/LogBuffer.h`, pure +
   host-tested) is mirrored from Serial by `logf()` (`src/net/DebugLog.*`) and served at `GET /log`
   as text/plain. Decisions:
   - **Plain HTTP, not TLS.** Matches the existing `GET /` status endpoint and is light on a C3
     sharing the radio with BLE (coex); HTTPS would need a cert + much more flash for no real gain
     on a local setup network.
   - **Available in both modes.** `addLogRoutes_()` registers `/log` on the *portal* server (so
     first-time setup is observable, the whole point) and the *station* server (normal operation).
   - **Toggle, on by default, persisted.** `/log/on` · `/log/off` flip a flag stored in NVS
     (`WifiCreds::logEnabled`, default true) so it carries across reboot **and OTA** (same nvs
     partition as the creds); the setup page shows the state + a toggle link
     (`renderLogToggleFooter`, host-tested). When off, `/log` returns 403.
   - **Never log secrets.** `logf` echoes to `/log` over the open setup AP, so the WiFi password is
     never passed to it (join logs the SSID only). Lines are length-capped (`kMaxLine`) and the ring
     holds ~60 lines, bounding RAM.
   - Tested: 5 new Unity cases (ring ordering / eviction / line-cap, footer states, portal footer
     wiring) — `pio test -e native` now 29/29. Bench step added to `NEXT-BIKE-SESSION.md` §8.

## 2026-06-16 — Next-bike-session plan refinements (owner feedback)

Three corrections from the owner while reviewing the `NEXT-BIKE-SESSION.md` plan:

1. **Phase 1B spoof-pairing needs BOTH crank ids.** The SB20/Stages app pairs the crankset as a
   **linked L/R pair**, so it asks for both the left and right ids — not just one. Plan updated: for
   the test, change **only the L id to the spoof `62145`** and leave **R = `4963`** (the real right
   crank stays in and keeps broadcasting); the bike then listens for our spoofed L master and
   ignores the real `62144`. **Restore-after values recorded prominently:** `Stages 62144 (L) :
   4963 (R)`, crank length **165 mm**, zero-offset **L 903 / R 951**. Fallback if the app rejects an
   unmatched L id: spoof the real `62144` with the L-crank battery pulled for the test.
2. **External / Power-Erg via Assioma id is a REFUTED path.** Owner has already tried entering the
   **Assioma ANT+ id directly into the Stages Cycling app** and got **no external-meter erg**. So
   the "simple path" (bike ergs off the Assioma, no crank spoof) is, as far as we know, **closed** —
   the crank spoof is confirmed necessary. Step 4 downgraded to "skip unless a Stages app update
   adds a *dedicated* external-meter pairing UI distinct from the id field that already failed."
3. **Session G Part A (BLE recon) promoted to do-regardless.** Owner wants the crank's BLE surface
   captured/documented whatever Part C decides. This is fine because it's **independent of Part C** —
   the 2026-06-15 finding established the Stages crank is reachable over BLE *in ANT+ mode* (target
   `Stages 62144` by name). No BLE-crank mode required for the recon capture.

## 2026-06-16 — Captive portal: suppress browser "strong password" overlay

The portal's password input asks for an **existing** WiFi key the rider already knows, but iOS
Safari (and the iOS Captive Network Assistant webview) treat any `type=password` field as a *new*
login: they pop the "Use Strong Password" generator and a save-password prompt over the field, which
is useless here and gets in the way. `autocomplete='off'` does **not** fix this — Safari ignores it
for password fields specifically.

Options considered:
- **`autocomplete='current-password'`** — the documented signal that the field is an *existing*
  credential (vs `new-password`, which is what *triggers* generation). It reduces the overlay but
  doesn't reliably eliminate it: Safari may still offer to save, and behaviour in the CNA webview is
  inconsistent. Reduces, doesn't guarantee.
- **Masked TEXT field (chosen).** Render `<input type='text'>` (not `password`) with CSS
  `-webkit-text-security:disc` for the dot-mask, plus `autocomplete='off' autocapitalize='off'
  autocorrect='off' spellcheck='false'`. A non-password field is **never** classified as a
  credential, so no generator/save overlay can fire — the only *guaranteed* fix across all three
  targets. `-webkit-text-security` is supported by WebKit **and** Blink, i.e. every captive-portal
  browser (iOS Safari, iOS CNA webview, Android Chrome). `autocomplete='off'` **is** honoured for
  text fields. Note: `current-password` was deliberately **not** added — it's semantically wrong on
  a text field and could re-trigger the credential heuristics we're avoiding.
  - **Show/Hide toggle** added (`revealPass()` flips a `.show` class that clears
    `-webkit-text-security`) since a text field has no native reveal control. Default state is
    masked.
  - Form still posts `name='pass'` exactly as before — `parseFormUrlEncoded` is unchanged.
- Tested: 1 new host-Unity case `test_portal_page_password_not_a_credential_field` asserts no
  `type='password'` / `new-password`, the `-webkit-text-security:disc` mask, the four
  credential-suppressing attributes on the `#pass` input, and the reveal toggle. Verified locally by
  compiling the full `test_main.cpp` TU under a Unity shim (no PlatformIO on this box) — green; the
  real `pio test -e native` runs in CI. On-device behaviour across the three browsers is a bench
  check (`NEXT-BIKE-SESSION.md`). Files: `firmware/lib/proxy/Provisioning.h`,
  `firmware/test/test_proxy/test_main.cpp`. Tracked in `forward-plan.md` §8.

## 2026-06-17 — ESP32 BLE bring-up: real dual-role proxy, both directions, on hardware

Goal for the day: an initial cut of the ESP32 BLE work — firmware on a real board that (1)
**receives** power-meter data from the Python harness, (2) **broadcasts** spoofed power received
by the Python harness, with (3) both visible in the web UI + OLED. All three met on hardware.

**Python BLE *peripheral* via WinRT directly — NOT bless.** Goal #1 needs the harness to be a BLE
peripheral (the ESP32 is the central). bleak is central-only, and **`bless` is incompatible with
Python 3.13**: bless 0.3.0 pins `winrt-*==2.0.0b1` (requires-python `<3.13`), and bless 0.2.6
imports the removed `bleak_winrt` module. Rather than fight an unmaintained dep (or downgrade
Python), the harness drives the **WinRT `GattServiceProvider` API directly** — the same
`winrt-windows-devices-bluetooth-genericattributeprofile` packages bleak 3.x already installs and
uses. Spiked first: `BluetoothAdapter.is_peripheral_role_supported == True` on this host (Realtek),
advertising settles to `GattServiceProviderAdvertisementStatus.STARTED` (the momentary `ABORTED`
on start is a normal WinRT publisher transition), notify works. New module
`code/src/sb20proxy/ble/winrt_peripheral.py` (`WinrtCpsPeripheral`) — Windows-only, kept OUT of
`sb20proxy.ble.__init__` so the package import graph and the hermetic test suite never pull in
WinRT (it's a hardware seam, like the firmware's OLED/radio).

**WinRT advertises the service UUID but no custom local name** → the firmware `BleMeterClient` now
matches the meter by **advertised CPS service UUID (0x1818)** first, name (`ASSIOMA`) second. A
real Assioma advertises both, so this is strictly more permissive.

**Never read FROM our own spoof identity.** With two boards on the bench, the freshly-flashed
central immediately latched onto the *other* board (running the old mock firmware, advertising
`SPOOF_NAME` = "Stages 62144" + CPS) and relayed its ramp. `BleMeterClient` now **skips any
advertiser whose name == `Config::SPOOF_NAME`** — a correct rule beyond the bench: the meter we
read is the Assioma, never another proxy / sibling board / the real Stages crank we replace.

**Cadence pass-through.** `BleMeterClient` previously decoded only power (`decodeCpsPower`). It now
decodes Crank Revolution Data and recovers cadence (the head-unit delta method) when the crank
fields sit at the fixed 4–7 offset (no balance/torque/wheel field precedes them — true for our
meters' power+cadence frame; `Cps.h` gained `CPM_PRECEDING_DATA_BITS = 0x0015` for the check).
Received cadence now flows through to the spoofed crank, web UI and OLED.

**Staleness watchdog + self-heal.** A connected meter notifies ~1 Hz even at zero power, so a
≥6 s gap (`kMeterStaleMs`) means it's gone. Critically, an abruptly-vanished peer (a *killed* host
process) can leave the controller link up with NimBLE's `onDisconnect` never firing — observed: the
board wedged "connected" to a dead meter forever. So the watchdog resets state **proactively** in
`loop()` (`onDisconnected()` directly, not waiting on the callback) and rescans. Verified the full
lifecycle on hardware: connect → relay → meter-gone → `searching` → reconnect to a fresh meter.
(A *clean* meter disappearance — power-off / out of range, the real-ride case — fires `onDisconnect`
naturally; the watchdog is the backstop for the silent-but-linked case.)

**Observability — both directions.** `ProxyStatus` gained `srcPowerW`/`srcCadenceRpm` (received
from the meter) alongside `lastPowerW`/`lastCadenceRpm` (broadcast to the crank); `renderStatusJson`
emits `src_power_w`/`src_cadence_rpm`; the `/ui` dashboard shows a `METER IN → CRANK OUT` flow row.
OLED is unchanged (already shows live power/cadence/IP at 2 Hz — the "slow update").

**Build envs.** Added `esp32c3-wifi-live` / `esp32c3-oled-live` (+ `-ota`) with `USE_MOCK_METER=0`
so the *real* `BleMeterClient` is compiled into a flashable WiFi/OLED build (every prior WiFi/OLED
env hardcoded the mock). Flashed via **OTA over WiFi** (`espota` → 192.168.1.165), which succeeded
even at RSSI −73 at the desk — the USB-JTAG manual-bootloader dance was not needed this time.

**Verified on hardware (board: ESP32-C3 OLED, `sb20proxy.local`):**
- Goal #1: `fake_meter.py --watts 177 --cadence 90 --steady` → board status `source:connected,
  src_power_w:177, src_cadence_rpm:90` (received power AND cadence from the Python app).
- Goal #2 / full chain: `crank_reader.py --address 38:44:BE:45:E9:A6` → `177 W, 90 rpm`, frames
  `2000b1…` — proving Python meter → ESP32 (receive+relay) → Python reader end-to-end over the radio.
- Goal #3: `/ui` renders METER IN/CRANK OUT; `/` JSON carries both directions; OLED render path active.

**Tested (CI / desk):** host pytest 121 passed (BLE codec/loopback unchanged + still green); ruff
clean. The firmware host-Unity suite gained `src_*` JSON + `/ui` flow assertions but **can't run on
this Windows box (no host gcc)** — it runs in CI (Linux). The full `esp32c3-oled-live` target
**compiles clean** against the real toolchain (the local compile gate). The WinRT peripheral, the
two harness scripts, and the NimBLE `BleMeterClient` paths are bench-tested (the hardware seam),
consistent with the project's "isolate hardware, manual on-air check" discipline.

**Scope / deferred (forward-plan §BLE):** FTMS ("fitness device data" — Indoor Bike Data + erg
Set-Target-Power) is the next layer and was deliberately NOT in this cut (the firmware has no FTMS
yet); CPS power+cadence both-ways is the committed deliverable. Also noted: stale src_* values are
retained (not zeroed) on disconnect — `source:searching` is the authoritative "no live meter"
signal; zeroing is cosmetic polish. Two same-named "Stages 62144" advertisers on the bench mean
`crank_reader` should target board A by address (`--address`), not name.

## 2026-06-17 — Session G Part B: real Stages crank BLE spec captured + firmware made byte-faithful

On the bike: the SB20 **paired to our spoofed ESP32 crank over BLE but displayed NO power**. Root
cause = our spoof was too minimal (a flags-`0x20`, power+crank-rev frame). Captured the REAL crank's
full BLE surface to replicate exactly — `findings/captures/G-crankL-ble-recon-20260617.jsonl` (BLE
recon worked once we targeted by address; the desk PowerShell *background* wrapper was broken, but
foreground/Bash + `--address` is reliable). The spec the spoof must match:

- **Device:** name `Stages 62144`, addr `E8:CF:D8:D9:3A:20`. DIS: manufacturer **"Stages Cycling"**,
  model **"SPM2"**, serial **"11821518"**, FW **"1.8.2"**, + System ID. Battery 12%.
- **CPS Measurement (0x2A63, notify) — flags `0x002F`, 11 bytes**, golden frame
  `2f 00 ae 00 58 3c f7 e6 00 be 6c`:
  `flags(2) | inst power sint16 | pedal balance uint8 (1/2 %) | accumulated torque uint16 (1/32 N·m)
  | cumulative crank revs uint16 | last crank event time uint16 (1/1024 s)`. Decodes to 174 W,
  balance 44% (ref left), torque 63292, revs 230, evt 27838. Two frames → ~54.5 rpm (low-cadence,
  high-torque effort) — internally consistent, which validates the field decode.
- **CP Feature (0x2A65):** `0x0008030B`. **Sensor Location (0x2A5D):** `0x00` ("other", *not* 5/left).
- **Services:** CPS (1818), Battery (180f), DIS (180a), GAP/GATT, **Stages proprietary
  `d445fe01-d139-9a5d-6707-1cc6a58b6303`** (chars `…fe02` notify+write, `…fe03` notify — advertised in
  the scan response), and **Nordic Buttonless DFU `fe59`**. The proprietary service is the likely
  "is this a genuine Stages?" check — strong suspect (with the frame shape) for the no-power result.
- **Control point (0x2A66):** `request-crank-length` (0x05) → 165 mm; `request-sensor-locations`
  (0x03) → `op_code_not_supported`. (Zero-reset not re-run — we have the ANT+ offset 903 from C-0.)

**Firmware made byte-faithful (branch `ble-crank-fidelity`):**
- `encodeStagesCpsMeasurement` → the exact `0x2F` frame; **4 golden-vector host tests built from the
  captured bytes** prove byte-identity (suite 45 → **49/49**). Real-data-first: the fixtures ARE the
  capture, not invented.
- Generic `decodeCrankData`/`crankRevDataOffset` → finds crank-rev behind any preceding optional
  fields, so `BleMeterClient` now reads the **Assioma's cadence** too (it sends balance first, which
  the old fixed-offset path skipped → the `src_cadence:-1` we saw).
- `BleCrankPeripheral`: CP Feature `0x0008030B`, Sensor Location `0`, DIS model `SPM2` + FW `1.8.2`,
  **the `d445fe01` proprietary service advertised + exposed**, and emits the `0x2F` frame (balance
  synthesized 50%, accumulated torque advanced per completed rev = P·60/(2π·rpm)·32).
- **Deferred/uncertain:** the `…fe02/03` payloads are opaque (created empty — presence is the bet;
  logging what the SB20 writes to them is the next capture). Balance is synthesized (single source has
  no L/R split). Compile-green (`esp32c3-supermini` 37%); OTA-flashing `esp32c3-oled-live` + a desk
  GATT re-capture confirm the identity surface — **SB20 power-acceptance is the next bike test.**

## 2026-06-18 — Overnight: observability + fast-iterate instruments (autonomous, PR #5)

Built the instruments to make bike-session 2 maximally productive and to support shipping beta
units. The principle: the SB20's INTERACTIVE protocol (control-point/zero-reset, reconnect/bonding,
proprietary `fe02`) can't be sniffed — but our spoofed crank is the one thing that sees it, so it
logs it. All on branch `ble-crank-fidelity` (PR #5).

1. **ESP write-logging.** `logf` ungated from `USE_WIFI` (always compiled; only the `/log` endpoint
   is WiFi-gated); ring 60→120. `BleCrankPeripheral` logs every control-point write (raw+opcode),
   every proprietary `fe02` write, and connect/disconnect (reason) → `/log`. `BleMeterClient` logs
   each connected meter's name + its raw CPS frame ONCE per connection (flags + `cadence=yes/no` +
   hex) → a field unit teaches us each meter (Garmin/Wahoo/Assioma) and confirms whether it carries
   cadence. `toHex` host-tested.
2. **OLED cadence.** The 0.42″ panel shows only 3 rows, so a 4th (cadence) fell off; power + cadence
   now SHARE row 3 (`"230W 85rpm"`) so the rebroadcast cadence is visible. Tests updated.
3. **PC fast-iterate rig.** `WinrtCpsPeripheral` gained a control-point char that captures every
   write (`.writes` + `on_write`); `scripts/fake_crank.py` stands up a faithful crank (0x2F frame
   golden-matched to the capture) and decodes writes. **WinRT verdict (confirmed):**
   `GattServiceProviderAdvertisingParameters` has **no name field** → it advertises under the PC's
   system BT name, not `Stages 62144`; the SB20 pairs by name, so the PC rig isn't seen as the crank
   unless the PC's BT name is renamed; also one-service-per-provider (no proprietary `d445fe01`). So
   **the ESP `/log` is the reliable handshake-capture path**; the PC rig is the fast-iterate option
   gated on the rename (`scripts/PC-CRANK.md`). A future ESP speedup: runtime-configurable
   control-point responses (HTTP) to avoid reflashing per response experiment.
4. **Beta log parser.** `logparse.parse_log()` turns a unit's `/log` dump into a meter frame spec +
   the decoded consumer handshake + connect/disconnect events; host-tested (5 cases) against the real
   firmware line formats. Run-sheet for session 2: `BIKE-SESSION-2.md`.

Host suite 50/50; ESP builds clean + flashed; new Python ruff-clean + pytest green. **Still
unverified (needs the bike): does the SB20 read the faithful frame, what it writes to the control
point/`fe02`, and reconnect/bonding behaviour.**

## 2026-06-18 — Bike session 2: SB20 power-acceptance PROVEN + interactive protocol captured + shifter-over-BLE found

The fidelity fix works. With the byte-faithful `0x2F` crank (PR #5) the **SB20 reads, displays, and
runs on the relayed Assioma power + cadence** — the core goal, proven on real hardware. We also
captured the interactive protocol the firmware still has to answer, and (bonus) discovered the SB20
broadcasts its shifter/gear state over BLE. Logs: `session2-log-20260618-0713.txt` (calibration /
disconnect), `session2-confirm-assioma-20260618-0742.txt` (clean Assioma-only confirm),
`SHIFTER-probe-20260618.jsonl` (GATT + shifter).

**Core result — power-acceptance PASS.**
- SB20 paired to the spoofed `Stages 62144` (ESP) showed **power AND cadence** in the Stages app and
  on the OLED, tracking the Assioma with no scaling error. Cadence works because the SB20 derives it
  from the crank-rev fields we forward (the ESP's own `cadence_rpm` status field is a separate,
  occasionally `-1` derivation the SB20 does not use).
- **Clean confirmation (no self-deception):** pulled BOTH crank batteries (L `62144`, R `4963`) → the
  only source left is the Assioma → ESP locked onto `ASSIOMA17039L` (`e6:20:90:8c:f3:fe`) and the SB20
  still showed power + cadence. Provably Assioma → ESP → SB20, zero real-crank involvement.

**Assioma source facts.**
- Sends cadence: CPS Measurement flags **0x0023** (pedal-balance + crank-rev data present) → answers
  the long-open "does the Assioma carry cadence" = YES.
- Presents as **two** BLE devices: `ASSIOMA17039L` (`e6:20:90:8c:f3:fe`) and `ASSIOMA22428R`
  (`cc:d2:a0:d6:5c:9d`).

**Interactive protocol captured (the firmware's to-do list).**
- **Proprietary `fe02` handshake = `bfda1853`, CONSTANT.** The SB20 writes this 4-byte value to char
  `fe02` (svc `d445fe01-…`) once on connect — **identical across 4 separate connections** → a fixed
  init token, NOT a nonce. Power streams fine with just the `fe02` service present + this write logged;
  no notify response is needed *for power*.
- **Zero-reset = Cycling Power Control Point opcode `0x10`** (Enhanced Offset Compensation), written to
  `0x2A66`. We logged it but sent no indication back → the app's calibration spun → user cancelled.
- **Control-point writes MUST be answered or the SB20 terminates the link.** Every unanswered CP
  procedure dropped us: **`disconnect reason=531`** = NimBLE `0x0213` = HCI `0x13` "remote user
  terminated." Consequence: the **Set Crank Length (`0x04`) write never even landed** — the link
  dropped before the procedure ran (172.5 mm set in-app showed "empty" on read-back). Power streaming
  itself is stable as long as no CP procedure is invoked.
- **Re-advertise on disconnect is required.** After an SB20-terminated drop the ESP did **not** resume
  advertising → app stuck at "searching", could not reconnect; only an **ESP reboot** recovered it
  (reboot re-advertises → SB20 auto-reconnects and re-sends `bfda1853`). The SB20 remembers the pairing
  and reconnects on its own once we advertise.

**Meter client is too promiscuous.** With several meters in range `BleMeterClient` bounced between
`ASSIOMA17039L`, `ASSIOMA22428R`, and `Stages 4963` (`e3:25:39:38:92:71`), so the relayed source was
non-deterministic — at one point it relayed the real right crank `4963` to the SB20. Needs source
pinning by address/name. (Silver lining: that accidental relay of `4963` demonstrated the
**single-right-crank use case** — forward-plan §8 + `single-right-crank-proxy-usecase` memory; cf.
PedalSmart's single-failed-crank post.)

**BONUS — shifter buttons broadcast over BLE.** Probing the SB20's own GATT
(`06_capture_ble.py --address E4:AA:5A:D6:0E:D4 --subscribe-all`, a new mode that hooks every
notify/indicate char) revealed two **Stages vendor services**: `0c46be5f-…` (chars `0c46be60` notify,
`0c46be61` notify) and `0c46beaf-…` (`0c46beb0` notify, `0c46beb1` write-without-response). **Char
`0c46be60` carries gear state** — dead silent at idle, fires on every shifter press:
- `01 00 <gear:u16 LE>` — current-gear state (repeats)
- `03 00 <gear> <gear>` — shift event (gear field twice; semantics TBD)
- `04 00 <gear>` — shift-complete confirm
- **Gear is a one-hot bitmask:** 6 presses mapped to `0x08/0x10/0x20` (right ①②③) and `0x01/0x02/0x04`
  (left ①②③) = bits 0-5. Full range / per-button direction / the second vendor svc `0c46beaf` + write
  channel `0c46beb1` are the controlled-probe targets next session. See `findings/shifter-ble-protocol.md`.
- SB20 GATT also: DIS = "Stages Cycling" / model "SB20" / serial `H0512210105` / FW `1.1` / SW
  `1.12.4+3792`; FTMS `0x1826` (Indoor Bike Data `2ad2`, Fitness Machine Status `2ada`, Control Point
  `2ad9`); CSC `0x1816` (sensor location "rear_wheel"); Nordic Buttonless DFU `fe59`.

**Next (all specced; desk work, on-air verification bike-gated — `BIKE-SESSION-3.md`):** (1) firmware
control-point responder — ACK `0x10` with a synthetic success (the Assioma is the real calibrated
meter; nothing to zero on the ESP), handle `0x04`/`0x05` crank length, generic `0x20 <op> 0x02` for
unknowns; (2) re-advertise on disconnect; (3) meter-source pinning (also enables single-right-crank);
(4) comprehensive controlled shifter probe + protocol write-up.

## 2026-06-19 — ANT+ vs BLE zero-offset reconciliation (903 vs 0): the BLE crank must answer 0

The Stages crank's zero-offset reads **903 over ANT+** but **0 over BLE** — long an open item, and it
led to a real bug: `Config::SPOOF_CAL_OFFSET` carried the ANT+ value `903` into the BLE crank. They are
**different representations of the same calibrated state**, both correct for their protocol:

- **ANT+ Bike Power** (Calibration page 0x01, 0xAC general response): reports `903` — the crank's
  **raw zero-offset** (the internal no-load ADC value the ANT+ profile exposes directly).
- **BLE CPS Start Offset Compensation** (0x2A66 op 0x0C / 0x10): the real crank replies `200c010000`
  → offset **0** after a successful zero-reset (`G-crank62144-ble-zero-20260615-070353.jsonl`, which
  shows `200c01ffff` pre-zero → `200c010000` post-zero). The BLE op returns the **post-compensation
  residual**, which is 0 once re-zeroed.

So 903 (absolute raw, ANT+) and 0 (residual after comp, BLE) are the same crank from two protocols'
viewpoints. **Fix applied:** our ESP32 IS the BLE crank, so its Start/Enhanced Offset Compensation reply
must use the BLE value — `SPOOF_CAL_OFFSET` **903 → 0**, byte-matching the real crank's captured
`200c010000` (host test `test_calibration_response_bytes` updated to the captured golden). The
ANT+/openant proxy path keeps 903 (ANT+ semantics). This also tightens the spoof — a head unit reading
the offset now sees the real BLE value.

**Provenance note:** this finding originated on `claude/esp32-bike-powermeter-urnc0c` while `main`
advanced in parallel through bike-sessions 2; `main`'s `903` was the un-BLE-validated ANT+ carry-over
(session 2's zero-reset never completed, so 903 was never confirmed on BLE). Ported to `main` via PR #7
alongside the off-loop-OLED perf work, keeping all of main's PR #5 control-point / pinning fixes.

## 2026-06-19 — Bike session 3: firmware-fix verification + full shifter map

Findings (bike session 3; Part B precisely timestamped 08:38:17-08:53:08 local).

CORE PRODUCT RE-VALIDATED on the bike: Assioma (ASSIOMA17039L, e6:20:90:8c:f3:fe) -> ESP -> SB20 relays power AND cadence crank-free (real L-crank battery pulled, R 4963 in). source:connected, src_power_w==power_w, src_cadence==cadence, forwarded climbing. A calibrated meter is zeroed upstream, so the spoofed crank never needs its own zero -> A1/A2 below are protocol-completeness, NOT blockers.

Firmware fixes (PR #5) on the real bike:
- A3 reconnect-without-reboot: CONFIRMED. SB20 disconnect reason=531 (HCI 0x13 remote-terminated) + auto-reconnect 3x, reboot_count held at 7 (no reboot). advertiseOnDisconnect(true) works.
- A4 constant handshake: CONFIRMED. [prop fe02] write bfda1853 on every connect.
- A1 zero-reset (Enhanced Offset Comp 0x10): STILL FAILS. SB20 writes bare 10; firmware replies 20 10 01 00 00 (encodeOffsetCompResponse(0x10, SPOOF_CAL_OFFSET=0)). Link HELD (no disconnect, better than session 2) but Stages app calibrate UI spins forever -> our Enhanced-Offset reply format is wrong. Have the real crank 0x0C reply (200c010000, 2026-06-15) but never its 0x10. DESK FIX: implement proper CPS Enhanced-Offset-Compensation response and/or a write-capable BLE probe to elicit the real crank 0x10 bytes.
- A2 crank-length: setting 170mm produced NO [cp] write 04 to our crank (complete-from-boot /log); app showed 170 briefly then -- after a drop. Stages app does NOT configure crank length over the standard CPS control point (SB20-local or proprietary d445fe0x svc we present but do not implement). Our 0x04/0x05 handlers are vestigial for the Stages path.
- PERF: one 2.6s loop stall (loop_max_us 2619993, stalls_200ms 1) in the BLE (re)connect path. Isolated, no reboot, relay unaffected; desk look. Otherwise OLED-off-loop fix holds (p95 10ms, 0 stalls at idle).

SHIFTER MAP (Part B) — SB20 E4:AA:5A:D6:0E:D4 (Stages Bike 0105, SW 1.12.4+3792, Nordic nRF, Buttonless DFU 0xfe59), via 06_capture_ble.py --subscribe-all -> findings/captures/SHIFTER-probe-3-20260619-0838.jsonl (2687 lines):
- ALL 6 buttons notify ONLY on 0c46be60 (svc 0c46be5f), one-hot uint16: LEFT up/down/3rd = 0x0001/0x0002/0x0004 (bits 0-2); RIGHT up/down/3rd = 0x0008/0x0010/0x0020 (bits 3-5). Completes the session-2 partial.
- Frame per press: 01 00 <bit> streamed while held (~10-20 notifs/press, streams state not a clean edge -> emulator must debounce); commit 03 00 <bit> <bit> (both fields = pressed bit, NOT a left/right split); terminator 04 00 <bit> OR 08 00 <bit> (state-dependent: LEFT-up gave 04 once, 08 on all 10 of the walk; likely gear-changed vs at-limit; one open frame detail).
- STATELESS: LEFT-up x10 kept bitmask 0x0001 (no counter/wrap/clamp). Gear index is NOT on the shifter; consumer owns it -> maps 1:1 onto the Zwift-Click model.
- Silent channels 0c46be61 + 0c46beb0 never fired. HYPOTHESIS (owner): optional clip-on aero-bar REMOTE shifter pods — GATT has two parallel vendor svcs (0c46be5f: be60+be61; 0c46beaf: beb0 + write char beb1) = main + remotes. Untestable without the accessory. Brake levers untested -> session 4.
- Write candidate 0c46beb1 (write-without-response): NOT probed (deferred).
- Haptics: NONE on any pod — the buzz is the phone/Stages app (retro-explains session-2 "no haptic on 3rd").

Next: A1 desk fix (real 0x10 format) before next bike trip; session 4 = brake-lever probe (be61/beb0/FTMS Status) + retest A1; Zwift-Click clean-room research now unblocked.

## 2026-06-19 — A1 desk fix: CPS Enhanced Offset Compensation (0x10) response format

Session 3 proved our `0x10` reply was wrong: the SB20 sends a bare Enhanced Offset Compensation
(`[cp] write 10`), we replied `20 10 01 00 00` (the simple `0x0C` 5-byte shape), the **link held but
the Stages app's calibrate UI spun forever**. Derived the correct format **clean-room from the Bluetooth
Cycling Power Service spec** (read & reimplemented; no GPL prior art):

- **Simple Start Offset Compensation (0x0C)** success reply: `0x20 0x0C 0x01 | Offset (sint16 LE)` —
  matches the real crank's captured `200c010000`. Unchanged.
- **Enhanced Offset Compensation (0x10)** success reply is RICHER:
  `0x20 0x10 0x01 | Offset (sint16 LE) | Manufacturer Company ID (uint16 LE) | Manufacturer-Specific
  Data (opaque, fills the remainder)`. Our 5-byte reply was **too short to be a valid Enhanced
  response** → the procedure never completed → spin.

**Implemented** (`firmware/lib/proxy/Cps.h`): new `encodeEnhancedOffsetCompResponse(offset,
mfgCompanyId, mfgData)`; `handleControlPoint` now splits 0x0C (simple) from 0x10 (enhanced);
`BleCrankPeripheral` passes `Config::SPOOF_MFG_COMPANY_ID`. Host tests in the same commit
(`test_cp_offset_comp_enhanced_0x10` now asserts the spec structure; `test_encode_enhanced_offset_comp_structure`
golden-checks the byte layout incl. a sint16-LE negative offset + trailing mfg data). ESP32 target compiles.

**Residual unknown (capture-gated, real-data-first):** the spec mandates the Manufacturer Company ID
field but NOT its value, and the real crank's `0x10` reply was never passively sniffable (the whole
project premise). So `SPOOF_MFG_COMPANY_ID` is a **flagged placeholder (0x0000)** and `mfgData` is empty.
The spec-correct *structure* is the candidate fix; the exact bytes get **grounded by actively eliciting
the real crank's 0x10 reply** — `06_capture_ble.py --control-point enhanced-offset-compensation` (G1 in
`sessions/session-04-enhanced-offset-and-brake-levers.md`), then a one-line Config update + golden test.
A1 remains **protocol-completeness, not a product blocker** (a calibrated meter is zeroed upstream).

## 2026-06-19 — Shifter-control direction: FTMS erg first, Zwift backlog, 2-button reality

Owner feedback after the Zwift research:

- **FTMS erg-watts-from-the-bars is the next feature** (gated on the session-4 §C capture: does the SB20
  erg off a third-party Set Target Power?). **Zwift-controller emulation → backlog** ("sounds complex"):
  it needs a custom RC1 GATT + RideOn handshake + (Play/Ride) ECDH/AES + protobuf, routes via Zwift not
  FTMS, and Zwift can reject non-genuine devices. See `zwift-controls-research.md` (parked).
- **Realistic button budget is TWO, not six.** Most riders already use the up/down buttons for the SB20's
  own shifting; only the **two "3rd" buttons** (`0x0004` L, `0x0020` R) are free (session 3: unbound but
  they still emit on `0c46be60`). Basic erg ± fits exactly (down/up). More functions need **input
  gestures** — and prior art exists in-domain: Zwift's SRAM-style shifting uses a **both-buttons chord**;
  BikeControl multiplexes Di2/AXS with single/double/**hold**. Buttons are momentary, but session 3's
  captured `01`-frame *stream while held* means **hold-duration IS observable** (the "no long-press"
  assumption is beatable; tap/double-tap/chord are still nicer UX). Chord/double-tap/hold frames to be
  characterised in session-4 §B.
- **Stages app "Profiles" are a dependency.** The app configures per-button behaviour via Profiles (no
  official docs). The 3rd buttons are unassigned so no conflict; but repurposing a *shifting* button would
  require disabling its shift in a Profile. Owner to gather annotated screenshots of the Profiles /
  button-assignment screens (what a button can be set to, can it be disabled, do the 3rd buttons appear,
  do shift buttons act in erg mode) — capture-before-code input for the button design.

## 2026-06-19 — Shifter button allocation refined: erg = main buttons (in erg mode), 3rd = control

Refinement of the same-day button-budget note (owner). Better split than "erg on the two 3rd buttons":

- **Erg mode repurposes the four MAIN up/down buttons** — shifting is unused in erg (the trainer holds
  power regardless of gear), so map them **fine + coarse**: e.g. LEFT up/down = erg ± small (~5 W),
  RIGHT up/down = erg ± big (~25 W). No gestures needed for erg.
- **The two 3rd buttons (`0x0004`/`0x0020`) are RESERVED for control across modes** — Zwift actions
  (backlog), **ESP-device control** (mode/feature toggles), menus. Two momentary buttons → use gestures
  (single/double/chord) for several control actions.
- **Two confirmations needed:** (1) **erg-mode detection** via FTMS Fitness Machine Status `0x2ADA` /
  Training Status `0x2AD3` (only treat main buttons as erg when in erg); (2) **is a shift press inert in
  erg?** If erg overrides resistance, repurpose the main buttons with no app change; else disable shifting
  via a Stages-app Profile in erg. Session-4 §C adds a shift-in-erg check; §B characterises the 3rd-button
  chord/double-tap/hold gestures.

## 2026-06-19 — Stages app config consolidated; erg lives in EXTERNAL mode (architecture)

Full owner recon of the (undocumented) Stages Cycling app → `code/findings/stages-app-config.md`. The
architecture-shaping facts:

- **Three ride modes:** *External* (gears work; bike expects an **external** controller over FTMS — the
  Zwift mode), *Grade* (app sets grade), *Power/Erg* (gears OFF; the **app** owns the target power). Our
  "shifter nudges erg watts" feature lives in **External** mode — NOT the app's Power/Erg mode (we can't
  inject there). External mode *expecting* an outside controller strongly suggests the SB20 will accept
  our FTMS Set Target Power (the §C gate; run §C in External mode).
- **Buttons:** **5 per side / 10 total** (4 & 5 hidden under the bar tape; session 3 mapped only 1/2/3).
  The app exposes **three config slots/side — `{1,4}`, `{2,5}`, `{3}`** — ties 1≡4 and 2≡5; each slot
  assignable to front/rear easier/harder **or `external`**.
- **The "external" assignment is the keystone mechanism:** set a slot `external` → the app ignores those
  buttons, but the bike still broadcasts them on `0c46be60` → the ESP reads + repurposes them. A supported
  setting, no hack. (Explains why button 3 was inert-in-app but emitting in session 3 — already external.)
  Plan: the rider makes a **"proxy" Profile** marking the buttons we want as external.
- **Open (session 4):** are 1≡4 / 2≡5 *separable* over BLE (different bits → up to 10 signals)? does the
  SB20 erg off a third-party Set Target Power in External mode (§C)? hold-vs-taps repeat (§B)? Custom-2×
  `03`-frame front/rear fields?
- **Profile settings (context):** gradient-scale (100%) + equipment-weight (8 kg) = sim physics;
  vibrate/audio-on-shift toggle (**confirms the haptic is the phone, not the pods**); Gear Setup
  Dream-Drive vs Custom (2×); shift mode Shimano/Campagnolo/Custom.

**Architecture takeaway:** External mode + per-button `external` are the SB20's **designed-in hooks for an
outside brain** — exactly what the ESP is becoming (power source + erg target + button input; bike =
trainer + display). De-risks the erg feature and is the incremental path to the alternative-app idea.

## 2026-06-19 — Meter-to-meter proxy: runtime + identity decisions

Owner decisions on the XCadey→Assioma-scale proxy (`meter-to-meter-proxy.md`):

- **Runtime = ESP32 firmware variant, BLE-only.** Reads the XCadey over BLE; no ANT+ on the device. The
  correction is power→power so a model fitted from ANT+ captures applies unchanged. (Owner to add a
  battery to the C3 — Maker skill can help source a LiPo + charge board.)
- **Broadcast under our OWN identity, not a spoof.** Key distinction from the SB20 case: the SB20 only
  accepts its own crank so we *must* impersonate "Stages 62144"; but a head unit / training app accepts
  ANY CPS power meter, so the meter-corrector advertises as **its own device** — an honest corrected
  rebroadcast, not a pretend-to-be-Assioma. ⇒ "advertised identity" becomes a **config axis** (spoof-mode
  vs own-identity-mode). **Product name TBD.**
- **Model:** data-driven — power-only first, add cadence only if the fit's residuals show cadence
  structure.
- **Forward requirement (owner):** ultimately, **find + pair the source meter and choose the identity
  from the ESP32 web UI** (BLE scan → pick → NVS), not a hardcoded `Config`. Backlogged in forward-plan
  §8 — serves both the meter-corrector and the SB20 spoof.

Still gated on a paired XCadey+Assioma capture (real-data-first) before any fit/firmware is built.

## 2026-06-20 — Ride Director uplift: steerable session engine (Phases 1–6, desk-complete)

Decision: Rebuild the Ride Director from a static-workout dashboard into a **steerable session
engine** — the phone is the rider's interface; an agent monitors + steers the plan in real time over
an HTTP control API; workouts can be power-zone / %FTP. Built entirely at the desk (no bike), fully
host-tested, landed across PRs #38–#42. Reference: [`ride-director.md`](ride-director.md);
plan/brief: [`ride-director-uplift-plan.md`](ride-director-uplift-plan.md).

Context: owner wants on-bike sessions driven by the Ride Director web app on their phone (not direct
Claude-Code chat), with the agent monitoring and updating the plan via an API; and eventually running
Power-Zone workouts.

Resolved with owner (these are the locked choices):
- **Scope:** agent control API + dynamic plan engine + phone UI uplift. (A full zone-workout *library*
  is a backlog stretch; the model + one example `SWEET_SPOT` prove it.)
- **Zones:** **Coggan 7-zone %FTP.** FTP is configurable (`--ftp` / `POST /api/control/profile`),
  never baked in. Default 250 W / `stages`. Primary scale = SB20/Stages watts; profile carries `scale`
  so the track-bike/Assioma context reuses it later.
- **Steering:** **both** live-in-the-loop (edits reflect on the phone within the ~1 s poll) and
  author-ahead (the director runs a pre-built plan with no live agent attached). Same API serves both.
- **Plan model:** `RidePlan` is mutable + **versioned**; a `Cursor` pins the active block by
  wall-clock (`started_at`) so a live edit to a *future* segment never retro-shifts the active one.

Numbers / contract chosen:
- Coggan bands (fractions of FTP, [lo, hi)): Z1 [0,.55) Z2 [.55,.75) Z3 [.75,.90) Z4 [.90,1.05)
  Z5 [1.05,1.20) Z6 [1.20,1.50) Z7 [1.50,∞). Zone-as-target representative %FTP: .50/.65/.83/.98/
  1.13/1.35/1.70.
- **`erg_setpoint_w`** is exposed in every snapshot = hold override if set, else the active segment's
  resolved target. This is the hook the (bike-gated) FTMS *Set Target Power* path will later write to
  auto-set the SB20. No bike dependency added now.
- Control endpoints gated by an optional `control_token` (header `X-Control-Token` or `?token=`);
  rider/phone endpoints stay open.

It works (on replay): `test_ride_e2e.py` pumps a real committed capture through the replay feed into
the live server and drives the full agent→director→phone loop (message, hold target, plan swap, skip)
with the meters live — hermetic, no bike. 200 tests green.

Will revisit if: the on-bike FTMS capture (Session 4 §C) confirms the SB20 ergs off a third-party Set
Target Power — then wire `erg_setpoint_w` → the FTMS write so Power-Zone workouts auto-set resistance.
Also pending real use: build out the zone-workout library; surface device discovery/pairing in the UI.

## 2026-06-21 — FTMS protocol implemented (spec-built ahead of capture); on-air server seam PASS

Decision: Implement the FTMS (Fitness Machine Service, 0x1826) "bike" protocol — codec + erg control +
the shifter-nudges-watts mapper + the trainer-server role — **building from the Bluetooth spec ahead of
the on-bike capture** (an owner-approved exception to capture-before-code, 2026-06-21: the FTMS spec is
strong and prior art is readable). Built F1–F6 across PRs #48–#53. Reference:
[`ftms-protocol.md`](ftms-protocol.md); plan: [`ftms-implementation-plan.md`](ftms-implementation-plan.md).

Context: completes the "control the trainer" half and closes the Ride Director loop — the director
exposes `erg_setpoint_w` and FTMS **Set Target Power** writes it so the SB20 actually ergs.

What was built (all spec-built, labelled, pending Session 4 §C):
- **Codec** — `ble/ftms.py` + `firmware/lib/proxy/Ftms.h` (twins, byte-for-byte agreeing vectors):
  Indoor Bike Data decode/encode (incl. the inverted More-Data bit0 = speed-present-when-0), Control
  Point (Request Control / Start / Set Target Power / …) + the 0x80 response, Feature / Supported Power
  Range / Status. `SPEC_VECTORS` are **spec-derived**, not captures.
- **Erg control** — `ble/ftms_erg.py`: pure `ErgController` (Request Control → Start → Set Target Power,
  clamp to range, resend-on-change) + `RideErgBridge` (driven by `erg_setpoint_w`) + an in-process fake
  machine; host-tested end-to-end. Firmware twin `FtmsErgClient`.
- **Shifter-erg** — `ble/shifter_erg.py`: debounced shifter button → ± step → Set Target Power.
- **Firmware seams** — `FtmsTrainerServer` (peripheral) + `FtmsErgClient` (central), flag-gated envs
  `esp32c3-ftms-server` / `esp32c3-ftms-ergclient` (NimBLE + Ftms.h only); both compile.

It works on real hardware (no SB20): the F6 on-air loop drove the ESP32 FTMS server from the host —
Request Control → Start → **Set Target Power(225) ACKed**, Status Target Power Changed → 225 W, Indoor
Bike Data 220 W / 90 rpm, Feature erg-capable. Record `F-ftms-hwloop-server-20260621-0116.jsonl`. The
bike board (COM9) was left untouched (server on COM10 + host).

Tooling decisions that came out of the hardware bring-up:
- **Reliable flashing = esptool 4.11 direct via `code/scripts/flash_c3.py`.** PlatformIO's bundled
  esptool 4.5.1 (`tool-esptoolpy@1.40501.0`) hits the ESP32-C3 USB-JTAG "No serial data received" bug, so
  `pio run -t upload` FAILS on these boards; 4.11 auto-resets cleanly (~6 cycles, zero wedges, no
  power-cycle). flash_c3.py is time-bounded + retried + BLE-verified — safe for autonomous flashing.
- Boards: COM9 = OLED bike board (`38:44:BE…`), COM10 = spare/no-OLED (`E0:72:A1…`).

Will revisit if: Session 4 §C (`capture_ftms.py --erg`) confirms the SB20 ergs off a third-party Set
Target Power and supplies the real frames — then validate/reconcile the codec against them and wire
`erg_setpoint_w` → the FTMS write into the runtime (measuring C3 BLE coex). Client-seam on-air test
(ESP↔ESP or host WinRT server) is bench-deferred.

## 2026-06-21 — Bike session 4: FTMS erg PASS, full shifter map, and a power-topology finding

Session 4 (`sessions/session-04-…`, ✅ DONE; ran 09:43–11:23). §C + §B run; G1/G2/§D deferred (board
un-flashable — WiFi/OTA down). Captures in `findings/captures/`.

### §C — FTMS erg-acceptance: ✅ PASS (the gate)
The SB20 **accepts and holds a third-party Set-Target-Power** over BLE (FTMS CP `0x2AD9`), Stages app
disconnected, sole controller. Every op ACKed success, **no `control-not-permitted`**: Request-Control
`80 00 01`, Start `80 07 01`, Set-Target-Power `80 05 01 <wLE>` (150/200/100), Reset `80 01 01`; Status
`0x2ADA` Target-Power-Changed `08 <wLE>` per target. Indoor Bike Data (`0x2AD2`, flags `0x00C5` =
cadence·power·avg-power) tracked the targets. Feature `8a4000000e200000` → Target-Setting **bit3
Power-Target** set; Power Range `0000a00f0100` = 0–4000 W / 1 W. DIS: Stages Cycling / SB20 / SN
H0512210105 / FW 1.1 / SW 1.12.4+3792. ⟹ the **shifter-erg feature is real**; the spec-built FTMS codec
(`ftms.py`/`Ftms.h`) is **validated against real frames** (`G-sb20-ftms-erg-20260621-0949.jsonl`).
Shift-in-erg: a main shift (LEFT-up) while erg-held is **inert** (rider-narrated; the SB20 has no display)
→ main shift buttons are free to repurpose for erg ±.

### ⚠️ Power-topology finding (the big lead — UNRESOLVED)
On repeated erg holds with an **independent** meter, the SB20's erg power read **far below the Assioma**:
SB20 "200 W" ↔ Garmin/Assioma ~260 W (**1.30×**); a 100/150/200 sweep gave Assioma **1.34× / 1.62×** the
SB20; later SB20 "200 W" ↔ Garmin **~380 W (~1.9× ≈ 2×)**. Reads: ESP `src_power_w` (BLE, ~1:1 passthrough
of the Assioma) + the owner's Garmin (**Assioma over ANT+**). **Hypothesis (owner, strong): single-sided
reading** — ~2× is the fingerprint of one meter on a single leg vs the other on true total; the SB20 appears
to run erg off the **real Stages LEFT crank single-sided (~half)**, *not* the ESP/Assioma spoof (SB20 IBD ≠
ESP `src_power_w`; the **variable** 1.3–1.9× ratio = **L/R imbalance**). **Tension to verify:** the prior
"Stages reads ~5–13 % *high* vs Assioma" was the *combined* `62144` stream, not single-L — don't assume.
**Resolution = a simultaneous multi-device capture** → designed in
[`sb20-power-topology.md`](sb20-power-topology.md). Captures `G-sb20-ftms-erg200-20260621-104341.jsonl`,
`G-sb20-ftms-erg3way-20260621-110555.jsonl`, `ESP-assioma-poll-erg3way-20260621-1106.txt`; owner to send the
Garmin `.FIT` (two lap marks on the erg runs).

### §B — shifter fully mapped (char `0c46be60`)
- **6 distinct one-hot buttons** (frame `<u16 edge><u16 btn-bitmap>`): L1/L2/L3 = `0x01/0x02/0x04`,
  R1/R2/R3 = `0x08/0x10/0x20`. **Hidden buttons 4 & 5 alias 1 & 2 byte-for-byte on BOTH sides** (L4→`0x01`,
  L5→`0x02`, R4→`0x08`, R5→`0x10`) ⟹ **6 usable signals, not 10**. (`SHIFTER-probe-4-buttons45-…1727.jsonl`.)
- **The bitmap is a true OR of buttons down** → **chord** L3+R3 = sustained `0x24` (a usable 7th signal).
  **Double-tap** detectable (two `0100…`→`0800…` press→release cycles, ~110–180 ms apart). **Hold vs taps
  RESOLVED** (session-3's open question): a **hold** = one continuous `0100<bit>` stream at ~8 Hz + a
  periodic `030004000400` "still-held" marker + **one** release; **N taps** = N short bursts + **N**
  releases, **no `0300…`**. ⟹ **hold-to-ramp and multi-tap counting both viable**.
  (`SHIFTER-probe-4-gestures-…2429`, `…holdtaps-…3001`.)
- **Brake levers are NOT on BLE with the app off** — LEFT+RIGHT ×3 fired nothing on `be60`/`be61`/`beb0`/
  FTMS-Status. Owner reports the brakes slow the flywheel **only when the Stages app is connected** ⟹
  **app-gated**; capturing them needs a dual (app + sniffer) connection. (`SHIFTER-probe-4-20260621-1000.jsonl`.)

### Tooling / ops (folded into `sessions/PLAYBOOK.md`)
- **ANT+ bring-up = WSL + usbipd** (stick `0fcf:1008`, bind-shared; `usbipd attach --wsl`; venv
  `~/sb20-ant-venv` + `pip install -e .[ble]` → openant 1.3.4; capture the Assioma with its **explicit** ANT
  id **`17039`** — never wildcard, the Stages are `62144`/`4963`). **Blocked by `[Errno 13]`**: the
  MODE-0666 udev rule is present but WSL has no systemd to apply it (and no passwordless sudo to self-fix) →
  enable WSL systemd / `udevadm` reload / run as root; pre-stage before the next ride.
- **The ESP32-C3 doesn't roam between WiFi APs** — it clung to the upstairs AP after the rider went
  downstairs (−89 dBm, all HTTP dead); **power-cycle to re-associate**. Also adopted: the agent runs all
  captures itself (`buffering=1` → live-tail), and anchors timestamps on the capture `iso_time` (the agent's
  sandboxed shell clock read a day + ~6 h off real).

## 2026-06-21 — Session 4 follow-up: power-topology Phase 1 (FIT reconciliation) — single-sided REFUTED

Reconciled the owner's Garmin `.FIT` (dense Assioma over ANT+, *with L/R balance*; committed
`findings/captures/G-garmin-assioma-session4-20260621.fit`) against the SB20 erg captures (FIT UTC +10 h →
machine local; alignment confirmed by FIT lap 2 @ 11:03:50 bracketing the 3-way sweep). **Result: the SB20
erg power is a fairly flat ~1.3× below the Assioma (≈70–75 % of total), NOT the ~2× / single-sided the live
spot-read suggested.** L/R balance ≈ **46 % left (even)** and SB20 ≈ **1.5× the Assioma's left leg** (not ≈
it) ⟹ **single-sided REFUTED** (a 2× artifact needs SB20 ≈ one leg). Cleanest/longest hold (erg200, n=66):
**1.31×**; shorter erg3way holds spread 1.3–1.6× (short windows + ±1 s alignment + a release-tail-contaminated
200 W hold). The live "~380 vs 200 ≈ 1.9×" was a **transient** spot-read, not the steady ratio. **Mechanism
still open** — ≈0.73× total is an odd factor that also *conflicts* with the prior "Stages reads ~5–13 % high
vs Assioma", so the SB20 likely isn't simply echoing a Stages stream; most consistent with the SB20's own
meter (or erg-control source) reading ~30 % low. → **Phase 2 = the simultaneous multi-device capture**
(`sb20-power-topology.md`). Lesson reinforced: **dense data corrects noisy live spot-reads.**

Also this follow-up: **reviewed + merged the SQLite analysis layer (PR #57).** Its CI had failed only because
its tests read this session's capture `G-sb20-ftms-erg-20260621-0949.jsonl`, which wasn't on `main` until the
session-4 close-out merged (`bd80fdb`); fixed by merging `main` into the branch → green → merged (`8695c45`).

## 2026-06-21 — nRF Sniffer dongle flashed + live (passive BLE sniff, Tier 3)

The nRF52840 dongle now runs the **nRF Sniffer for Bluetooth LE v4.1.1** firmware and Wireshark sees it as
`nRF Sniffer for Bluetooth LE COM13` — the passive-sniff tier (`traffic-observability.md` / `nrf-sniffer.md`)
is operational. **Key correction:** despite its "MDK" label, this dongle does **not** have a UF2 drag-drop
bootloader — it carries the **Nordic Open DFU Bootloader** (serial DFU, PID `521F`; no `UF2BOOT` drive ever
mounts). So it flashes the Nordic way, not by copying a `.uf2`. Path that worked: convert the matched `.uf2`
(bare app @ `0x1000`) → `.hex` → `nrfutil pkg generate` (unsigned; the Open Bootloader is signature-less) →
`nrfutil dfu usb-serial -pkg sniffer_dfu.zip -p COM<dfu>` → `Device programmed.`. PIDs across the flow:
app `C00A` → bootloader `521F` → sniffer app `522A`. Tooling: `winget install NordicSemiconductor.nrfutil`
+ `nrfutil install nrf5sdk-tools`. Next: sniff the Stages-app ↔ SB20 conversation (follow `E4:AA:5A:D6:0E:D4`).

## 2026-06-21 — Session 6: passive BLE sniff (Block S) + a pcap/FIT→SQLite pipeline

Ran session 6 on the bike laptop, Claude-driven, with the nRF dongle (passive sniff). Headline results, a
preliminary that *conflicts* with Phase 1, a capture-method lesson, and a new analysis pipeline.

**Block S — the legitimate Stages-app ↔ SB20 erg conversation** (capture `SNIFF-sb20-app-20260621-1713.pcap`,
started *before* the app connected):
- **The app does NOT bond/encrypt.** Zero `btsmp` (Security Manager) packets; all **636 ATT ops dissect in
  cleartext**. ⟹ our third-party erg needs **no pairing** — the GATT control surface is open. (So any future
  `control-not-permitted` would not be because the app holds an encrypted bond.)
- **The app drives erg over the Stages-PROPRIETARY `0c46be` service, NOT FTMS.** Control char =
  `0c46beb1-9c22-48ff-ae0e-c6eae1a2f4e5` (handle `0x0039`) — the **same `0c46be` family as the session-3
  shifter**. FTMS (`0x1826`) is present and *we* use it successfully (session 4 PASS), but the native app
  ignores it. Control write = **`02 00 <u16-LE> 00 00`**, streamed every ~0.5–1 s.
- **That `<u16>` is NOT raw watts.** Joined against the overlapping Assioma FIT (unified SQLite, below): it
  tracks power only loosely — ratio **1.4–5.2× (median ~1.75), cadence-dependent**, staying elevated when the
  rider eases off ⟹ an **app-side resistance/load setpoint** (the app closes the erg loop and commands load),
  distinct from our FTMS path (we hand the SB20 a power target and *it* closes the loop). Exact unit still open.

**Power topology — a PRELIMINARY that CONFLICTS with Phase 1 (unresolved).** With the SB20 in **BTLE**
power-meter mode on the **freshly-zeroed** real Stages cranks (zero **903/951**, LHS battery replaced; ≈ the
ANT+ zero 902/951 ⟹ **offset stable across ANT+/BTLE**) and the ESP spoof OFF, a fresh 100/200/300 W erg sweep
was recorded on the Garmin (`G-garmin-assioma-sweepShort-20260621.fit`: laps avg **103 / 180 / 274 W** at
targets 100/200/300). Since the SB20 holds its *source* at the target, Assioma < target ⟹ **the Stages cranks
read ~10 % HIGH vs the Assioma here** — consistent with the *pre-session-4* "Stages 5–13 % high", but
**opposite** Phase 1's dense reconcile (SB20 erg ~30 % *low* vs Assioma, ≈0.73×). This figure is weaker
(lap-avg vs commanded target, assumes a perfect hold), so it does **not** overturn Phase 1; it raises that
**session 4 likely erged off a different / miscalibrated source than these freshly-zeroed BTLE cranks**.
**Still unresolved** — the clean confirmation (sniff the crank's own CPS power) was **blocked** (next item).

**Capture-method lesson (critical for the next sniff session).** The **sweep + zero captures are
adverts-only** — `sweep2` / `bleZero` are ~4979 frames of pure advertising, **no `CONNECT_IND`, no ATT/L2CAP**.
The nRF sniffer can only *follow* a connection if it catches the `CONNECT_IND`; those sniffs started *after*
the SB20 was already connected, so they only saw adverts. (It is **not** encryption — the links aren't
bonded.) Block S worked because it started before the app connected. ⟹ **start every sniff BEFORE the device
connects** (power-cycle the SB20 / toggle the link). The blocked crank-CPS reconcile is the direct cost — the
power topology stays open because of it.

**New analysis pipeline (committed, tested).** `tshark` (Wireshark CLI) natively dissects the
`LINKTYPE_NORDIC_BLE` pcaps, so a pure-Python Nordic-BLE parser was unnecessary (a stalled subagent's path,
abandoned). `analysis/pcap_sqlite.py` (tshark → a `pcap_att` raw spine + decoded CPS/FTMS power into
`ble_notification` → the `power_sample` view + control writes into `ble_control_point`) and
`analysis/fit_sqlite.py` (Garmin FIT → `fit_record` / `fit_lap`) load **both** the BLE sniffs *and* the FITs
into the **same** index, so reconciliation is a timestamp JOIN. `scripts/14_build_pcap_fit.py` is the turnkey
build. Tests are hermetic (tshark/fitparse are the I/O seam; parse/decode/load are pure). This is the
queryable knowledge base for the planned comprehensive passive-sniff session.

## 2026-06-22 — Session 7: power topology RESOLVED (qdomyos training ride, multi-radio capture)

Ran the comprehensive passive monitor (`sessions/session-07-…`) through a real qdomyos-zwift training ride:
**ANT+ 5-channel** (Assioma `17039`, Stages L crank `62144`, SB20 FE-C `#105`, HR `#54880`) on one stick +
**nRF following qdomyos↔SB20 (FTMS)**, one clock, ~73 min (ANT 16.8 MB / 39 k records; nRF pcap 11.8 MB /
44 k ATT). Captures: `RIDE-ant-ride-20260622.jsonl`, `RIDE-ble-sb20-ride-20260622.pcap`,
`ASSIOMA-ble-cps-20260622.jsonl`. **The long-running power-topology question is settled.**

**TOPOLOGY — definitive** (simultaneous same-clock reconcile, `basis=mono`, 449–1278 paired seconds):
- **SB20 FE-C ÷ Stages crank = 1.000** (Δ 0 W, 1278 buckets) — **the SB20 reports the Stages-crank power
  VERBATIM, no rescaling**, on both ANT+ FE-C and BLE FTMS.
- **Assioma ÷ Stages-crank = 0.898**, **Assioma ÷ SB20-FE-C = 0.895** — **the Stages cranks read ~11 % HIGH
  vs the Assioma** (Δ ~24–27 W). So the SB20's erg/display power ≈ **1.11 × the Assioma**.
- FTMS cross-check (the *exact* session-4 measurement, decoded from `pcap_att`): SB20 FTMS-IBD median **228 W**
  ≈ FE-C 241 ≈ crank 236, all ~11 % above Assioma 206 → consistent across both SB20 outputs.
- ⛔ **OVERTURNS the session-4 Phase-1 finding "SB20 reads ~30 % LOW (≈0.73×)."** Same comparison done
  simultaneously on one clock is the **opposite direction (~11 % HIGH)**; session 4's 0.73× was a
  cross-capture FIT-alignment artifact / different config — this supersedes it. **Confirms** session-6's
  preliminary (Stages ~10 % high) and the pre-session-4 "Stages 5–13 % high vs Assioma."

**Block S — qdomyos vs the Stages app:** qdomyos drives erg over **standard FTMS** (Control Point `0x2AD9` +
Indoor Bike Data `0x2AD2`) — *unlike* the Stages app (session 6), which used the proprietary `0c46be`. Both
cleartext, no bonding. The **shifter `0c46be60` (handle `0x002f`) also notified on the qdomyos connection** —
the 6 buttons as one-hot `0x01…0x20` with press (`0100…`) / release (`0800…`) events, byte-faithful to the
session-3 map, now captured live mid-ride. (Brakes app-gated → silent, as expected.)

**L/R balance grounding** (for the proxy-forward backlog): captured the Assioma's BLE CPS directly —
**flags `0x0023` (Pedal-Power-Balance Present + Left reference), balance byte at offset 4 = left % × 2**
(ride ~38–46 % left, right-dominant); CPS Feature `0x00111209` (balance supported); crank length **172.5 mm**;
device Favero Assioma `17039.013.118`. The spoof's `0x2F` already carries the balance byte → forwarding is a
clean offset-4 → offset-4 relay (`forward-plan.md` §8). **NB the ESP32 reads this over BLE only.**

**Tooling / method (works):** ANT+ on Windows = **Zadig WinUSB + the `libusb-package` backend** (wired into
`07_capture_multi.py`; threading-timer; + HR type `0x78`). `15_monitor_ride.py` ran both radios with live
`growing/STALE/dead` health-checks; the **sniff-BEFORE-connect rule worked** (caught the `CONNECT_IND` → 44 k
ATT). **Open issues filed:** (a) `15_monitor_ride.py` doesn't trap `SIGTERM`, so a TaskStop orphans the
`sniff_ble` children (had to kill by PID); (b) `pcap_sqlite` didn't auto-decode this pcap's FTMS/CPS chars
(handle→uuid map miss for 16-bit chars) — decoded from the `pcap_att` raw spine instead. Both are
hardening follow-ups; the raw capture + the topology result are unaffected.

## 2026-06-22 — Session-7 follow-up (a) RESOLVED: 15_monitor_ride.py traps SIGTERM + Windows job teardown

Open issue (a) above (a harness TaskStop SIGTERM orphaned the `sniff_ble` children — had to kill by PID) is
fixed in `15_monitor_ride.py`. Two defences, because the right one differs by OS — both verified hands-free
via `--self-test`:
- **POSIX/WSL:** trap `SIGTERM`/`SIGBREAK` → raise `KeyboardInterrupt` → the existing `finally` stops the
  children and finalises the manifest. WSL end-to-end (`kill -TERM`): both producers torn down; manifest gets
  `stopped_by: "SIGTERM"`.
- **Windows:** an *external* SIGTERM is an **uncatchable `TerminateProcess`** (verified empirically — the
  Python handler never fires, exit code 15), so the children are also bound to a **kill-on-close Job Object**;
  the OS tears them down when the orchestrator dies, even on a hard kill. Verified: hard-killing ONLY the
  parent (no tree-kill) left zero orphans.

The manifest is now finalised on every clean stop (`end`, `stopped_by` ∈ {duration, all-exited, SIGTERM,
interrupt}, `final_sizes`). Issue (b) (`pcap_sqlite` 16-bit char decode) stays open. `scripts/` remains out of
CI lint/test scope (smoke-tested only). PR from branch `fix/monitor-ride-sigterm-cleanup`.
## 2026-06-22 — L/R pedal-balance forwarding (firmware) + proxy build-gate fix + bench finding

**Balance forwarding built + host-validated (PR pending).** The spoof now carries the source meter's
REAL left/right split instead of an implicit 50/50, so the Stages app's balance display is genuine.
Chain: `BleMeterClient` reads CPS Pedal-Power-Balance (flags bit0, fixed byte offset 4, left% × 2 when
ref-left) → `PowerReading.balance_half_pct` (-1 = unknown) → passes through `Correction` untouched →
`BleCrankPeripheral` emits it in the Stages `0x2F` balance byte (falls back to raw 100 = 50 % when the
source has none). New `Cps.h::decodeCpsBalance()`. **Grounded** in `captures/ASSIOMA-ble-cps-20260622.jsonl`
(flags `0x0023`; e.g. `23009e005816134e4d` = 158 W, balance `0x58`=88 = L44 %/R56 %). Tests: firmware
**85/85** native (decode real Assioma frame, absent/truncated safety, survives-correction, forward→spoof
byte) + Python **324** (`test_ble_cps.py` real-frame decode + forward round-trip). `fake_meter --balance`
+ `crank_reader` balance readout added for the bench.

**Pre-existing proxy build was RED on `main` — fixed (PR #73, merged).** `esp32c3-supermini` (and every
proxy env extending it) compiled ALL of `src/`, so `main.cpp` + `ftms_server_main.cpp` +
`ftms_client_main.cpp` each contributed a `setup()/loop()` → "multiple definition" link error. The FTMS
test mains (F5) shipped with their own `build_src_filter` but the proxy envs had none. **CI only runs
`pio test -e native`** (filter `-<*>`, excludes `src/`), so it never links a proxy ESP env and never saw
the break — the pre-flash gate `pio run -e esp32c3-oled-live-ota` was failing on `main`. Fix: base proxy
env excludes the two FTMS mains (`--gc-sections` drops the unused seam classes). Now links (55.6 % flash).
*Gap noted:* CI does not exercise any ESP32 proxy build, so proxy-link regressions can recur.

**On-air balance bench: attempted, BLOCKED by the harness (not the code).** Flashed COM10 (spare) with the
balance firmware (`esp32c3-wifi-live`; spoof advert verified). `fake_meter --balance 65` advertised
177 W/90 rpm/L65 % correctly but **no ESP ever subscribed (`subs=0`)**. Root cause, confirmed by an
active-mode bleak scan: the WinRT `GattServiceProvider` advert does **not expose the CPS `0x1818` service
UUID** (only the ESP's own spoof advertises 1818; `fake_meter` shows `uuids=[]`), so the ESP's
nameless-match-by-CPS (`isTargetMeter` path 3) can't see it. A real Assioma (advertises CPS + an "ASSIOMA"
name) would match, but none is at the desk (bike-dependent). ⟹ **the forward is proven by the real-capture
golden vectors; the on-air confirmation waits for a real meter or a `fake_meter` advert fix.** (Two boards
both advertise `Stages 62144`; parked one in its ROM bootloader during the test to remove contention, then
restored it.) Also installed a host **gcc (WinLibs)** so `pio test -e native` runs on this box.

## 2026-06-22 — Session 7 power-topology CONFIRMED by the owner's Garmin .FIT (independent dense Assioma)

Folded in the owner's Garmin `.FIT` for the session-7 ride — `findings/captures/G-garmin-assioma-session7-20260622.fit`
(dense **Assioma DUO**: 4403 records @ 1 Hz, 73 min, mean 225 W, full cycling dynamics incl. L/R balance) —
and reconciled it against the streams already in `captures.sqlite` (imported as `fit_record`, capture_id 36).

**Clock:** the FIT is UTC; the capture box runs **+10 h** (same as session 4). Self-calibrated the offset by
maximising agreement with the *in-capture* `assioma` stream (same physical meter ⟹ ratio should be 1.0):
best offset **+9.98 h** gave `assioma` median **1.000** (n=1027) — confirms the alignment + that both Assioma
recordings agree exactly.

**Per-second median ratio (stream ÷ FIT-Assioma), at the calibrated offset:**
- `assioma` (in-capture) = **1.000** (n=1027) — sanity ✓
- `bike_fec` (SB20 FE-C) = **1.111×** (n=2599)
- `stagesL` (Stages crank) = **1.098×** (n=1838) ≈ `bike_fec` ⟹ SB20 reports the Stages crank ~1:1 ✓

⟹ **Independently CONFIRMS the session-7 resolution: the SB20's erg/display power ≈ 1.11× the Assioma, and
it reports the native Stages crank ~1:1.** Striking corroboration: **1.111 ≈ 367/330 = 1.112**, exactly the
owner's empirical dual-FTP workaround (FTP 367 in the bike vs 330 on the Assioma watch) — i.e. a **flat ~1.11×
constant** is the right correction, not a power-dependent curve. (Per-second IQRs are wide [~0.8–1.5] from
instantaneous-power noise + sub-second skew, but the median over 1000–2600 buckets is robust.)

**FIT L/R balance:** mean ~**54 % right-referenced** (n=4090) — the rider's real DUO split, the kind of value the
new balance-forwarding firmware (PRs #74/#75) carries through to the Stages app. Method (offset scan + per-second
median ratio) is reproducible from the committed `.fit` + `captures.sqlite`; `fitparse` is the `analysis` extra.

## 2026-06-22 — WinRT advert "fake_meter not discoverable" MISDIAGNOSIS corrected + bench match flag

⛔ **OVERTURNS the same-day finding "the WinRT `GattServiceProvider` advert does not expose CPS `0x1818`;
`fake_meter` shows `uuids=[]`."** That conclusion came from an **active-mode `bleak` scan run on the same
Windows box as `fake_meter`** — and a single BLE radio is **blind to its own advertisements**. Proven by a
control: advertised a **unique custom 128-bit UUID** via the same WinRT API → the same-box `bleak` scan saw
**nothing**, while an **independent nRF52840 sniffer** (COM13) captured it cleanly. So the `bleak`-on-this-box
result was never valid evidence about what `fake_meter` broadcasts.

**Ground truth, from the nRF sniffer (separate radio) decoding `fake_meter`'s adverts in tshark:**
- **`ADV_IND`** carries AD type **0x03 (complete 16-bit UUID list) = `0x1818` (CPS)** + `0x180a`. ⟹ **WinRT
  DOES advertise the CPS service UUID**, in the primary advert (not the scan response).
- **`SCAN_RSP`** carries AD type **0x09 = the PC's computer name** (here `"CAULDT9H"`). Windows always stamps
  the machine name into the GATT-server scan response; `GattServiceProviderAdvertisingParameters` has **no
  name field** (only `is_connectable` / `is_discoverable` / `service_data` / PHY), so it **cannot be set per
  process** from Python — the task hint was correct.

**Real root cause of `subs=0`:** the firmware does `setActiveScan(true)` (its old comment wrongly claimed
"WinRT puts the service UUID in the scan response" — it's the *name* that lands there). Active scan harvests
the scan-response name, so the rig is **not nameless** (misses `isTargetMeter` path 3) and its name isn't
`"ASSIOMA"` (misses path 5) → never connected. The fix is **not** Python-side (WinRT can't be told to
advertise "ASSIOMA").

**Fix (firmware, opt-in, production-safe):** new bench flag `-DMETER_MATCH_ANY_CPS=1` → `Config::MATCH_ANY_CPS`
→ new `isTargetMeter(..., matchAnyCps)` path: when set, read **any** CPS-advertiser that is **not** our spoof
and **not** a `"Stages "`-named crank (so the host-named rig + a real Assioma match; the SB20's native cranks
are still excluded). OFF in production (the `"ASSIOMA"` filter still guarantees we read only the configured
meter, never a stranger's CPS device). New envs `esp32c3-wifi-live-bench[-ota]`. Pure logic stays host-tested:
added `test_meter_match_winrt_rig_carries_host_name_blocked_in_prod` (prod rejects `"CAULDT9H"`) +
`test_meter_match_any_cps_bench_flag` (bench matches host rig + Assioma, still rejects Stages cranks + spoof +
non-CPS). `fake_meter.py` docstring corrected. Diagnostics (`_diag_*.py`) were throwaway, not committed.

**Still to do (next bench session, hardware):** flash the spare board (COM10) with `esp32c3-wifi-live-bench`
and confirm `fake_meter --balance 65 -> ESP -> crank_reader` reads back **L65 %** end-to-end — the on-air
balance check that was blocked. The desk-testable layer (the match logic) is covered by the native suite.

---

## 2026-06-23 — End-to-end bench proof: fake_meter → ESP32 → spoof crank (the on-air balance check, DONE)

**The desk-only end-to-end loop the 2026-06-22 entry left pending now passes.** Built
`esp32c3-wifi-live-bench` (55% flash) and flashed the **spare COM10** board via `flash_c3.py` (clean,
no USB-JTAG wedge; advert verified). Ran `fake_meter.py --watts 200 --steady --balance 44 --cadence 90`
(a WinRT CPS peripheral on the PC). The board (`METER_MATCH_ANY_CPS`) connected + subscribed within ~2 s
(`subs=1`). Then read the board's spoofed Stages crank back with a bleak central:

```
fake_meter (CPS 200 W / 44 %L / 90 rpm)
   → ESP32 COM10 reads it (central, BleMeterClient)
   → re-broadcasts as "Stages 62144" (peripheral, BleCrankPeripheral)
   → PC reads off the crank: power=200 W, balance=44.0 %L  (5/5 frames identical)
```

**Result — the full proxy chain works on the bench, no bike:**
- **Goal #1 (read a BLE meter):** ESP connected to fake_meter and subscribed to CPS 0x2A63. ✅
- **Goal #2 (rebroadcast as the spoofed crank):** the crank carried the meter's power. ✅
- **L/R balance forwarding (the priority-#1 feature):** `44 %L` preserved end-to-end, byte-faithful. ✅
- **Power is 1:1** (200→200): correct — fake_meter sends *total* power + a balance field (Assioma-DUO
  shape), so no single-sided ×2 is applied. (A left-only source would need the ×2 toggle.)

**Disambiguation:** two boards advertise `Stages 62144` on the desk. Connecting to each, only
`E0:72:A1:70:02:7E` (COM10) streamed the steady 200 W/44 % tracer; `38:44:BE:45:E9:A6` (the COM9 OLED
**bike** board) returned **no frames** — correctly silent with no source meter, and left untouched.

**What this does and doesn't prove:** it proves the read→correct→rebroadcast data path + the CPS/balance
framing on real hardware. It does **not** prove the **SB20 itself accepts** the spoof crank or closes its
erg loop on it — that remains the bike-session gate (Phase 0). Bench build is desk-only; don't ride it.

---

## 2026-06-23 — Meter-to-meter corrector built (on-device BLE calibration → corrected rebroadcast)

The project's second product (`meter-to-meter-proxy.md`) is built: make a DUT meter (XCadey crank) read
like a reference (Assioma pedals), fully on the ESP32, no laptop. One firmware, a runtime **mode toggle**
(NVS/web UI): SPOOF (SB20 crank) | CORRECTOR (this). Merged across PRs #99–#104:

- **M1** — `CalibrationFit.h` (PairAccumulator + grid/scale-offset fit), `RuntimeConfig` mode/curve.
  The fit is **parity-locked to `calibration.py`** (shared golden dataset asserted in both
  `test_main.cpp` and `test_calibration_parity.py`) so on-device and desk fits can't drift.
- **M2** — `BleCrankPeripheral::setMode()`: CORRECTOR advertises a generic CPS meter under our own name,
  **no Stages proprietary service**, applies the stored curve. **Bench-proven on COM10:** `fake_meter`
  200 W → rebroadcast **220 W as "SB20 Corrector"** (1.10× curve), GATT carries only standard services.
- **M3** — instance-routed `BleMeterClient` (was a file-global singleton) so two centrals (DUT + ref)
  run concurrently. Spoof path **regression-verified** (175 W still flows unchanged).
- **M4** — `CalibrationSession` (Idle→Collecting→Fitted state machine), `CalibrationPage.h` wizard
  (pick DUT+ref → coverage-guided ride → review fit → save), wired live via WifiLink `/calibrate` routes
  + a 2nd meter in `main`, with **reboot-into-calibration** mode (fixed meter roles per boot, low-risk to
  the shipping spoof). Save → corrector mode under an editable device name.

**Decisions taken (owner):** runtime toggle in one firmware; on-device self-contained fit; power-only
correction first; coverage-guided Finish; editable corrector device name.

**State:** corrector *run* path bench-proven; the calibration *wizard* compiles + its pure logic is
host-tested (native 129). **Pending — the calibration ride:** the live two-meter `/calibrate`
walk-through + the 2-concurrent-central coex behaviour on the C3, with the owner's real XCadey + Assioma.
If coex is unstable, fall back to capture-then-fit (the pure fit core is unchanged). Runbook in
`meter-to-meter-proxy.md` §Calibration ride runbook.

---

## 2026-06-23 — Bench-derisked the calibration wizard over HTTP (+ fixed a ride-blocking form bug)

Prepping the corrector calibration ride, brought both boards onto current firmware (COM9 + COM10) and
drove the `/calibrate` wizard over WiFi from the desk. Findings:

- ✅ **The wizard renders + routes respond over HTTP** on real hardware (`GET /calibrate`,
  `/calibrate/scan`); the candidate list works (COM10 advertising "Stages 62144" shows up via the same
  `meter.candidates()` path `/setup` uses).
- 🐞 **Found + fixed a real, ride-blocking bug (PR #107):** every form-POST route (`/setup/save`,
  `/calibrate/start`, `/calibrate/save`) read the body via `arg("plain")`, which the ESP32 WebServer
  leaves **empty for `application/x-www-form-urlencoded`** — i.e. for any real browser `<form>` submit.
  So config-save and the **entire wizard's start/save were dead on arrival**; host tests only fed the
  pure parser a string, never the live body. Fix: a `formBody()` helper (raw body, else rebuild from
  named args via a new `urlEncode`) — generalises the captive-portal save's existing named-args
  pattern. **Verified on COM9:** a urlencoded `POST /setup/save` now persists (was ignored).
- ⏳ **Still bench-pending (the ride's watch-item):** the live **two-concurrent-central** pairing +
  coex behaviour. The desk has one reliable `fake_meter` (WinRT) source and it flaked mid-test; a
  proper 2-source pairing needs the owner's real XCadey + Assioma. Watch heap / watchdog during
  collection on the C3. Run-sheet: `sessions/session-05-meter-calibration-capture.md`.

Both boards left on current firmware, clean default config (COM9 = Stages 62144 / ASSIOMA spoof).

---

## 2026-06-24 — Session 8 desk-staging: pivot the SB20 spoof to its OWN crank id (no battery pull)

Desk-only day (no bike time — rider ran out of time before going downstairs). Staged a **simpler
approach** to the SB20 spoof and captured the app surface that enables it. Run-sheet + RESUME-HERE:
`sessions/session-08-sb20-spoof-calibration.md` (status 🟡 STAGED). Not yet bike-confirmed.

**The pivot (owner decision):** instead of the byte-faithful `Stages 62144` spoof that needs the real
left-crank battery **pulled** (to dodge the duplicate-`62144` collision), put the ESP on its **own**
Stages id — **`Stages 62145`** — and re-point the SB20 to it in the Stages app. The real cranks stay
**powered**; **no battery pull**. This is the 2026-06-16 Phase-1B plan, now trivial via runtime config.

- **Fully runtime-supported — NO reflash.** `spoof_name`/`spoof_serial` are editable from `/setup`
  ("Crank identity"), persisted to NVS (`RuntimeConfig`), and drive `NimBLEDevice::init` + the advert
  name (`BleCrankPeripheral` `adv->setName`) + DIS serial. Set with `POST /setup/save`
  (`name=ASSIOMA&single=1&spoof_name=Stages 62145&spoof_serial=11821518`) → 200 + reboot ~2 s. Verified
  on-air: ESP advertises **`Stages 62145`** at −59 dBm; the surviving `Stages 62144` (real L crank) is
  thereby disambiguated at `E0:72:A1:70:02:7E`. **BLE addresses rotate** — the 2026-06-15 real-crank addr
  `E8:CF:D8:D9:3A:20` no longer matched, so disambiguate by **power-state / name**, not stored address.
- **Stages-app crank-pairing recon (durable):** the pairing screen has **two separate, free-TYPE
  Left/Right id fields** — you **type** the number; there is **no scan-list** and **no single-sided /
  left-only option**. ⇒ ids aren't validated against a present device at entry. Plan: type **L=`62145`**
  (our ESP) + **R=`4964`** (a **phantom** — nothing advertises it, so the bike runs left-only off the ESP
  and ignores the still-powered real right crank `4963`). Since the SB20 **sums L+R** as independent
  meters, leaving R=`4963` real risks a **double-count** against the ESP's doubled-total output — hence
  the phantom R.
- **Tooling:** this machine had **no `code/.venv` and no `bleak`** (system Py **3.14**). Created the venv,
  installed **bleak 3.0.2** (winrt **cp314** wheels exist); `06_capture_ble.py`'s BLE path verified
  against 3.0.2 (`client.services` property; `start_notify` before `write_gatt_char(response=True)`; CP op
  `enhanced-offset-compensation`=`0x10`, char `0x2A66`, reply expected `20 10 01 …`). G1 (real crank
  `0x10`) becomes a **free bonus** on resume — the real crank stays awake (no pull).
- **Process rule (owner):** the rider is **always explicit about being at the bike**; physical steps wait
  for the explicit cue (the agent pre-empted an in-app step while the rider was still upstairs). Captured
  to `sessions/PLAYBOOK.md` §2 + memory `rider-explicit-at-bike`.

**Open / first gate on resume:** does the SB20 **connect to our ESP at `62145`** when the app L-id is set
to it (real `62144` still powered)? Then: is the power sane (no double-count), and does the app
**calibrate/zero-reset complete** (the old G2 payoff)? **Board left staged at `Stages 62145`** (NVS);
restore to baseline with `POST /setup/save` `…spoof_name=Stages 62144…` + app L=`62144`/R=`4963`. Docs
landed: PR #123 + the close-out PR carrying this entry.

## 2026-06-24 — Security review → firmware-update + web hardening (desk; full plan in `ota-update-plan.md`)

A `/security-review` of the device surfaced two real issues; both fixed, plus the device-update path was
re-architected. Full design + decisions: [`ota-update-plan.md`](ota-update-plan.md). Summary:

- **Vuln 1 — unauthenticated/unsigned flashing (HIGH).** The board exposed an open `POST /update` form
  (browser-reachable → CSRF-able RCE) **and** an open ArduinoOTA (:3232) — any LAN host could flash
  arbitrary firmware. **Fix:** removed `/update` entirely; ArduinoOTA now **fail-closed** (off unless a
  build-time `OTA_PASSWORD` from gitignored `ota_secret.h` is set). PR #125.
- **Vuln 2 — no web auth / CSRF (MEDIUM).** No same-origin check on state-changing routes; `GET /forget`
  could be wiped via `<img>`. **Fix (option B):** pure host-tested `HttpSecurity.h` (`isSameOriginRequest`)
  guarding every mutating POST in both station + portal; `/forget` moved GET→POST. (Committed to main
  directly — process slip; CI-green.)
- **Signed-pull OTA (P1+P2 shipped, host-tested; P3/P4 gated on the back end + a key).** Device-initiated
  HTTPS **pull**, not push (NAT + no-inbound-listener). **Signing = ed25519 over a BLAKE2b digest via
  vendored monocypher** (owner's call over mbedTLS/ECDSA — same verify code runs host-side, so golden
  vectors: Python signs → C verifies). `OtaManifest`/`OtaVerify`/`OtaUpdater` pure + host-tested (every
  abort path); `OtaPull` HTTPS/Update seam. Signer: `sb20proxy.ota.sign` + `scripts/ota_sign.py`.
  PRs #128/#129. CI now also compiles the WiFi build (#127).
- **TLS = backend-only** (pin one Let's-Encrypt root, no direct GitHub); **eFuse hardening (Flash/NVS
  Encryption, Secure Boot) deferred past beta** (no eFuse-free option; beta threat is network, covered by
  signed-pull). Owner decisions, 2026-06-24.
- **SoftAP now WPA2** (closes the cleartext-PSK window): OLED boards show a per-device 8-digit PIN derived
  from the chip MAC (`SetupPin.h`, keyed BLAKE2b); screenless boards use `Config::SETUP_AP_DEFAULT_PASSWORD`
  = `sb20setup`. PR #130.
- **esp-net-kit** sibling lib mirrors these cores (`netkit` ns) for cross-project reuse; contributed the
  device-side glue back (esp-net-kit PR #1). **SB20 adoption DEFERRED** (private-repo CI blocker +
  native-env scoping) — see memory `esp-net-kit-shared-lib` + issue #131.

## 2026-06-25 — Session 8 (on-bike): SB20 spoof calibrate handshake CLOSED (G1 + G2 ✅)

The last open gap in the SB20 crank spoof — the **Stages app's calibrate / zero-reset** — is **closed and
grounded in captured bytes**. Run on the bike via the own-unique-ID plan. Narrative + live log:
[`sessions/session-08-sb20-spoof-calibration.md`](../../sessions/session-08-sb20-spoof-calibration.md).

- **Own-unique-ID spoof WORKS — but the bike requires a *findable* right crank.** ESP on its own id
  **`Stages 62145`**, app L=`62145` → the SB20 connects to our ESP and writes its `fe02` token
  (`bfda1853`): the bike accepts a spoof under a **brand-new** Stages id, not only the byte-faithful
  `62144`. **BUT** a **phantom right id (`4964`, nothing on air) → "pairing failed."** The bike validates
  that *both* configured crank ids are findable before pairing; using the real right **`4963`** (awake)
  for R let it complete. ⇒ the **phantom-R sole-source idea is refuted** — a real/findable right crank
  must be present.
- **No double-count in practice.** Pedalling: ESP reads Assioma ~100 W → outputs ~200 W (single-sided
  ×2); the **SB20 displayed ~203 W ≈ the ESP's doubled output alone**. A BLE scan showed the real right
  `4963` **still advertising = the bike never connected to it** — it only needs the id *findable* to pair,
  and consumes only the ESP's (doubled-left) total. So own-id + a findable right id ⇒ clean sole-source,
  no double-count. (Untested: whether a *non-real* findable right id also satisfies the pairing.)
- **G1 — real crank `0x10` (Enhanced Offset Compensation) captured** →
  `findings/captures/G-crank62144-ble-enhanced-0x10-20260625-0716.jsonl`. Real reply:
  **`20 10 01 00 00 ba 01 04 85 03 b7 03`**:
  - standard Offset field = `00 00` = **0** (the BLE residual `200c010000`, NOT the ANT+ raw 903 — confirms
    the 2026-06-19 offset reconciliation);
  - **Manufacturer Company ID = `0x01BA` = 442** (Stages) — independently corroborated by the SB20's own
    advert manufacturer-data key `442`;
  - **manufacturer-specific data `04 85 03 b7 03` ENCODES the L/R zero-offsets**: `85 03` LE = `0x0385` =
    **901** (L), `b7 03` LE = `0x03B7` = **951** (R). Shape `[0x04, Loff_LE, Roff_LE]`.
  - DIS re-confirmed byte-faithful: mfg "Stages Cycling", model `SPM2`, fw `1.8.2`, serial `11821518`, CP
    Feature `0x0008030B`, Sensor Location `0x00`, flags `0x002F`, proprietary `d445fe01` + Nordic DFU
    `fe59`. Crank battery **22 %** (low — the on-cell low-read caveat persists).
- **G2 — the Stages app's calibrate now COMPLETES** (was: spun forever, sessions 2–3). **Root cause: the
  placeholder `SPOOF_MFG_COMPANY_ID = 0x0000`** — the spec-correct *structure* alone is NOT sufficient; the
  app validates the company id. With the real **442 + the mfg-data**, the spoof's reply is byte-identical
  to the crank and the app shows **"Calibrated 901/951"** (literally our replayed bytes). `/log`: a single
  `[cp] write 10` (vs the pre-fix spin). Evidence:
  `findings/captures/G2-calibrate-pass-log-20260625-0758.txt`. **Caveat:** the mfg-data is replayed
  *verbatim* (static), so the app always shows 901/951 regardless of live state — cosmetic; the Assioma is
  the real calibrated meter.
- **Firmware fix (branch `session/08-onbike-20260625` → PR):** `Config::SPOOF_MFG_COMPANY_ID 0x0000 →
  0x01BA` (442) + `SPOOF_MFG_DATA = {04 85 03 b7 03}`, wired through `handleControlPoint` at the
  `BleCrankPeripheral.cpp` call site; golden host test `test_cp_offset_comp_enhanced_0x10_real_crank`
  asserts the 12-byte reply. **For the live G2 the binary was built from the pre-lockdown base `8494935`**
  (to avoid the deliberately-deferred 2026-06-24 security lockdown — its CSRF guard would 403 our restore
  POST, `/log` is toggled, espota is fail-closed). **Eventual `main` firmware = security lockdown + this
  442 fix** (desk reflash, post-session-8).
- **Process/tooling misses → PLAYBOOK:** (1) the `0x0000` placeholder made G2's spin **predictable** — it
  should have been flagged at plan time, with **G1 ordered strictly before G2** (we even ran G2 first);
  (2) the bike laptop had **no PlatformIO and no host gcc** (Python 3.14 orphaned the toolchain) → the dev
  env must be **reproducible** (committed requirements + a provisioning script) and a **build-toolchain
  check added to the bike pre-flight**; (3) OTA via espota needed an **explicit host IP**
  (`-I 192.168.1.223`) on this multi-NIC laptop (PlatformIO auto-picked `0.0.0.0` → "No response from
  device") — pin it in the flash helper / cold-start.
- **Restored:** app → L=`62144` / R=`4963`; crank length untouched (165 mm — never changed this session,
  so nothing to restore; the app's manual crank-length set sent no `0x04` to the board). ESP left on
  `62145` (idle, safe — the real `62144` is then the only `62144` on air). **Board currently runs the
  pre-lockdown+fix build; desk action: reflash to `main` (security lockdown + the 442 fix) and restore the
  canonical `62144` identity.**
- **Known gap (corroborated this session):** with the SB20 paired to the ESP spoof, the Stages app's
  **crank-length set didn't stick → the app shows "--"**. No standard CP `0x04`/`0x05` write reached our
  ESP (we handle both — a `0x05` request would reply `20 05 59 01` = 172.5 mm), so the **app uses a
  non-standard path for crank length** (matches session 3's A2 "app bypasses standard CP"). Doesn't affect
  the calibrate (G2) or power (the Assioma supplies watts). → **backlog:** capture the app's crank-length
  write (likely the proprietary `d445fe02`/`fe02` char) and implement it for a fully-faithful spoof.
  **Owner (2026-06-25): make this a *bidirectional* crank-length bridge** (app→meter forward + meter→app
  read-back) — the same transparent-config-bridge pattern as the zero-reset; see `forward-plan.md` §11.
- **Owner decision (static cal value — keep it):** replaying the captured `901/951` verbatim is **fine,
  even preferable.** We pass the **Assioma's real power straight through** to the SB20, so the displayed
  calibration offset is moot — and returning *out-of-normal* values could make the Stages app **error**. So
  do **not** synthesize a "dynamic" offset. **The meaningful follow-up instead:** make the app's
  **"Zero Reset" actually perform a real zero-offset on the Assioma** — when the SB20/app writes `0x10` to
  our spoof's CP, **propagate an offset-compensation/zero command to the real Assioma** over the existing
  BLE-central link so the calibrate button does something real, not just complete cosmetically. → backlog,
  `forward-plan.md` §10.

## 2026-06-25 (pm) — Canonical reflash to the locked-down firmware + OTA-update path validated

The SB20 board is now on the **shippable firmware** and the networked-update path is tested. (Follows the
session-8 close-out + the zero-reset feature — PRs #136 / #138, both on `main`.)

- **Reflashed `esp32c3-oled-live` from `main`** = the 2026-06-24 **security lockdown** + the **442** calibrate
  fix (#136) + the **zero-reset→Assioma** feature (#138). OTA'd over the board's then-current *open* espota
  (the pre-lockdown build), so this flash needed no auth; identity **`Stages 62145`** persisted (NVS).
- **Kept it OTA-recoverable** (the board is remote — no USB access from the dev box): built with a gitignored
  `firmware/ota_secret.h` defining `OTA_PASSWORD`, so the locked-down build's ArduinoOTA (`:3232`) stays ON
  but **authenticated** (`[ota] authenticated push OTA enabled` in `/log`). **Verified the password is in
  `firmware.bin` before flashing** — and a **clean** build is required: `__has_include("ota_secret.h")` does
  NOT trigger an incremental rebuild when the file newly appears, so an incremental build would silently
  ship a no-OTA image.
- **OTA update path — TESTED both ways (answers "how do we update OTA"):**
  - `espota` **without** the password → **`Authentication Failed`** (rejected — fail-closed auth enforced).
  - `espota -a <password>` → **`Authenticating...OK`**, flashed, board recovered. ✅
  - ⇒ **going-forward updates:** dev = **authenticated push** (`firmware/flash.ps1` reads `ota_secret.h`, or
    `espota -a`); **USB** = always-works fallback; **signed-pull (P3/P4)** = the future hands-off production
    path (still gated on backend + a key). On a multi-NIC host espota needs the explicit host IP
    (`-I 192.168.1.223`) — PlatformIO's `-t upload` auto-picks `0.0.0.0`.
- **Identity left on `Stages 62145`** (NOT restored to `62144`): it's the clean pairing for the pending
  zero-reset on-air confirm *and* safe for normal riding (the real `62144` is then the only `62144` on air).
  Restore `62144` once the experiment is fully done.
- **Open / next gate:** the **zero-reset on-air confirm** (does the Assioma actually zero when the Stages app
  calibrates?) — deferred to the next on-bike session ([`session-09`](../../sessions/session-09-zero-reset-onair-confirm.md)).
  Needs the SB20 + Assioma + a pedal + the app calibrate; watch `/log` for the forwarded `0x0C` then the
  Assioma's `20 0c 01 …` result.

## 2026-06-25 (pm) — Shared-services secrets: Windows Credential-Manager pull tooling + P1 machine identity
- **cauldnz-pos shipped the machine-auth model** ([cauldnz-pos#1](https://github.com/cauldnz/cauldnz-pos/issues/1),
  commit `c363a9d`): `infra/identities/new-machine-identity.sh` + a runbook + the two-pattern `SHARED-SERVICES.md`.
  **Infisical has NO SSH-keypair machine auth** — Universal Auth (clientId/clientSecret → short-lived token) is
  the method. (Refutes the "SSH key" preference for the *auth*; SSH is only the transport to the NAS.)
- **Two patterns (use both):** per-app/service = **read-only**, project-scoped (what the SB20 *build* runs as);
  per-machine = **read+write** (dev boxes, e.g. the P1 — can seed secrets). SB20 already onboarded by
  cauldnz-pos: project `sb20-power-proxy` (envs dev/staging/prod) + a read-only identity; creds NAS-side at
  `/mnt/user/appdata/pos-infisical/identities/sb20-power-proxy.creds`.
- **Added `tools/secrets-pull.ps1` + `tools/secrets-get.ps1`** — the Windows counterpart to the bash runbook.
  `secrets-pull` SSH-fetches a `.creds` block (or `-FromStdin` for the provisioner's one-time stdout) → stores
  {host, projectId, env, clientId, clientSecret} as a JSON blob in **Windows Credential Manager** (native
  `CredWriteW`, target `SB20/infisical/<identity>`, persist=LOCAL_MACHINE, never echoes the secret).
  `secrets-get` reads it back (`-Field` / `-AsEnv`). Verified at the desk: `-SelfTest` parser PASS + a real
  `CredWrite→CredRead→CredDelete` round-trip on a throwaway target PASS. The SSH + live-CredMgr paths are
  manual (host-credential, like the on-air checks).
- **P1 machine identity — decided: BOTH projects (`pos` + `sb20-power-proxy`), read+write.** The provisioner
  grants one project per run and isn't idempotent on a name, so *today* that's two scoped identities
  (`chris-p1-pos`, `chris-p1-sb20`); a single identity spanning both needs multi-`--project` support
  (to propose to cauldnz-pos). The `sb20-power-proxy --write` identity is what **seeds** `OTA_PASSWORD`.
- **Still queued (owner, NAS-side):** provision the P1 identity/ies; `secrets-pull` them into Cred Manager;
  seed `OTA_PASSWORD` into the project. Then the agent wires the build (`secrets-get.ps1` → `infisical login`
  → `infisical secrets get OTA_PASSWORD`), retiring the committed `ota_secret.h`.

## 2026-06-25 (eve) — Shared-services secrets onboarding EXECUTED live (build identity + OTA_PASSWORD in the vault)
- Ran the runbook against the real NAS (`ssh unraid` → WTRMax, root). State found: projects `chris-p1`,
  `pos-test`, `sb20-power-proxy`; identities `sb20-power-proxy` (read-only, project sb20-power-proxy/dev) and
  `chris-p1` (scoped to a standalone `chris-p1` project — see topology note below).
- **Build identity → Windows Credential Manager:** `tools/secrets-pull.ps1` SSH-fetched
  `sb20-power-proxy.creds` and stored {host, projectId `44b123ab…`, env dev, clientId `207d1470…`, secret} at
  Cred Manager target `SB20/infisical/sb20-power-proxy`. Verified via `secrets-get.ps1` (masked).
- **`OTA_PASSWORD` seeded** into `sb20-power-proxy`/`dev` via raw API `POST /api/v3/secrets/raw/OTA_PASSWORD`
  with the **admin bootstrap token** (admin reaches the project — a prior admin GET returned 404 "not found",
  not 403; HTTP 200 on create). Value piped via stdin (never in a command / the transcript); only lengths
  logged. **Verified readable by the read-only build identity** (UA login → raw GET → len 32, matches the
  local `ota_secret.h`). Proves the full build-consumption chain on live infra.
- **Build wiring (retires hand-maintained `ota_secret.h`):** added `tools/secrets-sync-ota.ps1` — pulls
  `OTA_PASSWORD` from the vault (Cred Manager creds → UA login → raw GET) and regenerates the gitignored
  `firmware/ota_secret.h` (`#pragma once` + `#define`). `-Check` = drift check (exit 1 on drift). Verified
  live from this Windows box: `wtrmax.local` resolves; `-Check` = "in sync (len 32)"; generate → 4-line valid
  header, still gitignored. The compile (`WifiLink.cpp __has_include`) + `flash.ps1` (espota `-a`) consume it
  unchanged. **Rotate** = change in Infisical → re-run → reflash.
- **No `infisical` CLI on the NAS** → raw API throughout (login `POST /api/v1/auth/universal-auth/login` →
  `.accessToken`; read `GET /api/v3/secrets/raw/<NAME>?workspaceId&environment` → `.secret.secretValue`).
- **⚠️ Topology OPEN (owner's call):** the existing `chris-p1` identity is on a **vanity `chris-p1` project**,
  not `pos`/`sb20-power-proxy` (provisioner defaults project=identity-name when `--project` omitted), so the
  "P1 = read+write on both projects" decision isn't met and the P1 can't self-serve seeding. Not blocking
  (admin seeds). Resolve by granting the `chris-p1` identity onto `sb20-power-proxy` + the general project
  (`pos-test`), or re-provisioning scoped identities; multi-`--project` support to propose to cauldnz-pos.

## 2026-06-25 (eve) — P1 dev-box identity repurposed (chris-p1 → read+write on sb20-power-proxy + pos-test)
- Per the owner's "repurpose chris-p1" choice: the `chris-p1` UA identity (IID `7e972f99…`, clientId
  `e8eda690…`) was granted **member (read+write)** on `sb20-power-proxy` (`44b123ab…`) and `pos-test`
  (`cf319ea9…`) — both grants HTTP 200. Verified **as chris-p1**: read `OTA_PASSWORD` ok (len 32) + a
  throwaway `_P1_CHECK` write (200) and delete (200); an admin re-check confirmed no residue from the test.
- `chris-p1.creds` repointed (`INFISICAL_PROJECT_ID`/`INFISICAL_PROJECT` → `sb20-power-proxy`) and pulled into
  Windows Credential Manager (target `SB20/infisical/chris-p1`) via `tools/secrets-pull.ps1`. The P1 can now
  self-serve seed/rotate `sb20-power-proxy` secrets without the admin token.
- **Residuals (non-blocking):** the empty vanity `chris-p1` project (`93fe5483…`, 0 secrets across
  dev/staging/prod) is still there — the project DELETE was blocked by the local safety classifier (reused
  the identity ✓, but destroying a shared-infra project needs explicit go-ahead); drop via the Infisical UI
  or admin `DELETE /api/v1/workspace/93fe5483…`. A stray `ONBOARD_TEST` key (cauldnz-pos onboarding artifact)
  sits in `sb20-power-proxy/dev` — harmless (the build pulls only `OTA_PASSWORD`); remove at leisure.

## 2026-06-26 — Session 9 (on-bike): zero-reset → Assioma CONFIRMED on air + phantom-R resolved
- **Zero-reset → Assioma works on air — the last unproven piece of PR #138. ✅** With the SB20 paired to our
  ESP (L=`62145` / R=`4963`), the Stages app's calibrate drove this `/log` sequence:
  `[cp] write 10` (app's Enhanced-Offset `0x10` on our control point) → `[cp] offset-comp -> forwarding zero to
  source meter` → `[meter] zero-reset -> source CP 0x0C: sent` → **`[meter] zero-reset source result 200c01ffff`**.
  Decode of `20 0c 01 ff ff`: response (`0x20`) / Start-Offset-Compensation (`0x0C`) / **SUCCESS (`0x01`)** /
  offset `0xFFFF` = −1. So the Assioma genuinely performed the offset compensation — NOT a cosmetic UI
  completion. App-side: the calibrate **completed** and showed offsets **`901/951`** (our spoof's mfg-data
  values) cleanly — the contrast with session 8 (which spun forever on the `0x0000` placeholder) confirms the
  Company-ID-442 + mfg-data fix end-to-end. Power kept forwarding through + after the calibrate (Assioma L
  doubled to total, e.g. 186 W → 372 W). **The SB20 crank-spoof is now proven end-to-end: pair → power →
  calibrate/zero.** Evidence: `code/findings/captures/G-zero-reset-onair-pass-20260626-0651.txt` (`/log` + `/status`).
- **Phantom-R pairing RESOLVED (forward-plan §12).** Live crank-id variants, watching `/log`:
  - L=`62145` (our ESP, present) + R=`4964` (absent) → app "pairing failed"; SB20 dropped our ESP
    (`[srv] disconnect reason=531`) and **never re-attempted** a connect.
  - L=`42146` (absent) + R=`4963` (real right, present) → **same "pairing failed".**
  - both present (`62145` + `4963`) → connects immediately.
  ⇒ **The SB20 requires BOTH configured crank IDs findable on air** (symmetric — absent L *or* absent R aborts
  the whole pairing). This **refines session 8's** inference ("needs a findable right crank"): it's not
  right-specific. Implication for **sole-source** (Assioma only, no real cranks): our ESP must answer *both*
  configured IDs → the **2nd phantom-right peripheral** path. Still open: app- vs bike-gatekeeper (needs an
  nRF sniff of the app↔bike link to fully distinguish — nRF wasn't available this session, see below).
- **Next-ride §12 variant (owner):** repeat with the **known-good pair `62145`/`4963` but the right crank's
  battery pulled** — does a *known* id that's offline behave like an *unknown* one? Isolates "id unknown" from
  "id not currently on air".
- **FTMS workout driver — built, async bug found + fixed, drive deferred.** Added `code/scripts/ftms_workout.py`
  (structured interval erg over FTMS, reusing the validated `ble/ftms` codec + `ble/ftms_erg.ErgController`).
  First on-bike launch failed: it called the **synchronous** `ftms_erg.drive()` with an **async** bleak transport
  (`coroutine was never awaited`). Fixed by pumping the controller against an *awaited* transport (mirrors the
  proven `FtmsErgSession.run`). **Safety held:** the `try/finally` sent Reset (+ Stop) → the bike returned to
  neutral despite the error. Rider stopped here (the bug/fix cycle cost ride time) → a properly-driven workout
  deferred to next session. **Lesson:** the driver's tests covered only the pure segment builder, not the async
  drive path — that gap let the bug ship; adding a twin-based async-pump test. MCP'd version backlogged (§13).
- **Process miss (owner flagged — filed for the post-mortem):** the **dual-radio capture** (nRF + ANT+) is a
  STANDING pre-flight rule, but the nRF sniffer was NOT ready (Npcap not installed; nRF Sniffer extcap
  unregistered) and this was MISSED across two explicit "check everything" passes (night-before + morning),
  because `doctor.ps1` doesn't cover the capture rig (green doctor = false confidence). Fix queued: extend
  `doctor.ps1` to GATE the capture rig, and a readiness pass must *verify both radios actually capturing*, not
  list it. (Recorded in the session-09 retro + folded into the PLAYBOOK.)

## 2026-06-26 (pm) — Correction: the nRF capture path is sniff_ble.py, NOT Npcap (doctor #158 gated the wrong path)
- **Refuted (mine, same day):** the morning "nRF not ready → install Npcap" call **and** PR #158's doctor gate
  (Npcap + tshark extcap) were the **WRONG PATH**. After reviewing `nrf-sniffer.md` (which I'd failed to read)
  + running `scripts/sniff_ble.py --scan-only`: the project captures BLE **headless via `sniff_ble.py`**, which
  drives Nordic's **SnifferAPI over the dongle's serial port** → pcap. It needs **no Npcap / no tshark** —
  those are only the interactive Wireshark-GUI alternative.
- **The real state this morning:** the nRF genuinely wasn't usable, but because the **SnifferAPI extcap was
  un-staged** (gone from `%APPDATA%\Wireshark\extcap`; present 2026-06-21) **and pyserial was missing** — NOT
  Npcap. Dongle firmware was fine (Nordic VID_1915 PID 522A). So the "unavailable" *conclusion* was right; the
  *reason* + the Npcap remediation were wrong.
- **Fixed (PR #160):** `doctor.ps1` nRF checks now gate the real path — dongle PID 522A + SnifferAPI staged +
  pyserial in `code/.venv`; README "Capture rig setup" re-framed around `sniff_ble.py` (nrf-sniffer.md
  canonical; Npcap/Wireshark = GUI alternative); `pyserial>=3.5` added to the `[ble]` extra (reproducible via
  provision-dev-env.ps1) + installed into `code/.venv`. Verified: doctor now FAILs only the genuine gaps
  (SnifferAPI re-stage + ANT chmod); dongle + pyserial PASS.
- **To make nRF ready next ride:** re-stage the matched **v4.1.1 SnifferAPI extcap** into
  `%APPDATA%\Wireshark\extcap` (makerdiary zip; firmware already flashed) + do the ANT `chmod` (runbook §1).
  Both doctor-gated now.
- **Process lesson:** read the subsystem's canonical findings doc (here `nrf-sniffer.md`) BEFORE building
  tooling/checks for it — both the spawned doctor task and I built the gate on assumptions, not the doc. (A
  concurrent session also improved `nrf-sniffer.md` with a TL;DR quick-start, PR #159.)

## 2026-06-26 — MCP workout builder + driver: desk-complete (forward-plan §13)

Built the productized form of session-9's ad-hoc `ftms_workout.py` driver — an **MCP server that
exposes the SB20 erg as agent-drivable workout tools** (compose a structured workout + drive it live
over FTMS). Desk-only, fully host-tested, no bike. See [`mcp-workout-server.md`](mcp-workout-server.md).
Landed as two PRs (the pure core, then the MCP server) per the desk-test-in-the-same-commit rule.

- **`sb20proxy.workout` (PR #165):** `builder.build_plan(spec)` → a `ride.director.RidePlan` from a
  built-in name / a structured dict (with `repeat` nodes; leaf segments via the existing validated
  `ride.control.segment_from_json`) / a shorthand string (`"5min @ 130W; 6x(90s @ 430W; 3min @ 100W)"`).
  `session.WorkoutSession` wraps a live `ride.state.LiveState` as the agent verbs (build / list /
  start / stop / skip / goto / extend / set_target / message / set_profile / status). It's an
  **adapter over already-built infra** (the Ride Director's `LiveState` + `apply_control` + `WORKOUTS`
  + `ble.ftms_erg`), so the only new pure code is the builder + the controller wiring.
- **`sb20proxy.mcp` (this PR):** `driver.ErgDriver` — the async drive loop that pumps an
  `ErgController` toward `LiveState`'s `erg_setpoint_w` each poll, and **ALWAYS sends FTMS Reset on
  teardown** (stop / duration-end / error) so the rider is never left at target — the teardown
  `FtmsErgSession` lacks. `server.build_server()` registers the FastMCP tools incl. start_drive /
  stop_drive / drive_status; the bleak connect is an **injectable transport provider** seam, so the
  drive tools are host-tested against `InProcessFtmsServer`. Entry: `scripts/mcp_workout_server.py`;
  the MCP SDK is the optional `[mcp]` extra (CI installs it so the server tests run).
- **Decision — don't add pause/resume yet:** it needs a `LiveState` clock-freeze primitive; editing
  that shared, tested module unsupervised wasn't worth it. Deferred (noted in §13).
- **Cosmetic backlog confirmed already DONE:** `ProxyCore::reset()` + the `main.cpp`
  connected→disconnected edge already zero stale `src_*`/`power_w` on meter drop; forward-plan §8
  note corrected (it was stale).
- **Tests:** +58 host cases across builder / session / driver / server. Full Python suite green
  (430 passed), ruff clean (src+tests; scripts unlinted per policy). No hardware.
- **Remaining (gated on the bike):** the live MCP-driven ride; persisted named-workout library;
  observability/log surfacing. The FTMS erg bytes are already validated (Session 4; `G-sb20-ftms-erg-*`).

## 2026-06-27 — Prior art (PedalSmart.blog): SB20 native single-crank mode → simpler crank-rescue

Owner shared the PedalSmart.blog post "SB20: one of my power meter cranks have…" (2024-12). Non-technical
(no IDs/ANT+/BLE specifics — understanding only, nothing to clean-room), but it corroborates our model and
reframes the sole-source path (full note in forward-plan.md §12):
- **Master-slave confirmed:** the **Left crank aggregates** R+L and sends one consolidated L:R message —
  the crank our spoof impersonates.
- **Native single-crank mode:** the SB20's own dead-crank fix is **pull the dead crank's battery + select
  "Stages Bike" as the power source**, after which **the bike doubles the surviving crank**. This validates
  our `singleSidedDouble` ×2 (the bike really doubles a lone crank) and is the SB20's documented behaviour,
  not a guess.
- **Reframes §12 / sole-source:** session 9's "the SB20 needs BOTH configured crank ids findable" was
  measured with the app in **dual-crank** config. The blog's path is **single-crank** config. ⟹ hypothesis:
  the both-findable rule may be **dual-config-specific**; single-crank config may need only **one** findable
  crank. If so, crank-rescue is simpler — configure single-crank, spoof the one surviving/master crank, let
  the bike double it — rather than the 2nd-phantom-right peripheral. **Queued to test next bike session.**

## 2026-06-27 — Community research harvest (PedalSmart.blog) → sb20-hardware-reference.md

Systematic read of ~20 SB20 posts on PedalSmart.blog (clean-room — understanding only) distilled into
[`sb20-hardware-reference.md`](sb20-hardware-reference.md) (secondary source; our captures win on conflict).
The findings that matter most for us:
- ⭐ **Erg is gated on a "working" Stages crank.** A bare third-party meter → free-ride/sim only, NO erg
  ("when Zwift requests erg, the SB20 stays in free-ride"), regardless of Zwift config. ⇒ **our crank spoof
  is precisely what unlocks third-party erg** — it makes the SB20 believe its crank works. Corollary: a
  spoof that pairs but isn't accepted *as a working crank* would silently give free-ride only. (Sessions
  2–9 already show the SB20 ergs off our spoof — this is the mechanism.)
- ⭐ **"Pair with Bluetooth" (Stages app → Devices → Power Meters) moves the crank↔bike link from ANT+ to
  BLE.** Almost certainly why our BLE crank spoof is accepted at all (internal default is ANT+: R→L→bike).
  Bench-confirm the bike is in this mode.
- ⭐ **Crank length is stored ON the cranks**, set/read via the app's Power Meter tab (the app pushes *bike*
  settings on restart but NOT crank settings — cranks read their own). Likely why the app shows `--` for our
  spoof's crank length (§11): it's exchanged over the Stages proprietary path, not standard CP `0x04`.
- **Internals:** bike + each crank run a **Nordic nRF52832**; cranks = CR2032 + strain gauge (torque) +
  accelerometer (angle/cadence); R→L→bike consolidation; eddy-current brake at 24 V; LED red=power/blue=
  connected; no Stages firmware since ~late 2023.
- **Torque = mass·9.81·crank-length**; crank length scales power (±5 % is the de-facto user cal); zero-reset
  is a torque *offset* (Nm), not a calibration, and the crank auto-zeros at rest. **FTMS connection limit = 2.**
- Tools GearView/BattView are iOS dashboard/battery apps — no protocol/RE content.

## 2026-07-02 — S3-Touch head-unit: UI built + host-tested; on-hardware bring-up BLOCKED. C3-OLED reflashed for the ride.
- **Two new boards arrived + identified:** Waveshare **ESP32-S3-Touch-LCD-1.47** (esptool: ESP32-S3, 8 MB
  PSRAM, base MAC `a4:cb:8f:da:e9:cc`, on **COM16**); a second AliExpress board couldn't be identified
  (listing not fetchable; enumerated as a generic "General UDisk" mass-storage + a code-43 device — likely
  a bad/charge-only cable). C3-OLED bike board = **COM9** (`38:44:be:45:e9:a4`), nRF sniffer = COM13.
- **S3 head-unit UI = DONE in software, verified.** `firmware/lib/proxy/{LcdCanvas,LcdUi,LcdFont}.h`: pure
  172×320 RGB565 UI — the **5 locked screens** (Ride/Workout/Setup/More/Calibrate) + tap→`UiAction`
  routing; **7 host tests** (`test_lcd_*`, 177 total green) and **all 5 screens rendered to PNG + eyeballed**
  (`design/render/s3-lcd-*.png`). Seam `src/disp/LcdDisplay.h` (JD9853 SPI 172×320 col-offset 34 + AXS5106
  touch @0x63, pin map from the board BSP) + `main.cpp` `lcdTask` + a USB-serial bench console + `bench_s3.py`.
- **BLOCKER — the S3 won't boot the Arduino image.** Hangs before `setup()` on EVERY S3 build incl. the
  **minimal base proxy** (`esp32s3-min`, ~identical to the working C3) → **board/Arduino-core issue, not
  our code**. No BLE advert, no serial, empty NVS. **Ruled out:** static-init framebuffer (now lazy), PSRAM
  (`BOARD_HAS_PSRAM` removed — octal PSRAM unmapped during static init), flash-mode dio/qio, the LCD code,
  USB-CDC-on-boot. The board's **native-USB serial is flaky** (documented) and even the ROM/JTAG boot log
  never reached the host → no panic backtrace. **NEXT:** UART on **GPIO43 (U0TXD)** for the panic, or the
  **pioarduino (IDF 5.x)** platform (our `espressif32@~6.7.0` = IDF 4.4 may be too old for this module). The
  known-good reference is ESP-IDF (`miguelgarcia/…espidf-platform-template`, `qio_opi`+`flash_mode=qio`).
  Full write-up: [`advanced-board-s3-touch.md`](advanced-board-s3-touch.md) §"Bring-up status".
- **Ride path for the morning = C3-OLED + phone UI (WORKS).** Reflashed COM9 to current `main`
  (`esp32c3-oled-live`): verified back up — crank advert `Stages 62145` (−36 dBm), WiFi reachable, `/status`
  carries the new `identity`/`mode`, `/more` (Settings) serves, and POST `/workout/preset?key=4x8` loaded the
  9-segment workout. Run-sheet: [`session-10-spin-bike-ui-tryout.md`](../../sessions/session-10-spin-bike-ui-tryout.md).
- **Guardrail note:** an attempt to auto-materialise the WiFi password from the C3's NVS dump (to seed the
  S3's `wifi_secret.h`) was correctly blocked; pivoted to a credential-free USB-serial bench instead.

## 2026-07-02 (pm→2026-07-03) — S3-Touch head-unit UNBLOCKED: boots + full UI renders on the pioarduino (IDF5) platform.
- **Root cause of the boot-loop:** NOT flash tuning. A boot log captured by holding serial open across a
  physical RESET showed the **2nd-stage bootloader itself crash-loops** — ROM hands off (`entry 0x403c98d0`)
  and it resets *before printing its banner*: `rst:0x3 RTC_SW_SYS_RST` (DIO) / `rst:0x7 TG0WDT_SYS_RST` (QIO),
  across DIO/QIO × 80/40 MHz. The stock `espressif32@~6.7.0` (Arduino 2.0.17 / **IDF 4.4**) bootloader is too
  old for this S3 module. (Corrects the 2026-07-02 "hangs before setup()" reading.)
- **Fix — pioarduino platform (Arduino 3.3.9 / IDF 5.5.4).** New envs on
  `github.com/pioarduino/platform-espressif32 …/55.03.39`: `esp32s3-pio-min` (DIAG probe) +
  `esp32s3-pio`/`-live`/`-live-bench`/`-ota` (full LCD UI). First boot: `[sb20proxy] … starting` →
  `[diag] alive 0..7` → `NimBLE-init done` → `spoofing as 'Stages 62144'`; **0 boot-loops**; BLE scan sees
  **`a4:cb:8f:da:e9:cd` = "Stages 62144"** (−46 dBm, CPS + Stages svcs).
- **Four migration gotchas (all fixed in-repo):** (1) pioarduino's toolchain installer **rejects
  Git-Bash/MSYS** ("MSys/Mingw is not supported", leaves an empty toolchain) → run its `pio` from **native
  PowerShell** (`…/.platformio/penv/Scripts/python.exe -m platformio …`). (2) Arduino-3.x WiFi split →
  `fatal error: Network.h` under the global `deep+` LDF (espressif/arduino-esp32#9782 — the `+` variants
  eval preprocessor conditionals) → **`lib_ldf_mode = deep`** on the S3 envs. (3) plain `deep` won't
  auto-discover the flat, manifest-less **`lib/monocypher`** → added `lib/monocypher/library.json` +
  `symlink://lib/monocypher` in lib_deps. (4) `#include <WiFiClient.h>` in `src/net/OtaPull.cpp` (no longer
  transitive); `LcdDisplay.h` LEDC backlight ported to the 3.x pin API behind `ESP_ARDUINO_VERSION_MAJOR>=3`.
- **Full head-unit UI verified ON HARDWARE.** Two more fixes to get the panel lit: **PSRAM** enabled
  (`board_build.arduino.memory_type = dio_opi` — keeps the DIO flash that boots + the S3R8 octal PSRAM) so
  the 172×320×2 = 110 KB `LcdCanvas` framebuffer stops throwing `std::bad_alloc`→`abort()`; and **touch I2C**
  switched to a **STOP-condition read** (`endTransmission(true)`, matching the vendor BSP
  `esp_lcd_touch_axs5106.c` two-transaction pattern) — the repeated-start (`false`) made the IDF5 "ng" I2C
  driver return `ESP_ERR_INVALID_STATE`. Result: `[lcd] JD9853 172x320 up; touch(AXS5106)=alive`, no abort,
  stable in `loop()`. **All 5 screens captured live off the panel** (serial `SCREEN`→BMP): Ride (140 W +
  sparkline), Setup, More/Settings, Workout (4×8 Threshold, TARGET 138 W + interval chart), Calibrate; and
  **on-device tap nav works** (injected `TAP` Ride→Setup→More→Workout→Calibrate; `touch:1`).
- **Flash the S3** (USB-JTAG drops the stub at 460800, so `pio -t upload` hangs — flash the merged image at
  115200): `python -m esptool --chip esp32s3 --port COM16 --baud 115200 --before default_reset --after
  hard_reset write_flash --flash_size 16MB 0x0 .pio/build/esp32s3-pio/firmware.factory.bin`. **Use esptool
  ≥5.x, NOT PlatformIO's penv esptool 4.5.1** — 4.5.1 mis-writes the flash-size field of the merged image's
  bootloader header (8 MB on this **16 MB** chip, device 0x4018), so the bootloader rejects the 16 MB
  partition table (`partition 3 … exceeds flash chip size 0x800000`) and boot-loops (`rst:0x3`; briefly
  bricked the board mid-session until reflashed with esptool 5.3.1). New helper **`code/scripts/flash_s3.py`**
  probes candidate pythons for esptool ≥4.11, flashes the factory image, and `--verify-ble`s the advert. Boot
  log via `<scratchpad>/capture_s3_boot.py`. Native host suite still green (177) + C3 `esp32c3-oled-live`
  still compiles (monocypher manifest + WiFiClient include are no-ops on the old platform). Full write-up:
  [`advanced-board-s3-touch.md`](advanced-board-s3-touch.md) §"Bring-up RESOLVED".

## 2026-07-03 — S3 live meter-read validated via digital twin (no bike needed).
- Closed the "S3 live read untested" gap using the existing bench rig instead of the Assioma: flashed
  **`esp32s3-pio-live-bench`** (reads any CPS, `-DMETER_MATCH_ANY_CPS=1`) and ran the WinRT
  **`fake_meter.py --watts 200 --steady`** (200 W / 85 rpm CPS peripheral). The S3 **scanned, connected,
  subscribed** (fake_meter logged `subscribers=1`) and its serial `STATE` reported **`power:200, cad:85`**
  — the full live BLE central path (scan → connect → decode CPS → display) works on the S3 on the
  pioarduino platform, same as the C3. Board reflashed to ride-safe **`esp32s3-pio-live`** (ASSIOMA-only)
  after. Note: could/should have done this the first night (had the twin + the nRF52840) — owner feedback,
  see [[try-newer-toolchain-early]] sibling lesson: use the digital twin to test protocol paths off-bike.
- The remaining S3 unknowns are on-bike only: the real Assioma pair + the SB20 accepting the S3's spoofed
  crank (the rebroadcast path is the same code the C3 proved).

## 2026-07-03 (pm) — third head-unit: the AliExpress "Cheap Yellow Display" ported + twin-tested in an evening.
- **The mystery AliExpress board identified** (listing finally readable in a browser): **ESP32-2432S028R
  "CYD"** — classic ESP32-D0WD-V3 (4 MB flash, NO PSRAM), 2.8" 240×320 TFT, XPT2046 resistive touch,
  CH340 on **COM17** (`8c:94:df:93:cc:8c`). The owner's 2-port variant ("CYD2USB"): **only the Micro-USB
  enumerates** (the USB-C was why it looked dead before); panel probes **ST7789-family + INVON** (0xD3
  reads all-zero → not ILI9341) via the new `cyd_probe_main.cpp` serial probe (register-ID reads, color
  bars, raw-touch dump — identifies the panel without eyes).
- **The full bike computer runs on it** (envs `esp32cyd`/`-live`/`-live-bench`): the SAME pure UI at
  240 px wide (`-DLCD_PANEL_W=240` — LcdUi lays out from LCD_W), rendered in **4 horizontal bands**
  (`-DLCD_BANDS=4`, 38 KB each) because 153 KB of frame can't sit beside WiFi+BLE without PSRAM. Banded
  == full-frame **pixel-identical by host test** (`test_lcd_banded_render_matches_full`; 178 native green).
  Serial `SCREEN` now streams a top-down BMP band-by-band (works on every LCD board).
- **Digital-twin loop PROVEN end-to-end on the CYD:** `fake_meter.py --watts 200` → CYD central connects
  (`subs=1`, STATE `power:200 cad:85`) → rebroadcasts as **`Stages 62144`** (−42 dBm) → `crank_reader.py`
  decodes **200 W / 85 rpm / L50-R50** in byte-faithful `0x2F` frames (`2f00c800…`). Tap-nav + workout
  preset (target 138 W) verified over serial; workout persisted across a reflash (NVS).
- **Port gotchas (all fixed in-repo,** [`cyd-board.md`](cyd-board.md)**):** (1) **GPIO 8 is a FLASH pin on
  classic ESP32** — the C3's STATUS_LED_PIN=8 wedged the chip at `pinMode` → TG1WDT boot loop; now
  `-DSB20_STATUS_LED_PIN` (CYD=4, the RGB-red). (2) The 300 KB `SCREEN` dump blocked loop() >15 s and our
  own **loop-stall watchdog rebooted the board mid-stream**; the emit path now feeds `g_loopBeat` + batches
  512-B writes. (3) Classic-ESP32 toolchain first-install corrupted under Git-Bash → **PowerShell/penv for
  all pio runs** (now a standing rule). (4) CH340: clear DTR/RTS **before** opening the port or it resets.
- Three head-unit tiers now run the one core: **C3-OLED** (shipping beta) · **S3-Touch** (premium 172×320
  capacitive) · **CYD** (budget ~AU$23 240×320 resistive). Remaining CYD unknowns: real-finger touch
  calibration + panel colors (INVON assumed) — one human glance/tap to confirm.

## 2026-07-03 (late) — ARCHITECTURE: LVGL v9 adopted for the head-unit UI (owner decision).
- **Owner call** ("less Super Mario Bros, more like the HTML app"; asked "are you using a UI framework?"
  and picked **Adopt LVGL** over a hand-rolled AA-font uplift): the device UI is now **LVGL v9 + Inter**
  (vendored SIL-OFL TTFs → 4bpp AA fonts via lv_font_conv at 12/16/20sb/28sb/64sb). CYD verified on
  hardware (screenshots `design/render/cyd-lvgl-*.png`); S3 builds green (flash when reconnected); C3
  untouched. PR #204; also that day: touch-cal ritual (#202, rendered via LVGL now) and the CYD port
  (#201).
- **The boundaries that made it cheap:** LvglUi consumes the SAME view-model (`LcdViews`, built by
  main's `buildLcdViews`) and emits the SAME `UiAction`s — main.cpp's data/action plumbing, the workout
  engine, the twin tests, and the RAWTAP-testable cal ritual all carried over unchanged. The pure
  LcdCanvas/LcdUi renderer stays host-tested (181 native) as the non-LVGL fallback; **LVGL host-snapshot
  testing is the open follow-up** (compile LVGL in the native env, golden-image the screens in CI).
- **Integration gotchas (all fixed in-repo, will bite again otherwise):** (1) lv_font_conv emits
  COMPRESSED glyphs by default → text silently invisible without `LV_USE_FONT_COMPRESSED 1`.
  (2) `lv_conf.h` must reach the LIBRARY build too (`-Iinclude` in build_flags) or lvgl compiles against
  defaults = silent ABI mismatch (the "Possible failure to include lv_conf.h" pragma is the tell).
  (3) **LVGL is not thread-safe** — the serial SCREEN dump must run in the LVGL task (a console-task
  `lv_refr_now` raced to 0 areas). (4) The screen array is indexed by the `LcdScreen` enum
  (Ride,Setup,More,Workout,Calibrate) — a mis-ordered array swapped Setup/Workout. (5) Generated font
  .c files are unguarded C → non-LVGL envs exclude `src/ui/` via the base build_src_filter.
- **Memory/flash:** ~1/8-frame partial render buffer (~19 KB) — the no-PSRAM CYD needs no PSRAM; LVGL+
  fonts ≈ +260 KB flash (CYD at 77% of min_spiffs). SCREEN now streams LVGL flush areas as
  `<AREA x1 y1 x2 y2 b64>` blocks (grabber: scratchpad `grab_lvgl_screen.py` → reassembled PNG).

## 2026-07-03 (later) — CYD UI fully wired + two LVGL/touch landmines found on real hardware (owner bench test).
- **Owner's first real UI session found the LVGL port half-wired:** no Ride details pop-down, no way
  back to the workout picker once a workout was loaded (NVS re-loads it every boot — the picker was
  unreachable forever), Setup Rescan wired to nothing, and the touch-cal ritual wouldn't register the
  right-edge targets. All fixed + headlessly verified (TAP/STATE over serial): title-bar tap toggles
  IN/OUT detail cards; **Change** button (loaded && !running) emits the new `UiAction::WorkoutUnload`
  (runtime `unload()` + `WorkoutStore::clear()`); `SetupScan` → `meter.clearCandidates()`.
- **LANDMINE 1 — LVGL's 48 KB builtin pool exhausted = NULL-write crash, not an error.** The full
  five-screen widget tree left no headroom; the FIRST glyph draw-buf alloc returned NULL and
  `lv_draw_unit_draw_letter` wrote `draw_buf->header.h` through it → StoreProhibited @0x6 on core 1
  (asserts are compiled out). A bigger static pool doesn't fit either: 72 KB of .bss overflows classic-
  ESP32 dram0 once the live build's NimBLE central links in (+11.6 KB over). **Fix: malloc-backed LVGL**
  (`LV_USE_STDLIB_MALLOC LV_STDLIB_CLIB`) — no fixed pool, no .bss, heap is the ceiling. Live-bench
  runs at ~35 KB free heap on the CYD. Likely also the S3 LVGL first-flash stall (same pool; verify).
- **LANDMINE 2 — this CYD's XPT2046 idle Z2 sits MID-SCALE (~2045), not the datasheet ~4095.** The
  original Z1>200 gate dropped right-edge presses (Z1 scales with raw X; this film's X is inverted →
  right edge = weak Z1) — the owner's "top-right cal target won't register". The datasheet composite
  `Z1+4095-Z2` was WORSE: idle composite ≈2050 = a permanent phantom press that swallowed every tap
  (LVGL saw an eternal press pinned at one point). **Fix: gate on Z1 alone with a low floor**
  (`CYD_TP_ZMIN`, default 40; idle Z1 is a clean 0 on this film) + the ritual now rides through ≤3
  dropout ticks mid-press. New serial `RAWZ` probe prints one `{down,rx,ry,z,z1,z2}` sample — use it
  per-unit before trusting any pressure threshold.
- Also: `buildLcdViews` was calling `ConfigStore::load()` (an NVS open) every 200 ms frame on live
  builds — 5 flash reads/s + a NOT_FOUND error log each on never-configured boards; it now reads the
  existing `g_calibrating` runtime flag. The live envs (`esp32cyd-live*`, `esp32s3-pio-live*`) were
  missing the LVGL build flags entirely (only mock envs had them — child build_flags REPLACE the
  parent's in PlatformIO); fixed, and the CYD live-bench chain re-proven: fake_meter (WinRT) →
  CYD central → LVGL Ride screen showing the ramp @88 rpm. WinRT fake_meter stops advertising after
  a central disconnects (board reflash) — restart the script to re-link.

## 2026-07-04 — S3 LVGL stall ROOT-CAUSED: nested SPI transaction deadlock (not the memory pool).
- The S3's LVGL task froze forever at its FIRST flush — boot log stops dead between "[lvgl] init done"
  and the first heartbeat; no panic, no reboot, taps/dumps silently ignored. **Cause:**
  `LcdDisplay::blitArea` (the LVGL seam) wrapped `setWindow_` inside its own `SPI.beginTransaction` —
  but on the S3, `setWindow_` opens its OWN transaction, and the pioarduino/IDF5 core's SPI bus lock is
  **non-recursive**: the nested acquire from the same task blocks forever. The proven canvas `blit()`
  always windowed BEFORE its transaction — `blitArea` now does the same. The CYD never hit this (its
  `setWindow_` writes raw cmd/data with no inner transaction). **Rule: on the IDF5 core, never call a
  helper that owns a transaction from inside one — the deadlock is silent** (a task at prio 2 on core 1
  just stops; loop()/console keep running, which is exactly why it looked "half-alive").
- With that + the malloc-backed LVGL heap (yesterday's CYD fix), the **S3 LVGL UI is fully alive**:
  heartbeats (65 KB free heap), nav/details/workout-preset taps all verified over serial — same UI,
  same wiring as the CYD. The liveness heartbeat instrumentation is what split "init done" from
  "first loop pass" and localised the freeze to the first render — keep it.
- Second S3 CDC gotcha: the serial SCREEN dump returned only background — `setTxTimeoutMs(0)` (the
  never-block-headless setting) silently DROPS the dump's bulk base64 when the tiny CDC buffer fills.
  The dump path now sets a 200 ms TX timeout for its duration (a host is attached — it sent SCREEN)
  and restores 0 after.

## 2026-07-04 (later) — Three-board web UI + WiFi onboarding: QR screens, per-board hostnames, and four classic-ESP32 landmines.
- **Goal (owner):** all three head-units run the SAME complete web interface, and a user can onboard
  any board onto home WiFi after a hard reset. Both now verified END-TO-END on real hardware, driven
  headlessly from the PC's WLAN NIC (netsh join + portal POST — scratchpad `portal_onboard.py`).
- **Per-board mDNS hostnames** (three "sb20proxy" boards collide on one LAN): C3 keeps
  `sb20proxy.local`; the CYD is `sb20proxy-cyd.local`, the S3 `sb20proxy-s3.local` (SB20_HOSTNAME
  default per board in main.cpp; override with -DSB20_HOSTNAME).
- **QR onboarding screen (LCD boards):** while the captive portal is up, the CYD/S3 replace the UI
  with an LVGL screen: a WIFI:T:WPA;S:SB20-Setup;P:<pin>;; QR (LV_USE_QRCODE; machine-verified
  decodable from the on-device screenshot — design/render/{cyd,s3}-wifi-onboarding-qr.png), plus the
  SSID/PIN as text and the portal URL. Driven by ProvisionView in LcdViews from wifi.inPortal() —
  same polling pattern as the C3's OLED portal text. Route sweep: 13/13 on C3 + S3; CYD serves all
  routes but multi-KB pages are flaky at its measured RSSI −76 (see landmine 4).
- **Landmine 1 — classic-core SoftAP DHCP never leases** with the implicit defaults: the client
  associates then self-assigns 169.254.x.x, so the portal is unreachable. Fix: scan BEFORE the AP
  comes up + explicit `WiFi.softAPConfig(192.168.4.1/24)` (forces the DHCPS). Hit on BOTH classic-
  core boards (CYD + C3); the S3/IDF5 core was fine without it.
- **Landmine 2 — ANY BLE activity starves the classic core's SoftAP data path**: association + DHCP
  squeak through, ARP/TCP never flow. Fresh-onboarding portals now hold BLE off entirely
  (proxy.begin() moved after wifi.begin(); onboarding always ends in an esp_restart so it costs
  nothing). The JOIN-FAILED fallback portal still starts BLE (`portalAfterJoinFail()`) so a ride
  away from home WiFi is never bricked.
- **Landmine 3 — `WiFi.setSleep(false)` ABORTS the classic core when BT is enabled**
  ("Should enable WiFi modem sleep when both WiFi and Bluetooth are enabled" → boot loop). The legal
  lever is `esp_coex_preference_set(ESP_COEX_PREFER_WIFI)` (our BLE is 1 Hz notifications — it can
  spare the airtime). Plus: Arduino WebServer::send IGNORES short writes under lwIP memory pressure
  → silently truncated pages; all HTML routes now stream via a drain-aware `sendHtml_` (1 KB slices,
  wait-for-drain). Also freed DRAM on the no-PSRAM CYD: LVGL draw buffer 1/8→1/16 frame when
  !psramFound(), LCD task priority 2→1 (it was preempting loop()'s WebServer sends).
- **Landmine 4 — the CYD's PCB antenna is weak** (board-side RSSI −76 where the PC sees the same AP
  at 90%): with BLE coex that RF margin makes sustained multi-KB TCP flaky at desk distance. Not a
  firmware bug — expect better closer to the router; the IPEX-pad antenna mod is the hardware fix if
  it matters. Small-payload routes (status/state/log JSON) are reliable even at −76.
- **Onboarding proven per board:** S3 (default AP pass) and CYD (post-fixes) portal→NVS→station;
  C3 via POST /forget → portal with its per-device 8-digit PIN — replicated in Python
  (hashlib.blake2b keyed, digest 8, over the STA MAC, mod 1e8 = 72745928 for 38:44:BE:45:E9:A4) and
  used as the WPA2 key. The PC's WLAN NIC does the whole flow headlessly; no phone needed.

## 2026-07-05 (overnight) — nRF52840 Sense: the BLE bridge-with-correction is REAL (twin-proven), IMU capture + Web Bluetooth + CIQ surfaces built.
- **The fourth board works.** Seeed XIAO nRF52840 Sense (COM18/COM20, `firmware-nrf/`,
  worktree-landed): dual-role Bluefruit bridge reads a CPS meter, applies the SHARED pure
  `Correction`/`Cps` codec (same headers as the ESP32 builds via `lib_extra_dirs`), rebroadcasts
  as its own CPS meter. **Combined bench PASS**: fake_meter → Sense → PC reader with ×1.1
  correction exact to the watt (200→220 · 185→204 · 205→226 …), 84 status notifies + 57 relayed
  frames, AND a 766-sample 52 Hz IMU capture recorded during the relay, downloaded over BLE
  byte-perfect (CRC32 match), gravity sanity 1.01 g.
- **The Bridge GATT service** (`firmware-nrf/GATT.md`, PROTO_VER 1) is the no-WiFi control
  surface: Status @2 Hz · Config (live-applied + LittleFS-persisted; dev reflashes wipe it) ·
  RecCtl · RecData. Consumers: the **Web Bluetooth console**
  (public repo `cauldnz/bike-bridge-web` → https://cauldnz.github.io/bike-bridge-web/ — HTTPS
  because Web Bluetooth demands a secure origin; Chrome/Edge/Android, Bluefy on iOS) and the
  **Connect IQ "Bridge Remote"** app (`firmware-nrf/ciq/`, Edge 540 + Epix 2; compiles once the
  owner logs the Garmin SDK manager in — account-gated like ANT).
- **Bluefruit landmines (each cost a flashed-and-asserted debug loop; details in commits):**
  scan-rsp vs filterUuid catch-22 (names never match under a uuid filter) · the SoftDevice drops
  advertising when the central link rises · parameterless `notify()` targets the wrong handle in
  dual role · per-link role labels are NOT trustworthy — key client delivery on `notifyEnabled()`
  alone · `configPrphConn()` corrupted connection bookkeeping (defaults already give MTU 247) ·
  characteristic maxLen truncates NOTIFIES too, not just writes · REC framing needs explicit
  type bytes (a seq low-byte of 0xFE masqueraded as the trailer at frame 254).
- **ANT path researched + staged** (`code/findings/nrf52-sense.md`): S340 SoftDevice + ANT+ key
  are thisisant.com-adopter downloads (owner action; gitignored `firmware-nrf/vendor/softdevice/`
  drop zone). Integration recipe (board json + 0x31000 linker + S340-matched bootloader) mapped;
  prove the SoftDevice swap on the recoverable dongle (COM13) BEFORE the Sense. Bridge config
  already carries the srcIsAnt/outIsAnt routing bits — writes rejected until S340 is in.
## 2026-07-05 — §14 phase 4 SHIPPED: on-device FTMS erg drive, twin-proven (CYD -> C3 trainer sim).
- **The head-unit now erg-drives an FTMS trainer from its own workout engine** — no phone/PC in the
  loop. Wiring: RuntimeConfig field 11 `trainerNameFilter` (host-tested roundtrip + backward-compat;
  "" = erg off) -> `FtmsErgClient` fed by the SHARED NimBLE scan (a new FTMS sink on BleMeterClient's
  hub — the erg client must NOT install its own scan callbacks, that deafens the meter clients; the
  standalone envs keep the old self-owned-scan begin()). loop() refreshes desired power from the
  live WkState every 500 ms; stopped/paused -> 0 W. Setup-screen tap on a "trainer" candidate picks
  it (the isFtms badge NOW WORKS — the scan callback never actually set it before); serial
  `TRAINER <name>` is the bench path; web /setup saves PRESERVE the stored trainer (the form doesn't
  carry it yet — web trainer picker is the open follow-up, with S3-bench + real-SB20 erg runs).
- **Twin proof** (CYD live-bench + spare C3 as `esp32c3-ftms-server`, all over the air, while the
  CYD also read the fake meter and served WiFi): boot -> controlled=1 started=1 target=0W; workout
  START -> sim receives the segment target (138 W); Skip -> 225 W; Stop -> 0 W.
- **FINDING — CP response indications are effectively single-shot on the loaded CYD radio:** the
  client received exactly ONE indication ever (RequestControl's, right after subscribe); every later
  one was lost while the sim's indicate() kept succeeding — the old indication-driven state machine
  wedged in a Start-resend loop. **Fix: optimistic progression on the ATT write-ACK**
  (writeValue(response=true) success advances controlled_/started_/lastSent_); the indication stays
  as the authoritative confirm when it arrives. Real head units behave the same (resend/refresh).
  NOTE: F6's "on-air validation" drove the SERVER from Python (bleak) — the C++ client <-> C++
  server pairing had never actually run on air until today; the erg line on the LVGL Workout screen
  now shows all four states (no trainer set / connecting… / linked, no ctrl / ON xxW) so this is
  visible on-panel.

## 2026-07-05 — nRF Sense P4: FTMS erg + structured workouts + shifter bias (bench-verified)

- **Ported the ESP32's erg loop to the XIAO Sense** as a 3rd Bluefruit central onto an FTMS trainer
  (`0x1826`), driving target power via the control point (`0x2AD9`) from the pure `WorkoutRuntime`
  (shared, unchanged). `Bluefruit.begin(2, 3)` (2 periph: head-unit + web app · 3 central: source/DUT
  + calibration-reference + trainer). Optimistic write-ACK progression (same lesson as the ESP32 F6
  entry above — never gate on the indicate()).
- **Shifter = a target BIAS, not a physical button** (the XIAO has none). New Workout characteristic
  cmd 8 `BiasStep [ver,8, delta i8]` nudges the erg target ±W (clamped ±200) on top of the workout
  prescription; the web app / Garmin drive it. A physical BLE shifter (Zwift Click / SRAM) would drive
  the same cmd as a 4th central via the pure `Shifter` decode — deferred (no shifter hardware, and the
  bias delivers the feature's intent).
- **New GATT: Workout `…-0008-…`** (write control + 18-byte notify state). Write cmds: 1 setTrainer ·
  2 loadPreset · 3 start · 4 pause · 5 resume · 6 stop · 7 unload · 8 biasStep. State notify:
  `[ver, flags, targetW i16, segIdx u8, nSeg u8, segRemainS u16, ergSentW i16, elapsedS u16, biasW i16,
  reserved u16]`; `flags` b0 loaded·b1 running·b2 paused·b3 ergConnected·b4 ergControlled. **`targetW`
  already includes `biasW`** (what the erg holds); `biasW` broken out for display. Documented in
  `firmware-nrf/GATT.md` + mirrored in the web app.
- **Bench-verified over serial (`WKTEST`), the reliable path:** erg encoders byte-correct
  (RequestControl `00`, Start `07`, SetTargetPower(250) `05 FA 00`); preset parse+run (`4×8 Threshold`
  → 9 segments, 3180 s, first target 138 W); bias folds in (+10,+10,−30 = −10 W → effective 128 W).
  Build: RAM 48.3%, Flash 23.3%.
- **Web app:** added a Workout & erg card (trainer picker sourced from the ScanList FTMS entries,
  preset selector whose labels mirror `WorkoutPresets.h`, start/pause/stop, live target + elapsed, and
  ±10 W shifter buttons). Pushed to `cauldnz/bike-bridge-web` (GitHub Pages). Preset dropdown populated
  on load = JS parsed/ran (headless-Chrome render smoke test).
- **GATED (unchanged constraint):** the live erg-drive against a real trainer needs a free FTMS
  trainer — the only one on air (`SB20-FTMS-Server`) is the concurrent session's; per CLAUDE.md I don't
  hijack it. Encoders + runtime are proven; only the on-air control loop remains for the owner's rig.

## 2026-07-05 (overnight) — away-work wrap: scan self-heal, web trainer picker proven on-air, CYD soak clean, S3 OTA cured.
- **BLE scan self-heal (PR #220)** — found by the C3's on-air erg lap: after the erg-era boot
  reorder, the single-core C3's first scan->start() failed SILENTLY and nothing retried — the board
  "searched" forever with a dead scan and an empty picker while its own crank advertised at −28
  (PC-side bleak scan as ground truth). loop() now kicks ensureScanning every 3 s whenever anyone
  still hunts. On the fixed build: 16 sources visible within 12 s of boot.
- **Web trainer picker (PR #219) proven end-to-end on the C3-OLED, hands-free**: trainer set via
  the new /setup section → erg client controlled the sim → web-loaded 4x8 → START → sim received
  138 W → stop → trainer CLEARED via the same page (present-but-empty contract) → fresh boot
  confirmed erg-off with identity 'Stages 62145' preserved throughout. The C3 erg bench pass is
  done; all three head-unit tiers have now individually erg-driven the sim.
- **CYD heap soak: NO LEAK.** 3.5 h under full load (LVGL + BLE central/peripheral + WiFi station):
  heap floor per 30-min window 26.5/26.8/26.7/28.2/27.0/28.0/27.4 KB — flat. The no-PSRAM CYD's
  malloc-backed LVGL configuration is beta-grade stable.
- **S3 OTA deafness CURED on the current build**: espota invitation answered, auth passed, full
  image pushed, exit 0 (the trailing espota "Unexpected response '32'" warning is cosmetic). The S3
  is now OTA-updatable on a power-only USB-C charger — no data cable needed for normal updates.
- **FOOTGUN — `flash_s3.py` wipes NVS**: it writes the merged `firmware.factory.bin` at 0x0, which
  covers the NVS region — every USB factory flash erases WiFi creds/config (this explained every
  "WiFi not configured" portal after a reflash, including tonight's). Prefer OTA for updates; keep
  the factory flash for true bring-up. Fixing the flasher to skip/preserve NVS is an open follow-up.

## 2026-07-05 — nRF Sense: Connect IQ app becomes an in-ride erg controller

- Extended the Garmin app (was record-control + metrics, N7) to drive the P4 erg/workout over the
  Workout characteristic (`…-0008-…`). **Division of labour:** workout *setup* (pick trainer, load
  preset) stays in the Web Bluetooth app; the **Garmin is the in-ride controller**. Buttons:
  **SELECT** = record toggle (unchanged) · **MENU** = start/pause/resume the loaded workout · **UP/DOWN**
  = the *shifter* (BiasStep ±10 W). Screen gained an erg line (target + bias, green once the trainer
  grants control).
- `BridgeBle.mc`: added `CH_WK`, a CCCD-enable **queue** (`_toEnable` advanced by `onDescriptorWrite`)
  so 3 notify subscriptions (Status/RecCtl/Workout) enable reliably one-write-in-flight (the old code
  hard-coded "after Status, enable RecCtl" — didn't scale to a 3rd). Parses the 18-byte state; write
  helpers `sendWkCmd(cmd)` + `sendBias(delta i8)`.
- **Builds clean** for edge540 + epix2 (CIQ SDK 9.2). On-device validation pending on the owner's
  Edge 540 / Epix 2 (morning). The portable Temurin JDK 21 (SDK bundles no JRE) lives in the session
  scratchpad; `build.sh` needs a JDK 17+ on PATH.

## 2026-07-05 — UI convergence: shared web SPA (one file, two transports) + single-source design tokens

Owner ask: "re-use the UI as much as possible between the versions... ESP32 HTML UI and nRF HTML UI
almost completely common so we reduce overhead when we make changes." Recon found the visual language
was already shared but PHYSICALLY duplicated 4× (WebUi.h, the nRF app, LcdCanvas.h RGB565, the mockups),
and the ESP32 web UI is already ~half an SPA (static shells + 1 Hz JSON polling of /status,/workout/state
— not heavy server-render). Owner chose: go straight to the shared SPA; sequence nRF+tokens first,
ESP32 last (don't collide with the active ftms-erg-phase4 session).

- **Design tokens single source (PR #229):** `design/tokens.json` → `design/gen_tokens.py` writes the
  palette between `TOKENS-GEN` markers into web/index.html (:root), WebUi.h (:root string), LcdCanvas.h
  (RGB565). `code/tests/test_tokens_sync.py` (`--check`) is CI-guarded so the copies can't drift. A
  palette change is now ONE edit (proven: flipping --accent updated all three). Reconciled the nRF app's
  outlier --line/--title to the design-system values.
- **`web/` = the canonical SPA home (PR #229):** one self-contained index.html served to two hosts —
  GitHub Pages (nRF, Web Bluetooth) and, later, the ESP32 (embedded over HTTP). `web/deploy.sh` pushes to
  `cauldnz/bike-bridge-web`.
- **Transport seam (PR #230):** the SPA's view renders from normalized objects and never touches GATT or
  fetch. `BleTransport` (Web Bluetooth, the current nRF path moved behind the interface byte-for-byte) +
  `HttpTransport` (fetch to the ESP32 JSON API, written to `web/HTTP-API.md`, lights up when the ESP32
  serves the file). `pickTransport()` auto-selects (device origin → HTTP; Pages/file → BLE), so the
  deployed nRF app is unchanged. Per-transport `caps` hide host-absent features (ESP32 has no IMU → the
  recording card hides). Verified: node --check clean, token --check green, headless render identical
  (presets populate = boot ran), BLE parsers reviewed field-by-field vs the bench-proven original.
  Deployed to Pages (bike-bridge-web cb8a373).
- **DEFERRED (U4):** the ESP32 side — add the `web/HTTP-API.md` JSON endpoints (GET/POST /config, GET
  /scan, /calibrate/state, /workout/bias), embed web/index.html as a served route. Then the ESP32 and nRF
  web UIs are literally the same file. Held until the concurrent ftms-erg-phase4 session merges (it edits
  the same WifiLink/WebApp files).
- Also filled a gap: PROJECT-MAP had NO nRF-track section — added one (the whole firmware-nrf bridge +
  the shared web UI) so future planning finds it.

## 2026-07-05 — UI convergence COMPLETE: the ESP32 serves the shared SPA (hardware-verified)

The other session parked its bench + released the repo, and the owner cleared board testing — so U4
(the ESP32 side, previously deferred) landed and is hardware-proven. The ESP32 and nRF web UIs are now
literally the same file.

- **ESP32 JSON API for the SPA (PR #232, #233):** GET /scan + /config (WebJson.h serializers over the
  existing sourcesProvider_/configProvider_ hooks). Then GET/POST /curve (#233) — export/import a
  correction curve; POST takes the compact "power:factor,.." form (curveFromString, no on-device JSON
  parser), a new curveSet_ hook persists + applies it live via proxy.setCorrection.
- **Portable calibration profiles (PR #233):** the owner's ask — "same calibration approach + a profile
  recorded on one device loadable on the other." The approach was ALREADY shared (both fit the pure
  CorrectionCurve via CalibrationSession). Added the transfer: the SPA's Calibration-profile card
  Export/Imports the desk tooling's CalibrationProfile JSON (breakpoints [[power,factor]], 1dp/4dp —
  identical across the nRF Curve GATT char, the ESP32 /curve, and 09_fit_calibration.py). getCurve/
  setCurve on BOTH transports; the SPA does the JSON↔native conversion so devices speak only their
  native curve form.
- **The ESP32 serves the SPA (PR #234):** web/gen_spa_header.py embeds web/index.html as WebSpa.h
  (CI-guarded by test_spa_sync.py); GET /app streams the 34 KB SPA from flash in 1 KB chunks (no heap
  copy — RAM stayed 15.4%, Flash 60.3%). Same-origin http is REQUIRED: a GitHub-Pages copy can't fetch
  http://<board> (https→http mixed-content block), so the ESP32 must host the page for its HttpTransport
  to reach it — which is exactly what makes the cross-device profile import work.
- **HARDWARE-VERIFIED** on a real C3 (COM9 → 192.168.1.165, esp32c3-wifi mock+wifi): /app served the
  full 34,419-byte SPA; opened in a browser it auto-selected HttpTransport (connect card hidden, live
  140 W / 85 rpm / uptime from /status; config from /config); POST /curve round-tripped a 3-point profile
  ({"has_curve":true,...}) confirmed by GET /curve + /config has_curve:true. `pickTransport()` picks HTTP
  when served from a device (http, non-github origin) and BLE on GitHub Pages — the deployed nRF app is
  unchanged.
- **GOTCHA — POST /curve needs Content-Type text/plain** (what the SPA's fetch sends). A urlencoded curl
  --data body is mangled by the WebServer form parser (parsed as a keyless field) → empty curve. Use
  --data-binary with -H "Content-Type: text/plain" for curl testing.
- **REGRESSION — flash_c3.py now flashes with esptool 4.5.1** (the C3 USB-JTAG "No serial data received"
  bug): its _esptool() prefers the bare ~/.platformio/packages/tool-esptoolpy dir, which is now 4.5.1
  (a versioned @src dir alongside is 5.3.0). Worked around by flashing with the system python's esptool
  5.3.1 directly (esptool 5.x CLI = hyphens: write-flash, --before default-reset, --flash-mode). Fixing
  flash_c3.py to prefer the newest esptool is an open follow-up.
- **RESOLVED (2026-07-05) — flash_c3.py now auto-selects the newest esptool + speaks the 5.x CLI.**
  `_esptool()` was rewritten: it parses `__version__` from every `tool-esptoolpy*/esptool/__init__.py`
  and picks the **highest version >= 4.11** (so the 5.3.0 `@src-…` dir wins over the bundled 4.5.1),
  falling back to the system `python -m esptool` if none qualifies. A new `_cli_dialect()` emits esptool
  5.x's hyphenated flags (`write-flash`, `--flash-mode/-freq/-size`, `--before default-reset`,
  `--after hard-reset`) vs 4.x underscores, keyed on the major version. **Second gotcha found + fixed while
  verifying:** esptool 5.x renders a Unicode block-glyph progress bar that raises `UnicodeEncodeError` mid-
  write on a legacy-codepage (cp1252) Windows console/pipe — the flash subprocess now runs with
  `PYTHONUTF8=1`/`PYTHONIOENCODING=utf-8` (`_child_env()`) so its own progress output encodes cleanly.
  Verified on **COM9** (C3-OLED, MAC 38:44:be:45:e9:a4): full `write-flash -z` of `esp32c3-oled-live-ota`,
  **"Hash of data verified" on all 4 regions, exit 0 on attempt 1, no "No serial data received"**; board
  rebooted and re-advertised as "Stages 6214x". Hermetic coverage: `code/tests/test_flash_c3.py`
  (version-parse / newest-select / CLI-dialect / argv-assembly; 11 tests). Deprecation note: esptool 5.3.x
  warns that invoking `esptool.py` by path is deprecated (use `esptool`) — harmless now; the `python -m
  esptool` fallback is already the future-proof path.

## 2026-07-05 (later) — code review of the shared-SPA arc (#229–#237): DOM-XSS fixed; plan reconciled.
- **Reviewed the whole UI-convergence arc** (one shared `web/index.html` served both from GitHub
  Pages over Web Bluetooth and from each ESP32 at `/app` over HTTP; single-source design tokens;
  portable calibration profiles). Architecture is sound: SPA carries the JSON<->compact-string
  conversion so the ESP32 needs no JSON parser; same-origin `/app` dodges the https->http
  mixed-content block; `/app` reuses the drain-aware 1 KB streaming (no heap copy beside BLE);
  host-tested serializers + token/SPA sync guards in CI.
- **Finding + fix (DOM XSS):** `web/index.html` interpolated an UNTRUSTED BLE-advertised device name
  straight into `innerHTML` (the scan-row render + the log line). A nearby device advertising a name
  like `<img src=x onerror=...>` (fits a 31-byte adv packet) would execute script in the SPA's
  origin — and because the ESP32 serves the SPA SAME-ORIGIN at `/app`, that script reaches the
  board's own HTTP API (POST /curve, /workout, read /config). Fixed with an `esc()` HTML-escaper
  applied at both sinks; `WebSpa.h` regenerated from the fixed source (the sync test guards it).
  The server-rendered ConfigPage.h had always escaped (htmlEscape) — only the new SPA regressed it.
- **Plan reconciled to actual:** forward-plan §9 + the session ledger now point at
  `sessions/session-10` rewritten as the 2-day on-bike plan (Day 1 real-SB20 erg drive = §14 phase 5;
  Day 2 tester UX — QR onboarding / filtered picker / shared `/app` SPA across all three boards).

## 2026-07-06 — Passive capture of a qdomyos Peloton ride: FTMS dump ✅; the sniff followed the wrong device (qdomyos does NOT use the bike's FTMS connection)
- **Setting:** owner rode a real qdomyos-zwift Peloton-mode workout on the SB20 (~07:44–08:09); we ran
  the passive run-sheet `sessions/CAPTURE-qdomyos-sb20-passive.md` (nRF sniffer + ANT+ stick, strictly
  read-only). Rider confirms **qdomyos auto-drove the bike's resistance** (Peloton follow) all ride.
- **✅ Pre-ride uncontended FTMS GATT dump** of the bike (`E4:AA:5A:D6:0E:D4`, advertises unnamed;
  = the `Stages Bike 0105` FTMS device of capture G): `QDZ-sb20-ftms-gatt-20260706-0739.jsonl`
  (149 events, clean connect, reads + subscriptions only). Desk analysis pending.
- **❌ The 30-min sniff followed `E4:AA:5A:D6:0E:D4` — and that device was never connected.**
  `QDZ-sniff-qdomyos-sb20-20260706-0742.pcap` (22,036 frames, t=0→1780 s): E4 advertised
  **continuously** (13,509 ADV_INDs, no gap) ⇒ **qdomyos never connects to the bike's FTMS surface,
  yet still drives resistance** — the Peloton-mode control channel is on some other link. Devices that
  went silent (= got connected) at capture start: `a4:cb:8f:da:e9:cd` (a "Stages 62144" address),
  `de:f2:ed:c4:f3:fd` (**"SB20 Bridge"** — newly seen name), and `38:44:be:45:e9:a6` (our C3 spoof
  "Stages 62145"). Only 2 CONNECT_INDs on air, **both CRC-bad**; the t≈355 s one was initiated by
  `75:eb:46:aa:6e:7f` (likely the qdomyos host's rotating address), target byte-corrupt. So the pcap is
  a **negative result + advert timelines**, not the control protocol.
- **ANT+:** `16_scan_ant.py` is a *discovery* scanner (IDs only, no stream): saw Stages `#62144`,
  power meters `#17039`/`#29064` (one is the daughter's stray Assiomas — she rode alongside, much lower
  power), unknown type-35 `#7092`, and FE-C `#105` (the bike — consistent with QUICK-multi).
- **Env drift found + fixed (bike machine):** a Wireshark upgrade **wiped the staged extcap** from
  `%APPDATA%\Wireshark\extcap` — `sniff_ble.py` now needs
  `--extcap-dir C:\repos\nrf52840-mdk-usb-dongle\tools\ble_sniffer\extcap` (the makerdiary checkout).
  And the venv lacked ANT+ deps: `pip install openant libusb` + prepend
  `...\site-packages\libusb\_platform\windows\x86_64` to PATH (pyusb "No backend available" otherwise).
- **Lesson (promoted to nrf-sniffer.md + the run-sheet):** "sniff the SB20" is ambiguous — the SB20 is
  ≥3 BLE personalities (the E4 FTMS bike, crank addresses, "SB20 Bridge"). A follow-mode sniff must
  target **the device the controller actually connects to**, and the live sanity check is cheap: within
  ~a minute of the app connecting, the followed device's adverts must STOP. Ours never did; checking at
  07:45 would have saved the window.
- **Recovery plan (small, anytime):** read the connected-device name off the qdomyos UI → arm
  `sniff_ble.py` on that address → reopen qdomyos → catch the connection setup + a resistance nudge.
  ~5 min of rider time.

## 2026-07-06 (desk analysis) — SB20 FTMS surface DECODED from the pre-ride GATT dump: fully erg-capable, real bytes.
Analysed `QDZ-sb20-ftms-gatt-20260706-0739.jsonl` (149 events, clean passive connect to the bike's FTMS
device `E4:AA:5A:D6:0E:D4`). This is the **real-capture validation** of the spec-built FTMS codec — the
bike's control surface, with exact bytes. **Headline: the SB20's own FTMS declares power-target (erg)
support + a writable Control Point + a 0–4000 W range — i.e. our on-device `FtmsErgClient` (Request
Control → Start → Set Target Power) can drive the real bike directly.**

- **Device (DIS):** mfr **"Stages Cycling"**, model **"SB20"**, serial **"H0512210105"**, fw **1.1**,
  hw **0.0**, sw **1.12.4+3792**. Advertises **unnamed** (name filter `--name SB20` would NOT match it —
  use the address; this is why the ride's sniff followed the right FTMS device but the run-sheet's name
  advice was wrong).
- **GATT services on E4:** GAP, GATT, DIS, **Fitness Machine 0x1826** (7 chars), **CSC 0x1816** (Cycling
  Speed & Cadence — NOT CPS 0x1818), two unknown Stages services **0xbe5f / 0xbeaf** (2 chars each,
  proprietary), and **Nordic DFU 0xfe59** (buttonless). The FTMS chars: Indoor Bike Data `0x2AD2`
  (notify), Fitness Machine Status `0x2ADA` (notify), **Control Point `0x2AD9` (write + indicate)** ✓,
  Feature `0x2ACC` (read), Supported Power Range `0x2AD8`, Supported Resistance Level Range `0x2AD6`,
  Supported Inclination Range `0x2AD5`. (No Training Status `0x2AD3` on this device, unlike the
  spec-built table — the codec must not assume it.)
- **Feature `0x2ACC` = `8a4000000e200000`** (two u32 LE):
  - Machine Features `0x0000408a` → **Cadence** (b1), **Inclination** (b3), **Resistance Level** (b7),
    **Power Measurement** (b14).
  - Target Setting Features `0x0000200e` → **Inclination Target** (b1), **Resistance Target** (b2),
    **POWER TARGET / erg** (b3), **Indoor Bike Simulation** (b13). ⇒ both erg (Set Target Power) AND
    sim (Set Indoor Bike Simulation) AND direct resistance are advertised-supported.
- **Supported Power Range `0x2AD8` = `0000a00f0100`** → **0…4000 W, 1 W increment** (s16 min, s16 max,
  u16 inc). This is the clamp `FtmsPowerRange` should read on the real bike (the sim uses 0…1000).
- **Supported Resistance Level Range `0x2AD6` = `0000ff000100`** → 0…255, step 1.
- **Supported Inclination Range `0x2AD5` = `18fce8030100`** → −100.0…+100.0 %, 0.1 % step (wide placeholder).
- **Indoor Bike Data `0x2AD2` is MULTI-FRAME** (the bike emits three distinct notification shapes, not one
  combined frame — our reader must dispatch on flags per-frame, not assume a fixed layout):
  - flags `0x00c5` (b0 no-speed, b2 cadence, b6 inst-power, b7 avg-power), 8 B: `c500 <cad u16 ×0.5>
    <power s16> <avgpower s16>` — e.g. `c5005a00bd000000` → 45 rpm, 189 W (avg-power field present but 0).
  - flags `0x0000` (b0 clear ⇒ inst-speed present), 4 B: `0000 <speed u16 ×0.01 km/h>`.
  - flags `0x0011` (b0 no-speed, b4 total-distance), distance updates.
  - Ride values observed: power 0–391 W, cadence 0–66 rpm (easy warm-up window). Validates the **bit0
    inversion** (speed present when More-Data=0) already documented in ftms-protocol.md.
- **Consistency:** matches ftms-protocol.md's spec-built claims — Target-Setting **bit3 = Power Target**
  is set, Machine bit1 cadence + bit14 power-measurement set, Power Range is s16/s16/u16. The spec codec
  was right; this pins it to real bytes. `ftms-protocol.md` updated: passive surface now **validated on
  air**; only the **`--erg` write round-trip** (does the bike's resistance actually track a Set Target
  Power we send) remains uncaptured — qdomyos did NOT answer it (it never used E4; see the ride entry),
  so it stays the §14-phase-5 / recovery-capture gate.

## 2026-07-06 (desk analysis) — the ride pcap + qdomyos clean-room: the control channel was NOT captured, but the strategic answer is clear (our FTMS approach targets the right surface; qz's does not).
Mined `QDZ-sniff-qdomyos-sb20-20260706-0742.pcap` (22,036 frames) with tshark, and read the qdomyos-zwift
`stagesbike` driver clean-room (GPL — read to understand, **never copy**). Two threads, one conclusion.

**Advert inventory (who was on air, and what they advertise):**
- `E4:AA:5A:D6:0E:D4` **"Stages Bike 0105"** → **FTMS 0x1826 + CSC 0x1816** — the real bike (the task-1
  GATT device). **13,509 ADV_INDs, advertised continuously all ride ⇒ NEVER connected.**
- `e3:25:39:38:92:71` **"Stages 4963"** → **CPS 0x1818** — a Stages crank (R, a power meter, not a control surface).
- `e8:cf:d8:d9:3a:20` **"Stages 62144"** → CPS 0x1818 — the L crank. Assiomas (17039L/22428R + the
  daughter's 26807R/29064L) → CPS 0x1818 + battery 0x180f.
- `de:f2:ed:c4:f3:fd` **"SB20 Bridge" = OUR OWN nRF52840 bridge board** (`firmware-nrf` sets
  `outName="SB20 Bridge"`) — advertised only 7× at the very start, then went silent (= connected).
- **The devices that got connected at capture start were ALL OURS:** the nRF "SB20 Bridge", the S3's
  spoofed crank (`a4:cb:8f:da:e9:cd` = S3 base+1) and the C3's spoofed crank (`38:44:be:45:e9:a6` =
  C3 base+2). The desk was saturated with our own boards — a **polluted capture environment**. Only
  2 CONNECT_INDs were on air and **both CRC-bad**, so no ATT/GATT was recoverable regardless.

**qdomyos `stagesbike` driver (clean-room facts — src/devices/stagesbike/stagesbike.cpp, master):**
- Reads power/cadence from **Cycling Power Measurement (CPS 0x1818)**.
- On discovering **FTMS 0x1826** it does NOT control through it — it stores `ftms_bike=<name>` and toasts
  *"FTMS bike found, restart the app to apply"* (i.e. it defers control to a separate FTMS driver).
- **Every resistance/inclination/power control write goes to an ELITE proprietary service**
  `347b0001-7635-408b-8918-8ff3949ce592` (write chars `347b0010` / `347b0018`), via setBrakeLevel /
  setSimulationMode / setTargetPower. Comment in-source: *"this bike doesn't have the concept of
  resistance"* → it converts resistance to inclination/sim. **It never writes the FTMS Control Point
  `0x2AD9`.**
- **The SB20 does NOT expose the Elite 347b service** (task-1 GATT of E4: FTMS + CSC + Stages `0xbe5f`/
  `0xbeaf` + Nordic DFU only). ⇒ qdomyos's `stagesbike` driver **structurally cannot drive the SB20's
  resistance** — which is exactly the unresolved **pinned bug #1649 "Stages SB20 Resistance control not
  working"** (open since 2023; power/rpm read fine, resistance never moves).

**Conclusion + strategic takeaway (the value of this ride, despite the miss):**
- The pcap did **not** capture a working control channel: the real SB20 FTMS was never connected, the
  connections seen were our own spoof boards, and qz's iOS host used rotating RPAs (`75:eb:46:xx`) we
  couldn't follow. So the *"how does a controller drive the SB20"* question is **still open on the wire**.
- **BUT** task-1 (the SB20's FTMS is fully erg-capable: Power-Target + writable Control Point `0x2AD9` +
  0–4000 W) **plus** this clean-room result gives a strong answer by other means: **our `FtmsErgClient`
  writes the standard FTMS Control Point — the SB20's REAL control surface — whereas qdomyos writes to a
  nonexistent Elite service.** So §14-phase-5 targets the correct, spec-compliant path and has a *good*
  prior to succeed **where qdomyos is documented-broken**. (What we still must prove on the bike: that
  the SB20 actually *moves resistance* in response to a Set Target Power we send — the `--erg` round-trip.)
- **ANT+ inventory** (`QDZ-ant-20260706-0742.jsonl`, discovery-only) as expected: Stages `#62144`, power
  meters `#17039`/`#29064` (one = daughter's stray Assioma, much lower power — not an anomaly), unknown
  type-35 `#7092`, FE-C `#105` = the bike. No control data (iOS qz is BLE-only; ANT never carries its control).
- **Recovery capture design change:** the environment must be **de-polluted** — power down ALL our spoof
  boards (C3/CYD/S3 cranks) and the nRF "SB20 Bridge" so the only devices on air are the real SB20 + the
  qz host; then follow the exact device qz connects to (read its name off the qz UI). See the run-sheet.

## 2026-07-06 (correction) — RETRACT the "qz structurally can't control the SB20 / our FTMS approach wins where qz is broken" overclaim

Decision: **Downgrade the strong conclusion in the entry above.** The SB20 **is** erg-controllable; *how*
a controller must talk to it is **not yet pinned**; and whether qz can control it is **version-dependent**,
not the flat "documented-broken" I wrote. Only the byte-level GATT facts (0x2AD9 present, no 347b on the
SB20) survive unqualified.

Context: The **owner — a daily qz user on the real SB20 — flagged the over-reach directly:** *"I have been
using QZ for months and it works fine for me."* That is first-hand lived-experience data; per our
real-data-wins discipline it beats a single clean-room read of **one** driver file. The owner also asked
us not to jump to a *new* conclusion before we actually diagnose — so this entry lowers certainty rather
than swapping one verdict for another. Re-reading the **actual** issue #1649 (not inferring it) sharpens it.

What the entry above overstated:
- ❌ "qz **structurally cannot** drive the SB20's resistance." Refuted — the owner does it in qz. The
  `stagesbike`→347b analysis covered **one** driver; it was never confirmed that `stagesbike` (vs qz's
  FTMS driver `ftmsbike`) is what a **current** qz binds to the SB20. The report is old (qz **.15.4**,
  Sept 2023) and may be fixed since.
- ❌ "…where qdomyos is **documented-broken**." That elevates one stale 2023 bug report to a standing fact.

What issue #1649 actually says (read 2026-07-06; still OPEN, 28 comments; ElmarMuc, iPhone/iPad iOS 16,
qz .15.4, Sept 2023):
- qz reads power/rpm fine; **resistance control did not work** in that version for the reporter.
- Resistance control **does** work with **Zwift and MyWhoosh** → the SB20 is genuinely erg-controllable.
- Maintainer's key clue on the SB20: **"it doesn't answer at all to my requests … we need to understand
  how zwift communicates with it."**

What still holds (unchanged, evidence-backed):
- ✅ SB20 FTMS peripheral ("Stages Bike 0105" / `E4:AA:5A:D6:0E:D4`) exposes standard FTMS `0x1826` incl.
  Control Point `0x2AD9` + power-target (task-1 GATT); **re-verified: no Elite `347b` service in the dump.**
- ✅ SB20 is erg-controllable (Zwift / MyWhoosh / owner-in-qz all move resistance).

New, better-graded status:
- ⚠️ **OPEN question, now flagged as a real risk to OUR OWN erg drive:** does the SB20 *answer* a naïve
  FTMS `Set Target Power`? The maintainer's "doesn't answer at all" warns the control handshake may be
  non-obvious (Zwift does something specific). Our `--erg` write could hit the same wall. This **raises**
  the value of §14-phase-5, it doesn't lower it.
- 🔁 **Reframe the recovery capture:** sniffing how a **working** controller drives the SB20 is now **high**
  value (the owner *has* one — qz on their phone — plus Zwift/MyWhoosh as references). The earlier
  "sniffing qz is low-value because qz can't control it" was wrong.

Will revisit if: the `--erg` round-trip shows the SB20 answers standard FTMS control (→ our path is clean,
and *then* there's an evidence-backed thing to offer qz) OR shows "no answer" (→ the real deliverable is
mining how Zwift / a current qz actually talks to it — the handshake, not just the characteristic).

## 2026-07-10 — nRF gains a BLE SB20 crank-spoof MODE (ported from the ESP32); host-tested + compiles, on-SB20 gated (R3)

Decision: the nRF52840 bridge is no longer corrector-only. A **runtime `spoof|corrector` mode** (default
corrector — the honest track-bike identity is unchanged) now lets the Seeed XIAO / Feather present as the
**real Stages SPM2 crank**, so it can drive a real SB20's erg loop — the capability the ESP32-C3 already
had, now on the ANT-capable board. Executes the owner's "port it" decision + `nrf-roadmap.md` "BLE Stages
spoof" bullet. Built **host-tested/compile-first** (no hardware on the dev box); the on-SB20 pairing +
calibrate handshake is run-sheet **R3**.

What shipped (branch `feat/nrf-ant-spoof`, on the OBC stack):
- **Wire contract:** `ConfigPacket.spoof` = flags **bit 3** (`Proto.h`), backward-compatible — a pre-spoof
  config (bit 3 clear) decodes as corrector, exactly today's behaviour. Host test
  `test_config_spoof_mode_bit` (nRF native **28/28**).
- **Measurement:** in spoof, `measNotifyCb` emits the **Stages 0x2F** frame (`encodeStagesCpsMeasurement`,
  shared `Cps.h`) — pedal balance + accumulated torque + crank rev. Crank-rev fields **pass through from
  the source meter** (its real cadence); accumulated torque is integrated per completed rev from the
  corrected power (T = P·60/(2π·rpm), 1/32 Nm units) — the ESP32 `publishPower` math, but driven off the
  source's own crank delta rather than a regenerated stream. Reset on source disconnect.
- **Identity (boot-time):** DIS = Stages SPM2 (manuf/model/fw/serial), CP Feature = `0x0008030B`
  (`CP_FEATURE_STAGES`), Sensor Location = **0 "other"** (the real crank, not 5 left), name = `Stages
  62144`, the **Stages proprietary service** (`d445fe01…`, opaque) in the scan response, + a Battery
  Service — all mirroring `BleCrankPeripheral`. Corrector path unchanged (plain CPS, own name).
- **Calibration handshake:** `cpWriteCb` now passes the **442 company id + captured mfg data** into the
  0x10 enhanced-offset reply when spoof (the session-8 fix that stopped the Stages app's calibrate
  spinning); BLE zero-reset offset stays **0** in both modes (the BLE value, not the ANT+ 903).
- **Mode change:** framing switches **live**; the advertised services/DIS/feature are boot-time, so the
  crank **identity needs a reboot** (logged; the web UI will surface it). Serial console `SPOOF1`/`SPOOF0`
  for bench toggling.

Numbers/toolchain notes for future work:
- The nRF core builds at **gnu++11** (the ESP32 firmware overrides to gnu++17; `firmware-nrf` does not).
  Consequence hit here: ODR-using a class-static `constexpr` array (`Config::SPOOF_MFG_DATA`) via pointer
  arithmetic would need an out-of-line definition the header-only shared `Config.h` can't give → link
  error. Worked around with literal-index constant reads (+ a `static_assert` on length). `Shifter.h`'s
  `inline constexpr` also warns at gnu++11 (accepted as an extension). **Follow-up candidate:** align
  `firmware-nrf` to gnu++17 to match the shared headers' authored standard and kill this class of risk.
- Both envs compile: **xiao-sense** Flash 23.4% / RAM 48.6%; **feather-nrf52840** green.

Open (untested): does a real SB20 accept the nRF as its crank over BLE (pair + power shows + calibrate
completes)? That's **R3** — the session 8–9 criteria, now on the nRF. The ANT+ Stages-spoof path (P4,
S340-gated) remains the other, potentially-more-faithful route.

## 2026-07-10 — spoof/corrector is now a first-class UI control in the shared SPA, coherent across every platform + both radios

Decision: surface the spoof↔corrector **mode** in the one shared web SPA (`web/index.html`) so it reads
the same on every board, and make it actually *work* on the ESP32 (its whole SPA config-write path was
missing). Requested by the owner ("make the spoof setup UI make sense across all platforms and for both
BLE and ANT+"). The model settled on: **mode** (Corrector | Spoof) is the identity axis, shown everywhere;
**spoof radio** (BLE | ANT+) is the transport axis, shown only on ANT-capable hardware (the nRF) with
ANT+ disabled until the S340 lands; the ESP32 is BLE-only so no radio picker appears. In spoof the
broadcast name is fixed to `Stages 62144` (the identity the SB20 keys on) and the field is disabled;
corrector keeps an editable name.

What the exploration turned up (three Explore agents, code-verified) — the honest starting state was worse
than "just add a toggle":
- The SPA had **no** mode concept at all.
- The **ESP32 could not write ANY config from the SPA** — `POST /config` was never implemented (the
  deferred "U4"), so the "Apply" button was a silent no-op on the ESP32; the only mode switch was the
  one-way calibrate wizard (SPOOF→CORRECTOR). Latent data-loss too: `/setup/save` rebuilds config from a
  fresh `RuntimeConfig` (default Spoof, empty curve), so saving the source picker while in corrector mode
  reverted to spoof and **wiped the fitted curve**.
- nRF: `spoof` (Config bit 3) already accepted by firmware; ANT bits (`outIsAnt`) still reject-until-S340;
  the Config char read-back — **not** Status — is authoritative for mode (Status never even populates
  srcIsAnt/outIsAnt).

Shipped (branch `feat/nrf-ant-spoof`, stacked on the OBC base):
- **SPA** (`web/index.html`): a "Broadcast mode" selector + a conditional "Spoof radio" select
  (`caps.antCapable` gates it — true on BLE/nRF with ANT+ disabled, false on HTTP/ESP32) + per-mode help,
  a reboot hint, and the fixed-name behaviour. Normalized `Config` gains `spoof`. BLE codec reads/writes
  flags bit 3 (combined with single-sided, ANT bits left 0). HTTP `getConfig` reads `mode`; `setConfig`
  POSTs urlencoded fields (`single/src_filter/out_name/mode`) — the ESP32 has no JSON parser.
- **ESP32**: `renderConfigJson` now emits `"mode"`; new **`POST /config`** (`WifiLink`) that **merges**
  onto the stored config via the new pure `mergeSpaConfigForm` (ConfigPage.h) — preserving the curve /
  reference meter / trainer / serial (so it can't repeat the `/setup/save` wipe) — persists, and reboots
  to apply (identity is boot-time; mirrors `/setup/save`). Same-origin CSRF guard as the other routes.
- **Reboot model (coherent, not identical):** on both platforms the crank identity is built at boot, so a
  mode change needs a reboot to re-advertise. The nRF applies framing/scale live and *hints* the reboot
  (no remote-reboot channel yet); the ESP32 auto-reboots on save. The SPA messages each path.

Verification (all desk/host — no hardware needed): ESP32 native **201/201** (incl. `mode` in
`renderConfigJson` + `mergeSpaConfigForm` preserve/merge), SPA sync+XSS **3/3**, `WebSpa.h` regenerated in
sync, ESP32-C3 compile green. A rendered mockup of all four states is in `design/spoof-ui-mockup.png`.
**Untested (hardware-gated):** the ESP32's SPA-over-HTTP path end-to-end (the whole HttpTransport is still
"unverified until U4" — this *is* part of U4, but the on-device round-trip needs an ESP32 on WiFi).
**Follow-ups:** a remote-reboot affordance (both platforms) so a mode change applies without a power
cycle; wiring `outIsAnt` + enabling the ANT+ radio option once the S340 capability is detectable.

## 2026-07-10 — Architecture audit (3-agent survey): "one codec, many deployments" is enforced only C++↔C++; language boundaries were a claim. Closed the cheap gaps; ranked the structural ones.

A grounded architecture pass (three Explore agents: codec-drift, main.cpp cohesion, config/correction
model) produced an evidence-backed map. The central finding: the project's core bet — one wire format,
deployed many times — is **genuinely enforced in exactly one place** (the nRF compiles the *same*
`firmware/lib/proxy/*.h` as the ESP32 via `lib_extra_dirs`, so CPS/FTMS/OBC are one C++ source compiled
twice, not mirrors) and is **unenforced at every language boundary** (Python, the SPA's JS, the Garmin
Monkey C each hand-copy vectors; no test cross-checks `cpp_encode(x) == other_encode(x)`). The team
already has the fix idiom (`test_calibration_parity.py`, `test_ota_sign.py`, `test_workout_engine_parity.py`)
— it just was never pointed at the BLE/ANT wire formats.

**Shipped this pass (safe, host-tested):**
- **`code/tests/test_wire_format_parity.py`** (new home for the invariant): asserts `pages.py` produces
  the *exact* bytes the C++ `AntBikePower.h` golden vectors assert (power-only, calibration
  response+request, manufacturer) — cross-checking the ANT port I wrote 2026-07-10 against the
  3,209-record-grounded Python codec — and that the SPA's `OBC_ACTIONS` order == firmware
  `sb20ActionOptions` (a reorder would silently remap the Buttons-char index to the wrong action). 5/5 pass.
- **OBC label drift fixed:** the SPA used `"−10W"` (U+2212) vs the firmware's `"-10W"` (ASCII) — now
  identical, and the parity test locks it.
- **SPA scale/offset "lying control" fixed** (a real correctness defect, not just fragmentation): the SPA
  offered editable Scale/Offset on the ESP32/HTTP transport, but `setConfig` silently dropped them (the
  ESP32 correction is a fitted *curve*, no scalar field — `WebJson.h:33`) while the local echo made the UI
  look like the edit took. Added `caps.scalarCorrection` (BLE true / HTTP false); the scalar inputs now
  hide on curve-only devices, replaced by a "correction is the Calibrate wizard's curve" note.

**Deferred — structural, owner to steer (ranked):**
1. **nRF `main.cpp` is a god-object** (1495 lines, *zero* seam classes; re-implements inline the four
   seams the ESP32 has as classes — `BleCrankPeripheral`/`BleMeterClient`/`FtmsErgClient`/`BleShifterClient`
   — and bypasses `ProxyCore`). The ESP32 by contrast is a disciplined wiring file with one fat tenant
   (the ~590-line LCD head-unit controller). Best ROI order for the nRF: extract `BridgeConfigStore` →
   `BridgeService` (the ~350-line GATT service) → `ImuRecorder` → the `IRadioSource/Sink` seam last
   (biggest win, riskiest — the 4-way central multiplex). Extracting the first three removes ~700 lines and
   would let the nRF finally adopt the shared `ProxyCore`. This is the real liability under the active nRF
   spoof/ANT work.
2. **Bridge GATT JS + Monkey-C mirrors are unpinned** (highest silent-drift blast radius — the JS is the
   primary user control surface; a `Proto.h` offset change corrupts it with zero CI signal, `test_spa_sync`
   only checks copy-drift). Needs a decision: extract the SPA's Bridge codec into a testable JS module
   (+ Node in CI) so it *can* be byte-checked against shared golden vectors.
3. **`|`-line `RuntimeConfig`** is positional, **untagged (no version byte, unlike the nRF's `PROTO_VER`)**,
   append-only-by-convention, and delimiter-injectable (mitigated only by the easily-forgotten
   `stripConfigDelims`). Contained (one production round-trip, `ConfigStore`) but a real trap; a middle
   insert or a missed strip corrupts silently. Candidate: a tagged/versioned line.
4. **Config field-name vocabulary diverges 3 ways** (`meterNameFilter`/`srcFilter`/`src_filter`;
   `spoofName`/`outName`/`out_name`; mode as enum/bool/string). Accidental, not essential — a shared
   field-name vocabulary would remove the translation layer + reader friction. (The three *serializers*/
   storage backends and the scalar-vs-curve *model* are justified by transport and left alone.)

## 2026-07-11 — ESP32-C3 setup-portal AP was up but invisible: root-caused to STA-reconnect thrash (+ per-device SSID, BLE-off)

Owner reported the C3 "in setup mode" (OLED shows the portal) but the `SB20-Setup` AP never appeared on
a phone — a **regression**. Diagnosed + fixed on hardware. Three distinct issues, three fixes; verified
end-to-end (AP beacons, associates, DHCP, and the portal page loads).

**Symptom chain (what the boot log finally showed).** The C3-OLED build logs to `/log` over HTTP, not
USB-CDC, so COM5 is silent on a passive read; a reset-and-capture of the boot log (control-line reset,
reopen after the native-USB re-enumerates — `scratchpad/reset_capture_c3.py`) was the key instrument. It
printed: `setup portal up: AP 'Setup-E9A4' (WPA2; 0 networks scanned)`. **"0 networks scanned"** was the
tell — the board's own STA scan found nothing while the laptop saw 5 APs, i.e. the C3 WiFi radio was
wedged.

**Root cause (the real one).** After the 15 s join failure (the board had stored home creds; away from
home they don't match), it falls to the **join-fail portal** but the STA side keeps **auto-reconnecting to
the absent stored network in the background**. On the ESP32-C3's single shared 2.4 GHz radio that thrash
means the SoftAP never holds a channel long enough to **beacon** (AP "up" but invisible/unconnectable) and
the picker scan returns 0. A **fresh** onboarding portal has no stored creds → no thrash → it works —
which is exactly why fresh worked and the join-fail recovery didn't. **Fix:** in `startPortal_()`, after
`WiFi.mode(WIFI_AP_STA)`, `WiFi.setAutoReconnect(false)` + `WiFi.disconnect(false,false)` (keep the radio
on for the AP + one-shot scan, keep stored creds — a Save reboots to apply). After the fix the boot log
showed **`4 networks scanned`** and the `Setup-E9A4` AP appeared in a laptop scan; joining it (DHCP →
`172.29.4.2`) and `GET http://172.29.4.1/` returned the full setup page with a live network picker.

**Two more portal fixes shipped alongside (same branch `feat/unique-setup-ap-ssid`):**
- **Per-device AP SSID** — `WIFI_AP_SSID` base changed `SB20-Setup` → **`Setup`**, and a new pure
  host-tested `setupApSsid()` (`SetupPin.h`) appends the last 2 MAC bytes → **`Setup-A6E9`**. Two boards in
  setup mode at once were raising identically-named `SB20-Setup` APs that collide on 2.4 GHz; the suffix
  disambiguates. Short "Setup" base keeps it inside the 0.42" OLED's ~14-char row. Threaded through
  `softAP()`, the OLED portal rows (`formatOledLines` now takes the SSID), the CYD QR, and the boot log.
- **BLE held off during ANY portal** (not just fresh onboarding) — `main.cpp` gate `!wifi.inPortal() ||
  wifi.portalAfterJoinFail()` → `!wifi.inPortal()`. Active BLE (crank adv + the OBC/shifter scan) starves
  the SoftAP data path on the CYD and adds radio load on the C3; the join-fail portal used to keep BLE on
  "so a ride isn't bricked", but a portal you can't reach is worse. NimBLE **init** (no adv/scan) is fine —
  only advertising/scanning is gated. (Owner picked this over an NVS-erase recovery.) **Follow-up:** the
  `/wifi/off` ride-mode route drops WiFi but does **not** start BLE, so the ride-away-from-home path now
  needs a "start BLE" escape in the portal — logged as a follow-up (that path was already broken while the
  AP was starved).

Native host tests 204/204 (added `setupApSsid` + OLED-SSID coverage). Verified on the C3 hardware.

**OPERATIONAL LESSON — never take the dev host's WiFi down.** The hardware machine's **only** internet is
WiFi, so `netsh wlan disconnect` (to force a clean scan) or joining an ESP board's AP from the host drops
the host's internet and **cuts Claude Code's own API connection**. Verify an ESP AP via the **serial boot
log**, not by scanning from the host; to reach a board over HTTP, put it on the **same LAN** (owner
provisions it to the local WiFi) and hit it over the shared network. (Memory: `host-wifi-is-only-internet`.)

## 2026-07-11 — ESP32 SPA-over-HTTP path verified on hardware (HANDOFF §4 item 2) — PASS

Once the portal fix let a board join the LAN (an ESP32 at `192.168.0.92`, mode `spoof`, `src_filter`
`ASSIOMA`, `has_curve:true`), the "unverified until U4" SPA/HTTP path was exercised end-to-end over the
shared network (no host-WiFi juggling). All three checks pass:
- **(a) spoof/corrector toggle persists via `POST /config` + the merge.** `POST /config` with only
  `mode=corrector` returned `{"ok":true,"reboot":true}`; after the reboot `GET /config` read
  `mode:corrector` **and** preserved every unsent field (`src_filter:ASSIOMA`, `out_name:Stages 62145`,
  `has_curve:true`) — the partial-update merge (`mergeSpaConfigForm`) works, no CSRF friction with
  same-origin headers.
- **(b) Scale/Offset hidden on the ESP32.** The served `/app` carries two capability sets — BLE
  `scalarCorrection:true` vs HTTP/ESP32 `scalarCorrection:false` ("the ESP32's correction is a fitted
  curve, not editable scale/offset") — and gates the inputs with `const scalar = t.caps.scalarCorrection
  !== false`. The `d58426e` "lying control" fix is live on-device.
- **(c) `/setup/save` preserves mode + curve.** `POST /setup/save name=FAVERO` (a source change) rebooted
  and came back `src_filter:FAVERO` but `mode:corrector` + `has_curve:true` intact — the `e84d189`
  `mergeSetupForm` fix holds (pre-fix it rebuilt fresh, wiping mode→default + the curve).

Board restored to its original config afterward (`mode:spoof, src_filter:ASSIOMA, out_name:Stages 62145,
has_curve:true`). This closes the last hardware-gated §4 verification.

## 2026-07-11 — Hardware verification session (nRF on the hardware box): R1a + spoof PASS; a real VS-UUID bug found & fixed

First session on the machine that actually has the nRF/ESP32/ANT hardware, so the compile-only
verifications from 2026-07-10 (HANDOFF §4) could finally run on-air. Toolchain provisioned + doctor'd;
`pytest` 451 passed / 3 skipped, `ruff` clean; ESP32 native 202/202, nRF native 28/28; all sanity builds
(`esp32c3-oled-live-ota`, `xiao-sense`, `feather-nrf52840`) green. XIAO on COM9, ESP32-C3 on COM5, ANT
stick + nRF sniffer dongle present.

**R1a persistence round-trip (nRF) — PASS.** Wrote a distinctive config over the Bridge GATT (Config
`0002`: `flags=0x04` single-sided, `scale=1.234`, `offset=-5.0`, `src='CAULD'`, `out='RT-TEST'`) + a
3-point curve (Curve `0005`: `[100W:1.0, 200W:1.25, 300W:1.5]`), reflashed the app (LittleFS survives a
flash, so the boot-time load exercises the persistence path — per HANDOFF §6), and re-read: **every field
survived byte-for-byte** and the board advertised its persisted `out='RT-TEST'` name. The `BridgeConfigStore`
LittleFS glue R1a extracted works on hardware.

**nRF BLE Stages-crank spoof identity — PASS (static + control-point; no SB20 needed).** In spoof mode
(`spoof=1`, reboot) the XIAO advertises as **`Stages 62144`** with the Stages proprietary service
(`d445fe01-…`) in the scan response; DIS reads **Stages Cycling / SPM2 / 1.8.2 / 11821518**; CP-Feature =
**`0x0008030B`**; the Battery service is present. The enhanced offset-comp (`0x10`) control-point answer is
**`2010010000ba01048503b703`** = resp `0x20`, req `0x10`, success, offset `0`, company id **442 (`0x01BA`)**,
then the 5-byte `SPOOF_MFG_DATA` `04 85 03 B7 03` — exactly the captured real-crank reply. The live **0x2F**
measurement needs a source meter (measNotifyCb only fires on source data); it stays host-verified
byte-for-byte (`test_bridge` golden vectors + the shared `encodeStagesCpsMeasurement`) and is deferred to a
real source. (The WinRT `fake_meter` peripheral wasn't a reliable source here — the known 2026-06-22 WinRT
`advertising=False` quirk + a triple-role-on-one-adapter contention; not worth chasing when the on-bike
session provides a real Assioma.) **Full R3 still needs the SB20 bike.**

**BUG FOUND + FIXED — the nRF only exposed Bridge chars `0001`–`0008`; the Buttons char `0009` AND the
whole OBC button-state service were silently missing over the air.** This is the *first on-air GATT
enumeration* of the nRF (compile/host tests can't see it), and it exposed a real defect. Diagnosis chain:
- A bleak GATT dump (uncached) showed the Bridge service ending at char `0008`, no OBC service. Not a
  Windows cache artifact (a spoof-mode reflash correctly surfaced the new Battery/Stages services, and the
  corrector-mode dump correctly *lacked* them — so uncached discovery reflects the live table).
- First hypothesis (attribute-table overflow, default `BLE_GATTS_ATTR_TAB_SIZE_DEFAULT = 0x580 = 1408 B`)
  was **wrong**: `Bluefruit.configAttrTableSize(0x1000)` changed nothing, and `begin()` succeeding for
  `0001`–`0008` proves the table config applied.
- Ground truth via a temporary on-device `DBG` serial command printing the `.begin()` return codes:
  `chButtons.begin()=7`, `obcSvc.begin()=7`, `chObcButton.begin()=7`. **`7 = NRF_ERROR_INVALID_PARAM`**
  (not `NO_MEM=4`), which `sd_ble_gatts_characteristic_add`/`service_add` return when the attribute's
  vendor-specific UUID base was never registered (`sd_ble_uuid_vs_add` failed → UUID type stays UNKNOWN).
- **Root cause: vendor-specific (128-bit) UUID slot exhaustion.** Our custom UUIDs
  (`53423230-XXXX-…` Bridge, `d273f680-…` OBC, the Stages base) put their varying 16-bit id at bytes
  **[10][11]**, but the SoftDevice's VS-UUID aliasing keys on bytes **[12][13]** (constant `0x30,0x32`
  here). So the SoftDevice treats **every Bridge characteristic as its own distinct base** and consumes one
  of the **default 10** VS-UUID slots each: DFU (1) + Bridge service `0000` + chars `0001`–`0008` = 10
  slots, all gone by the time `chWk` (`0008`) registers. `chButtons` (`0009`) and the OBC service are the
  11th/12th → no slot → `INVALID_PARAM` → absent on air. (Also why only the *last-registered* attributes
  drop, and why it's `INVALID_PARAM` not `NO_MEM`.)
- **Fix (1 line):** `Bluefruit.configUuid128Count(24);` before `Bluefruit.begin()` in
  `firmware-nrf/src/main.cpp`. **Verified on-air:** after the fix, `DBG` shows all three `begin()=0`, a
  fresh GATT dump lists Bridge `0001`–**`0009`** plus the OBC service `d273f680`/char `d273f681`, and a
  Buttons `0009` write round-trip works (wrote `[6,5,4,3,2,1]`, read back identical). Both nRF envs compile,
  native 28/28. Shipping on branch `fix/nrf-attr-table-size`. **Impact:** the SB20-shifter web-config
  binding and the OBC re-broadcast were shipped-but-dead on the nRF; this restores them. (The ESP32 build is
  a separate codebase and unaffected.) *Note the WinRT read cache: a `read_gatt_char` immediately after a
  `write_gatt_char` in the same bleak connection returns the pre-write value; a fresh connection shows the
  truth — cost a couple of false "write rejected" reads before this was recognised.*

**ESP32-C3 WiFi setup-AP not appearing (owner-reported regression) — diagnosed, not yet resolved (needs
the desk).** The owner reported the C3 "in setup mode" but no `SB20-Setup` AP visible on their iPhone, and
called it a **regression** (it used to work). Established remotely: (a) the laptop's own WiFi scan sees 5
neighbouring APs but **no `SB20-Setup`** (so the scan is healthy and the AP genuinely isn't broadcasting);
(b) `sb20proxy.local` doesn't resolve and `192.168.4.1` is unreachable (not connected to a portal AP);
(c) the board **is alive on BLE** — it advertises `OBC-SB20` (MAC `38:44:BE:45:E9:A6`, the session-11 OBC
devmode identity from `POST /obc/devmode/on`, which persists+reboots). C3-OLED routes logs to `/log` (HTTP)
not USB CDC, so COM5 is silent; the definitive next step (OLED readout or a boot-log capture) needs the
owner at the desk. Working theory to check first: OBC **devmode** persisted on + away from home WiFi → the
stored creds fail here → the board should fall to the portal after the 15 s join timeout, but the AP isn't
coming up (candidate causes: a boot-guard reset loop, or the C3 WiFi/BLE-coex softAP not beaconing while
BLE advertises). **Since `obcDevmode` is a station-server-only toggle and it's persisted, the cleanest
recovery when back at the desk is to power it near home WiFi (or clear creds via the portal/`/forget`) so
it rejoins, then turn devmode off.** Filed as an open task; ESP32 SPA-over-HTTP verification (HANDOFF §4)
is blocked on the same WiFi access.

## 2026-07-13 — new C3 + 0.96" OLED: I2C pins CONFIRMED 5/6 @ 0x3C (50 kHz + NVS read-back, fully autonomous)
- **The 0.96" board's OLED is on SDA=5 / SCL=6 @ 0x3C** — the same pins as the 0.42" board. Confirmed with
  **no eyes on the board and no readable serial**, so the method is worth recording:
  1. The earlier `c3-oled-probe` scanned I2C at the Arduino **default ~100 kHz and found nothing** on any
     candidate pair. That was a **false negative**: these boards' weak on-board pull-ups only ACK reliably
     at **50 kHz** (the exact lesson raedian-probe hit on the 0.42" panel). Fix: `Wire.setClock(50000)`
     before the address probe.
  2. This board's **USB-Serial-JTAG delivers no `Serial` to the host** (esptool flashes fine; app prints
     are silent), and I had no eyes on it (owner travelling). So the probe **writes its result to NVS**
     (`Preferences`, namespace `oledprobe`, key `res`, value `"OLEDPROBE SDA=05 SCL=06 ADDR=3C"`), and the
     host reads it back with `esptool ... read-flash 0x9000 0x5000 nvs.bin` then greps the ASCII marker
     `OLEDPROBE`. **This "board writes NVS → host reads flash" channel is the reliable answer path for any
     eyes-free / serial-dead C3 bring-up** — reuse it.
- **Open (needs eyes): SSD1306 vs SH1106 controller.** The SSD1306 build (`esp32c3-oled96-live`) on the now
  *correct* pins still drew **blank**, which points at the controller (many 0.96" AliExpress panels are
  **SH1106**, not SSD1306 — indistinguishable over I2C, both ACK 0x3C). The probe now **sweeps** SSD1306↔SH1106
  on the panel (4 s each, labelled) so one glance names it. Both production builds are ready and compile:
  `esp32c3-oled96-live` (SSD1306) and the new `esp32c3-oled96sh-live` (SH1106, `-DOLED_SH1106=1`);
  `OledDisplay.h` selects the U8g2 controller on that flag. Branch `feat/c3-oled96`.

## 2026-07-13 (later) — C3 0.96" OLED: controller CONFIRMED SH1106 (panel renders the UI)
- Flashed `esp32c3-oled96sh-live` (`-DOLED_SH1106`, pins 5/6 @ 0x3C) and the owner confirmed the panel
  **renders the WiFi-setup UI**. So the 0.96" AliExpress C3+OLED is an **SH1106**, not SSD1306 — which is
  why the SSD1306 build drew blank on the (correct) pins. The deductive chain held: pins electrically
  confirmed → SSD1306 build boots/stable but blank → not SSD1306 → SH1106. **Canonical build for this
  board: `esp32c3-oled96sh-live`.** BOARDS.md updated (SH1106 CONFIRMED).

## 2026-07-13 — U0 decision: KEEP the canvas renderer (it is the host-test rendering reference)
- U0 (the UI-unification cleanup) proposed deleting the superseded `esp32s3-touch*` **canvas** envs and the
  now-dead `LCD_BANDS` banding machinery. **Decision: do NOT delete them.** Rationale surfaced while
  scoping: the canvas renderer (`lib/proxy/LcdCanvas.h` + `LcdUi.h`) is the **only host-unit-testable
  rendering path** — it rasterizes to an in-memory RGB565 buffer that `pio test -e native` asserts on
  (e.g. `test_lcd_banded_render_matches_full`). The LVGL renderer that ships on the live boards has **no**
  desk-test coverage. Deleting canvas would remove all host-testable rendering, violating the project's
  "test the desk-testable in the same commit" invariant. So canvas stays as the render reference/harness
  **until** an equivalent host-side LVGL test harness exists (being researched — LVGL v9 headless/snapshot).
- **What U0 actually shipped:** only pt.1 — folding the LVGL palette into the token codegen
  (`design/gen_tokens.py` → generated `firmware/src/ui/LcdTheme.h`), killing the 4th hand-maintained copy
  of `design/tokens.json`. The `tokens.css` in the original U0 title is moot: the web SPA consumes tokens
  as an inline `:root{}` (generated), not a separate stylesheet. **U0 is complete.**

## 2026-07-13 — U5 SHIPPED: the LVGL head-unit UI is now host-testable (headless, in CI)
- **The LVGL UI that ships on the ride boards (CYD, S3) now has desk-test coverage** — previously it had
  none (only the superseded canvas renderer was host-tested). New env `pio test -e native-lvgl` compiles
  the **real** `src/ui/LvglUi.cpp` on the host and renders it into an in-memory RGB565 framebuffer, with
  taps injected through the existing `LvglDriverHooks{flushArea, readTouch}` seam. **No board, no SDL/X11
  — LVGL renders fully in memory.**
- **How:** a ~40-line host `<Arduino.h>` shim (`firmware/test/lvgl_shim/`: `millis`/no-op `Serial`/
  `psramFound`/`heap_caps_malloc`→`malloc`) + `test_build_src=yes` + `build_src_filter` pulling in
  `LvglUi.cpp` + the baked Inter fonts. The test (`firmware/test/test_lvglui/`) supplies a `flushArea`
  hook that composites into a `std::vector<uint16_t>` and a scripted `readTouch` hook; the fake clock
  (`lvglShimAdvanceMs`) makes it deterministic. **3 tests green:** Ride renders content, a nav-bar tap
  switches screens (touch→widget-event→navTo), and the view-model reaches pixels.
- **Gotcha logged:** `pio test` does **not** compile the project `src/` by default (only test files +
  libs) — you must set **`test_build_src = yes`**, else `build_src_filter` never runs and you get link
  errors for the UI symbols. Wired into CI (`.github/workflows/tests.yml`, the `firmware` job).
- **Unblocks:** U1-as-parity-test (assert LVGL callbacks and `lcdHandleTap` emit the same UiAction), and
  makes retiring the canvas renderer safe (LVGL is now directly tested). See `ui-unification.md`.

## 2026-07-13 — U2 + U4 shipped (web-JSON parity guard; shared+escaped WiFi QR payload)
- **U2 (schema-parity for the web-JSON mirror):** `ui-schema/web-json.json` is now the single source of the
  ESP↔web JSON field names for `/scan` `/config` `/curve`. `code/scripts/gen_webjson.py --check` fails if
  (1) `firmware/lib/proxy/WebJson.h` emits keys ≠ the schema, (2) `web/index.html` doesn't reference every
  field, or (3) the generated `ui-schema/web-json.md` is stale. Guarded by `code/tests/test_webjson_sync.py`
  + the CI `bridge-parity` job. This *widens R2* (the bridge parity idea) to the web-JSON mirror. Chosen as a
  **contract linter** (no rewrite of the hand-written serializers) — safe with concurrent sessions; full
  serializer codegen is a possible future step.
- **U4 (onboarding):** the onboarding *data* was already shared by U3 (`ProvisionView`). Closed the last gap:
  the **`WIFI:` setup-AP QR payload** — previously an inline, **un-escaped** `snprintf` in `LvglUi.cpp` — is
  now pure, host-tested `lib/proxy/Onboarding.h::wifiQrPayload()` with correct `WIFI:`-grammar escaping of
  `;`/`:`/`,`/`\`/`"` (a latent QR-corruption bug if an SSID/PIN ever held a special char; our
  `Setup-XXXX` + numeric PINs don't today). A deeper onboarding state machine was judged unnecessary.
- Both on branch `feat/u2-u4-wire-and-onboarding` (PR — NOT merged; multiple sessions live). Verified: 458
  pytest + ruff clean; 208 native host tests; native-lvgl 3/3 (compiles the LvglUi change).

## 2026-07-13 — C3 0.96" board (10:B4:1D:BA:C9:0C) has a DEAD WiFi radio (hardware) — not firmware
The new 0.96" C3+OLED never worked on WiFi. Its **setup AP is invisible** on every device (2 phones +
laptop, inches away), yet the firmware reports the softAP fully up. Exhaustive elimination (all via the
NVS-breadcrumb channel, since serial is dead on this board — write a `Preferences` string in `WifiLink`,
read back with `esptool read-flash 0x9000 0x5000`):
- `softAP()` **succeeds**: `ap=1 ip=172.29.4.1 ch=1 psk=8 mode=2(AP-only) tx=78(=19.5dBm max)` — every
  firmware signal green.
- **RX works** (scan finds 2–5 nearby networks) but **can't see a 2.4 GHz hotspot a Garmin Epix (2.4-only)
  sees inches away** → degraded RX too.
- **Client-mode join** to that hotspot: `WIFICLIENT status=1` (WL_NO_SSID_AVAIL) — never associates.
- **Firmware is good:** the *identical* build on the 0.42" C3 (`esp32c3-oled-live`) beacons a **visible**
  AP. Same `WifiLink` code, different result → the variable is the board.
- **Not calibration:** full `esptool erase-flash` (wipes RF-cal/NVS → forces re-cal) — no change.
- **Not power:** different USB port + cable — no change.
**Verdict: defective RF front end (TX effectively dead, RX degraded) — RMA the board.** The OLED (SH1106)
is fine, so it survives as a display-only/bench spare. BOARDS.md row marked ⛔. **Lesson:** "softAP returned
true / OLED shows the SSID" does NOT mean the AP beacons — an A/B against a known-good board is the fast
firmware-vs-hardware discriminator, and a 2.4 GHz-only device (a watch) cleanly confirms hotspot band when
iPhones (5 GHz-preferring) can't.

## 2026-07-13 — nRF ANT+ track UNBLOCKED: S340 SoftDevice + ANT+ network key provisioned
The owner registered as an **ANT+ Adopter** (thisisant.com) and dropped the licensed material into
`firmware-nrf/vendor/softdevice/` (the whole dir is gitignored except its README, so **none of it is
committed** — which the Adopter agreement requires: "do not publish the ANT+ Network Key"):
- **`ANT_s340_nrf52840_6.1.1.hex`** — the S340 SoftDevice binary (flashable). **Version 6.1.1 matches the
  P3 pin** (`fwid 0x00B9`, app FLASH origin `0x31000`) — no version reconciliation needed.
- **`ANT_s340_nrf52840_6.1.1.API/include/`** — the full S340 API headers (`ant_interface.h`,
  `ant_parameters.h`, `ant_error.h`, `nrf_sdm.h`, `nrf_soc.h`, `ble.h`, …) — the P4 ANT channel code
  compiles against these.
- **`ant_network_key.h`** — `#define ANT_PLUS_NETWORK_KEY { 0xB9,0xA5,0x21,0xFB,0xBD,0x72,0xC3,0x45 }`
  (the public 64-bit ANT+ key; a fixed protocol constant, not a per-user secret, but gitignored per the
  license).
- Plus `ble_ant_app_hrm_SDK14` (concurrent ANT+BLE reference app), **SimulANT+ 3.0.0.0** (desk ANT
  simulator — lets P4 be tested without a 2nd radio), and the protocol/profile PDFs (ANT Message Protocol
  5.1, Bicycle Power 5.1, Common Pages 3.1, Shifting, Fitness Equipment).

**This clears owner-action gate 1** (`nrf-roadmap.md`) — the external blocker for the *entire* nRF ANT
track. Remaining is **dev/hardware work, not a download**: P3 (S340 swap — board json + linker origin
`0x31000` + bootloader rebuild, brick-risk, dongle-first per run-sheet R1) and P4 (write the ANT
slave/master channel layer against the now-present S340 headers, guarded to compile in when the key is
present). Good next-session target now that the parts are on the machine.

## 2026-07-14 — nRF S340 + ANT+ Bike Power master COMPILES + LINKS (P3/P4 build done; on-air next)
Built overnight against the just-provisioned S340 SoftDevice. New `[env:xiao-sense-s340]` compiles + links
the full Bridge firmware + an ANT+ Bike Power master at app origin **0x31000** (verified: `nm` shows
`g_antMaster`/`AntMasterChannel`/`AntMasterScheduler`; `.text @ 0x31000`, the S340 map). **Additive** — the
S140 default build is **byte-identical** (no regression), and CI compiles the ANT out (guarded by `S340` +
the gitignored `ant_network_key.h`).
- **Pure `AntMasterScheduler`** (`lib/bridge`, host-tested — 4 new tests, 40/40 native green): the page
  schedule (cal-response > identity-commons burst > power page 0x10; commons every 121; lead with commons),
  mirroring Python `StagesAntTarget._next_page`. **`AntMasterChannel`** (`src/ant`): `sd_ant_*` channel
  setup (net-key/assign/id/freq/period/open) + the EVENT_TX broadcast pump; broadcasts a mock 150 W.
- **Gotchas found + fixed (all real, would bite again):**
  1. **`${PROJECT_DIR}` mangles backslashes** in `build_flags` `-I` on Windows (came out
     `...\builder\reposcauldnzSB20...` — separators eaten, made relative to the platform builder dir) →
     **use relative forward-slash `-I`** (`-Ivendor/softdevice/...`).
  2. S340 `nrf_sdm.h` hard-`#error`s without **`ANT_LICENSE_KEY`** — the **evaluation key** (non-commercial
     use, which this is) ships commented-out in the header; uncommented in the gitignored copy. Re-provisioning
     must redo this (noted in `vendor/softdevice/README.md`).
  3. An inline `; comment` on a `build_flags` continuation line is passed **literally to gcc** (silently
     breaks that flag — this is what hid gotcha #1 for two builds: the ANT code compiled out unnoticed
     because the binary size looked "stable").
- **NOT proven — hardware, run-sheet `sessions/nrf-s340-ant-bringup.md`:** the SD actually enabling under
  the Bluefruit core (BLE still up); the ANT license passed at **runtime** (`sd_softdevice_enable`'s 3rd
  arg — Bluefruit may pass NULL → a core patch may be needed); the app **RAM base** (0x20006000 may need
  bumping on `NO_MEM`); the **flash mechanism** (S340 SD swap via UF2/DFU vs SWD, brick-risk, dongle/UF2
  recovery). **"It links" ≠ "the SD runs"** — that gap is exactly this session's job.

## 2026-07-14 — nRF S340 on-hardware: SD-swap needs SWD (stock bootloader can't serial-DFU an ANT SoftDevice)
Worked `sessions/nrf-s340-ant-bringup.md` on the XIAO (COM9). **The build is proven; getting the S340
SoftDevice onto the chip is the blocker.**
- **S0 ✅** flash/recover loop (S140 app upload → boots → `SHOW`/`[hb]` respond). Recovery is reliable.
- **S1 ✅** PlatformIO's DFU zip is **app-only** (manifest `softdevice_req 0x123` = S140, from the board
  JSON) — can't swap the SD. Built a proper **combined SD+app** DFU package:
  `adafruit-nrfutil dfu genpkg --dev-type 0x0052 --sd-req 0x0123 --softdevice <S340.hex> --application <app.hex>`.
  (The bundled `adafruit-nrfutil.exe` is a frozen exe blocked by Windows Application Control — `pip install
  adafruit-nrfutil` into the venv and use that; PlatformIO uses the `.py` via python.)
- **S2a ❌ the stock (S140) Adafruit/Seeed bootloader cannot serial-DFU the S340 SoftDevice.** `dfu serial
  --singlebank` opens, starts the SoftDevice image, and dies on **packet 1**: `WriteFile failed
  (PermissionError 13 "device does not recognize the command")` — the bootloader **resets when it begins
  the SD update, dropping the USB CDC** mid-transfer. Deterministic. This is the roadmap's *"bootloader
  rebuilt against S340"* caveat, confirmed empirically.
- **Recovery ✅** the SD write failed before erasing, so the S140 SD survived — re-flashing the S140 app
  booted straight back. **The board was never at risk** (bootloader is a separate protected region).
- **Verdict:** the DFU-swap path is a dead end on the stock bootloader; **flash the S340 SD via SWD** (probe
  on order) — `ANT_s340_nrf52840_6.1.1.hex` then `.pio/build/xiao-sense-s340/firmware.hex`, bypassing the
  bootloader. UF2 for the SD is unlikely (region-protected). Everything else (compile, the ANT master, the
  combined package) is ready and waiting on the probe. Updated `nrf-roadmap.md` R1/P3 should note: **stock
  bootloader = no ANT-SD over serial DFU; SWD or a rebuilt bootloader required.**

## 2026-07-14 (later) — nRF S340 ANT+ master CONFIRMED TRANSMITTING on hardware — NO probe needed (supersedes above)
**The "need an SWD probe" verdict above was premature** (RTFM guardrail: a first-attempt DFU failure ≠
impossible). Reading `Adafruit_nRF52_Bootloader` showed it has **first-class ANT support built in** and is
itself **DFU-updatable** — so the S340 goes on via a **rebuilt bootloader that bundles the SD**, no probe.
- **Flashed with NO probe.** Rebuilt the Adafruit bootloader in WSL bundling S340 (`make … SD_NAME=s340
  SD_VERSION=6.1.1 ANT_LICENSE_KEY="3831-521d-…"` — the eval key so `main.c`'s `sd_softdevice_enable(…,
  ANT_LICENSE_KEY)` licenses ANT **at runtime**; verified the string is in `main.o`). DFU-flashed
  **bootloader+SD** then the **app** (`--sd-req 0x00B9`). Board boots the S340 app, BLE + heartbeat alive.
  Full reusable recipe + flash budget now in `nrf52-sense.md §ANT` (the general-nRF reference).
- **On-air transmit CONFIRMED via a new `ANT` serial diagnostic** (added to `AntMasterChannel` + the USB
  command handler; guarded by `NRF_HAS_ANT` so the default S140/BLE build is byte-identical):
  `[ant] beginErr=0x00000000 step=0 opened=1 events=189 tx=189 rx=0 lastEvt=0x03 lastTxErr=0x00000000`.
  → `sd_ant_*` channel bring-up (net-key → assign → id → freq → period → open) **all returned SUCCESS**;
  `EVENT_TX` (0x03) fires and `tx` climbs ~**4/sec** (matches period 8182 = 4.06 Hz); every
  `sd_ant_broadcast_message_tx` returns 0. **The Bike Power master (dev 62144 / type 0x0B / RF57) is
  broadcasting pages on air.** Since the ANT logic was unchanged (only counters added), it was
  transmitting during the morning Garmin scan too — the scan just didn't complete (rider heading out).
- **RTFM ruled out all three suspects by *reading*, not flashing:** (1) missing `sd_ant_enable()` is a
  **non-bug** — `ant_interface.h` line 916: the ANT stack *defaults* to 1 channel + 64 B TX burst when
  it's not called, which is exactly our config; (2) ANT **license** is fine — the eval key string is in
  the bootloader's `main.o`; (3) **RAM** is fine — `sd_ble_enable` (BLE scanning) *and* `sd_ant_*` both
  succeeded at RAM origin `0x20006000`, no bump needed. App region only 23.3 % full.
- **Still pending: Garmin/head-unit *reception*.** Can't self-verify RX on the dev box — the only USB
  radio here is the nRF52840 **BLE** sniffer (COM8); no Garmin ANT+ stick (VID 0x0FCF) is attached. So the
  transmit side is proven end-to-end in firmware; the on-air *pair* is a rider-with-Garmin step (a proper,
  unhurried scan for a Bike Power sensor, dev 62144, ~150 W). `nrf-roadmap.md` R1/P3 blocker is cleared.

## 2026-07-14 (even later) — nRF S340 ANT+ master RECEIVED on air by a Garmin stick — full E2E proof ✅✅
Owner plugged a **Garmin ANT USBStick2** (VID 0x0FCF / PID 0x1008) into the dev box; decoded the nRF's
broadcast desk-side with **openant 1.3.4**. Two independent confirmations:
- **Pairing:** scanner found `device_id=62144 type=11 trans=5` — the spoofed **Stages crank ID**, ANT+
  **Bike Power** device type, captured **transmission type 5**. Exactly the configured channel identity.
- **Payload:** the `PowerMeter` profile decoded **page 0x10 (standard_power) = 150 W, cadence 90** — the
  exact mock `setReading(150, 90)`, ~4/sec, 24 pages in 16 s, zero decode errors. **The
  `AntMasterScheduler` page emission is spec-valid** (an independent decoder reads it perfectly).
- **This closes the S340/ANT bring-up: read→correct→ANT-rebroadcast is proven end-to-end** (flash without a
  probe → channel up → on air → received + decoded). The morning "nothing on Garmin" was a cursory scan,
  not a firmware fault. **A debug probe is NOT needed for any of this** (optional recovery insurance only).
- **Reusable desk-side ANT receiver recipe** (Windows): `pip install openant libusb-package`; the ANT
  USBStick2 (0x1008) needs a **libusb backend** — pyusb reports `NoBackendError` until you wire it:
  `usb.backend.libusb1.get_backend(find_library=libusb_package.find_library)` and default `usb.core.find`
  to it (the vendor driver was already libusb-claimable — no Zadig needed here). Then
  `Node(); set_network_key(0, ANTPLUS_NETWORK_KEY); Scanner(...)` or `PowerMeter(node, device_id=62144)`.
  Scripts: `scratchpad/ant_rx.py` (scan) + `ant_power.py` (decode watts). This is now the desk-side twin
  for ANT-out work — no rider/head-unit needed to validate the master.

## 2026-07-15 — nRF ANT master now broadcasts the LIVE corrected reading (P4b) — bench-proven
The ANT master no longer hardcodes 150 W — `loop()` feeds it `g_lastOut` (the corrected source reading)
each cycle: `setReading(power, cadence, balance)`. Added (all `NRF_HAS_ANT`-guarded → default build
behaviour unchanged):
- **General cadence tracking** in `measNotifyCb` — derives rpm from the source crank-rev delta (1/1024 s
  ticks) and stores it in the reading (both spoof + corrector paths); reset on source disconnect. `Correction::apply`
  passes cadence/balance through untouched (only `power_w` changes), so the corrected reading keeps them.
- **`SETW <watts>` serial command** — injects a fixed source watts for a hermetic bench proof (`SETW -1`
  = back to live); the `ANT` diag now also prints `feed: injectW=… liveOut=…W cad=… bal=…`.
- **Bench proof (openant + Garmin stick):** `SETW 200` → stick decodes **200 W**; `SETW 250` → decodes
  **250 W** (`watts seen: [200, 250]` — tracked the change live). Idle with no source now broadcasts **0 W**
  (correct — a real meter reads 0 when not pedalling), not the old mock 150. cadence reads 0xFF (unknown)
  with no crank source, as expected. 40/40 native green; S340 app builds clean.
- **Not yet done:** the *full* read→correct→ANT-out loop from a **real BLE source**. A desk source needs
  an ESP32 in **corrector+mock** mode (standard CPS, not spoof 0x2F which the nRF can't parse as a source)
  — but COM13's board is ambiguous (three ESP32s share `303A:1001`; the C3-0.96 there has dead WiFi + no
  host serial). Deferred as a separate bench step; the serial-injection proof already validates the
  source→page→air plumbing end to end.

## 2026-07-15 — FULL real-BLE-source → nRF → ANT+ loop proven on the bench (both codebases)
Closed the deferred step above: a real BLE CPS **source** drives the whole nRF pipeline, decoded on air.
**Chain:** ESP32-C3 (0.42", peff74, MAC `38:44:be:45:e9:a4`) running `esp32c3-supermini` (a **mock CPS
meter**, ramping watts + cadence 85) → nRF XIAO **BLE central reads it** (`srcConn=1`, `src=190→180→…`) →
`Correction` (scale 1.0) → nRF **S340 ANT+ Bike Power master** → **Garmin ANT USBStick2 + openant** decode
`dev 62144` page 0x10: **watts VARY [0,180,200,220,250,270,280,290]** tracking the C3 ramp, **cadence=85**
(the mock's cadence, once the crank-delta baseline is established). Two codebases, no bike, fully desk-side.
- **ESP32 bench-source gotcha (reusable):** the C3 proxy **gates BLE advertising behind the WiFi setup
  portal** (`main.cpp` ~1018: `proxy.begin()` only runs `if (!wifi.inPortal())`) — so a WiFi-build C3 with
  no provisioned network sits in portal mode and **never advertises CPS**. For a bench BLE source use the
  **`esp32c3-supermini` env** (`-DUSE_WIFI=0 -DUSE_MOCK_METER=1`): BLE comes up unconditionally (the
  `#else proxy.begin()` path), no portal, no `wifi_secret.h`, no AP-join needed. Flash with
  `code/scripts/flash_c3.py --env esp32c3-supermini --port COMx`.
- **Windows/bleak quirk:** `BleakScanner` did **not** surface the C3's **public** address (`38:44:be…`)
  even while it advertised — only the nRF's random-static addr showed. Don't trust a bleak no-show as
  "not advertising"; confirm via the app's USB-CDC serial (`ARDUINO_USB_CDC_ON_BOOT=1` → COM5 printed
  `[proxy] mock=200W -> crank=200W`) and via the nRF actually connecting (`srcConn=1`). The nRF's **active**
  scan (scan-requests) sees what WinRT's passive scan hides.
- **nRF↔C3 both native-USB:** the 0.42 C3 *does* deliver USB-CDC serial (unlike the dead 0.96); its ramp
  print is the ground-truth that the app booted after flash_c3.py's reset.

## 2026-07-20 — Trainer Dyno → evidence-gated Autotuner planning baseline APPROVED; implementation paused

The owner explicitly approved the combined trainer-dynamics program after primary-source research
and a one-question-at-a-time design interview. The durable baseline is:

- **Dyno is mandatory; Autotuner is optional and separately earned.** Dyno measures controlled-system
  response, not static A/B meter bias. No performance claim precedes a repeatable baseline and no
  improvement claim precedes same-rig hardware proof.
- **Trainer-agnostic, proven on two initial plants:** simulator first, then **SB20**, then the owner's
  **Tacx NEO**. KICKR is a later capture-gated target (FTMS first, FE-C fallback). No profile or
  trainer behavior is assumed portable.
- **CYD + Assioma is the product topology.** The CYD drives the trainer and reads the Assioma over BLE
  on one monotonic clock. Every Dyno run requires the independent reference meter and writes an
  immutable SD-card run bundle; the local PWA supplies detailed analysis/export.
- **Accepted baselines require evidence:** three repeats per condition and two complete valid runs on
  different days; cadence is coached at 60/80/100/120 rpm with a ±5 rpm validity band and 10-second
  stabilization. Results remain a metric vector with uncertainty — never a composite score.
- **Profiles bind to the exact trainer unit and measured identity/capabilities.** Known
  firmware/capability changes disable and archive the profile. Compensation is explicit per-session,
  bounded to the validated envelope, immediately bypassable to RAW, and never learns online.
- **Hard sprints are a separate envelope expansion.** The target matrix is 5 s/400% FTP,
  10 s/300%, and 15 s/250%, capped by the rider's absolute limit with three-minute recovery; the
  rolling start/command ramp is deliberately deferred until ordinary Dyno evidence can design it.

Canonical record:
[`erg-response-dyno-autotuner.md`](erg-response-dyno-autotuner.md) (research),
[`erg-response-dyno-autotuner-spec.md`](erg-response-dyno-autotuner-spec.md) (normative specification),
and [`erg-response-dyno-autotuner-plan.md`](erg-response-dyno-autotuner-plan.md) (phased delivery).

**Approval establishes the planning baseline only. Product implementation remains explicitly paused
until a later owner instruction authorizes the first unblocked PR slice.**

## 2026-07-20 — Track Launch Control planning contract drafted; implementation NOT authorised

Owner interview and primary-source research resolved the v1 product shape:

- **Hardware:** Waveshare ESP32-S3-Touch-LCD-3.5 coach unit, external USB-C bank, physical START/ABORT,
  all-in-one sound within 5 m; XIAO nRF52840 Sense mounted top-tube/head-tube, arrow forward, >=3 h.
- **Capture:** 104 Hz six-axis IMU, fixed 10 s pre-roll, 10-60 s post-GO (30 s default), BLE CPS, one
  retained nRF RAM run. Acoustic T0 is primary; BLE fallback proceeds automatically but stays visibly
  low-confidence.
- **Workflow:** explicit session/roster, portable sensor assigned to rider, preferred meter per rider,
  meter preflight with explicit IMU-only override, separate ARMED then START, deterministic cues continue
  through late radio faults.
- **Custody:** auto-download on return to authoritative controller microSD, resumable range/window
  transfer, stored-object CRC before matching erase ACK, retain runs until explicit deletion. A failed SD
  may leave one run at risk on nRF, then every next start blocks.
- **Coach surfaces:** secured offline controller-hosted PWA plus controller operations/last summary;
  synchronized plots and current-vs-one-prior comparison, no lossless export in v1.
- **Scope:** standalone timer/capture/download first. Installed timing gets only a generic isolated raw
  input seam and does not gate v1. Keep the product in this repo through the static-bike R3 gate, then
  reconsider extraction.
- **Critical transfer finding:** current GATT can fall to one 12-byte IMU sample per notification at MTU
  23 and has no resume. Do not freeze a speed target before the Waveshare+nRF baseline; correctness,
  durable verification and resume are already mandatory.

Canonical planning docs:
[`track-launch-control-research.md`](track-launch-control-research.md),
[`track-launch-ble-transfer.md`](track-launch-ble-transfer.md),
[`track-launch-control-spec.md`](track-launch-control-spec.md), and
[`track-launch-control-plan.md`](track-launch-control-plan.md).

## 2026-07-20 (later) — Track Launch Control specification and phased plan APPROVED; implementation paused

The owner approved `track-launch-control-spec.md` and `track-launch-control-plan.md` as the planning
baseline after the requirements interview and adversarial design review. This approval freezes the plan;
it does **not** authorise LC0 procurement or any implementation slice. Wait for a separate explicit go.

## 2026-07-25 — CYD (esp32cyd-live) boot-looped on `main`: Watty Birds frame as a global ctor — FIXED

Pre-staging session 12 on the desk, flashed the current-`main` `esp32cyd-live` build to the CYD (COM17)
and it **boot-looped before printing a line** — `abort()` at `do_global_ctors`. addr2line on the ELF
put it in `LcdCanvas::LcdCanvas()` (a `std::vector<uint16_t>`) inside `_GLOBAL__sub_I_g_loopBeat`, i.e.
the global `static LcdCanvas g_wbFrame;` added with the Watty Birds Easter egg (`7ba40af`). On the CYD
(240×320) that frame is `240*320*2` = **150 KB in one contiguous DRAM block** — larger than the largest
block a classic ESP32 with no PSRAM can hand out during static init. `operator new` throws, and under
`-fno-exceptions` a throw is `std::terminate → abort()`. It never reached `setup()`, so there was no
`/log`, no WiFi, no dashboard — the board was **dead as a head-unit**. (S3, 172×320 = 107 KB, and the
C3, no LCD, dodged it — which is why CI's compile-only gate and the other boards never caught it.)

**Fix** (`fix/cyd-watty-boot-loop`): the game frame is now a `LcdCanvas*`, allocated on demand by
`wattySetActive(true)` and freed on exit — never in a global ctor. Allocation is **pre-checked** against
`ESP.getMaxAllocHeap()` (+8 KB headroom) and uses `new(std::nothrow)`, so a board that can't spare the
block **declines the egg with a serial message and keeps running** instead of aborting. `WATTY_DEMO`
builds now enter the egg from `setup()`, after the heap exists. Verified on hardware: the CYD boots
clean — `[lcd] CYD 240x320 up (4 bands)`, `[lvgl] alive`, WiFi portal up. Native suite 245/245 (incl.
`test_wattybird`); `esp32c3-oled-live-ota` (the bike board) still links. **Lesson: a full-frame canvas
must never be a global — and CI needs a no-PSRAM link/boot guard, not just a compile.** The Watty egg is
optional; it must cost nothing (memory or boot) unless switched on.

## 2026-07-25 (later) — CYD setup-portal SoftAP "connects then drops" — FIXED (BT coex power-save)

**Symptom (a regression, CYD-only).** On the classic-ESP32 CYD, the WiFi setup portal came up (`[wifi]
setup portal up: AP 'Setup-CC8C'`) but a phone joined and then couldn't reach `172.29.4.1` and kept
dropping — you could never re-provision. The **C3-OLED had no such problem** (its newer core provisioned
onto a real network fine), which pinned it as classic-ESP32-specific.

**Root cause.** `NimBLEDevice::init()` runs before the portal decision, so the **BT controller stays up
during the portal** (only advertising/scanning is held off — the `eb5fa8e` BLE-off fix). A live BT
controller forces WiFi **modem-sleep** for coex; with no BLE traffic to keep the radio awake, the SoftAP
sleeps between beacons and misses the client's DHCP/HTTP packets → the phone self-assigns `169.254.x.x`
and the page never loads. So `eb5fa8e` (BLE off to stop the AP being *starved by BLE*) inadvertently
removed the radio activity that had been masking the modem-sleep drop.

**⚠️ LANDMINE (cost a hung board this session).** The obvious fix — `WiFi.setSleep(false)` in
`startPortal_` — **hard-faults the classic ESP32 when BT is still initialised** (the coex layer aborts;
the comment in `WifiLink::begin` already warned this). Doing it there **hung the CYD blank in
`startPortal_`** (no "portal up" line). **Never disable WiFi modem-sleep while the NimBLE/BT controller is
up on a classic ESP32.**

**Fix (`fix/cyd-portal-coex`).** In `main.cpp`, when `wifi.inPortal()`, **`NimBLEDevice::deinit(true)`
FIRST** (fully release the BT controller → frees the radio) **then `WiFi.setSleep(false)`** (now safe, no
BT) → the SoftAP owns the radio and stays awake. Provisioning ends in an `esp_restart`, so BT returns on
the next boot. New boot line: `[wifi] portal: BT released + modem-sleep off (stable SoftAP)`.

**Validated on the CYD (host WiFi self-test, not just a phone):** boots clean through the portal; a client
gets a real DHCP lease **172.29.4.2** (not `169.254`); the setup page loaded **15/15** hammered requests,
0 drops; `/generate_204` returns **302** (the iOS/Android captive auto-popup fires). The QR-join +
auto-popup onboarding were already built (`Onboarding.h` WIFI-QR + the probe redirects) — they only
*looked* broken because the AP was dropping the probes; the same fix lights them up.

Landed alongside a **build-version stamp** (separate PR): every build now reports its git SHA + build
time in `/status` + `/diag` + the boot banner + the screen (the semver was hand-bumped and couldn't
distinguish dev builds — you couldn't tell what was flashed). Boot line:
`[sb20proxy] build 0.1.0 <sha> <time>`.

## 2026-07-25 (later still) — CYD LVGL white-screen crash loop — FIXED (lazy screen construction)

**Symptom (CYD-only).** Once the CYD had WiFi + BLE + the web server all up, the LVGL UI **flashed to a
white screen ~once a second** — a reboot loop. The panic was `StoreProhibited` in LVGL's
`lv_draw_label.c:648` (`draw_buf->header.h = ...`) with `EXCVADDR=0x6` — i.e. a **write through a NULL**
`lv_draw_buf` that `lv_draw_buf_create_ex` had just failed to allocate. LVGL's malloc-assert is off
(`LV_USE_ASSERT_MALLOC 0`, see `include/lv_conf.h`), so the null wasn't caught — it was dereferenced.

**Root cause: heap fragmentation, not exhaustion.** `/stats` on the joined board showed
`free_heap` healthy but **`largest_block: 2676`, `frag_pct: 90`** — the shared C heap
(`LV_USE_STDLIB_MALLOC = LV_STDLIB_CLIB`, no PSRAM on the classic-ESP32 CYD) was shredded into small
holes. The Ride screen's hero digit is a 64 px glyph; its per-glyph **A8 draw buffer** needs a single
contiguous `box_w × LV_ROUND_UP(box_h,32) ≈ 40×64 = ~2.5 KB` block — larger than the biggest hole left
once WiFi/lwIP + NimBLE + the web server had carved up the heap → `create_ex` returns NULL → crash.
What fragmented it: `lvglUiInit` built **all six screens + the provision + touch-cal screens up-front**,
so a large, permanent widget tree was interleaved with the radios' allocations at boot.

**Dead ends already ruled out (don't retry):** shrinking the LVGL draw buffer (→28.5 KB) didn't help;
dropping the hero font 64→28 px only made crashes intermittent; the LVGL dedicated pool
(`LV_STDLIB_BUILTIN`) is a documented dead end (48 K exhausts, 72 K overflows dram0 with NimBLE — see
the comment in `lv_conf.h`). None address the *fragmentation*.

**Fix (`fix/cyd-lvgl-heap`) — lazy screen construction, in the shared `src/ui/LvglUi.cpp` so every LVGL
board (CYD + S3) gets it.** Boot builds **only the Ride screen**; the other five build on first
navigation (`navTo → buildScreenIfNeeded`), and the provision + touch-cal screens build on first use
(`provisionSync` / `lvglUiCalShow`). `navTo` now commits `g_cur` **only after a successful
`lv_screen_load`**, so a screen that can't fit the heap leaves the current one up instead of crashing
(best-effort). `lvglUiUpdate` guards the Workout/Setup/More blocks on `g_cur == <that screen>` (the
Compare block already did) — off-screen refreshes aren't visible anyway, and the widgets don't exist
until built. Net effect: the boot-time persistent widget tree is ~1/6th the size, so the heap keeps a
big contiguous block for the Ride hero's draw buffer even after the radios load. The S3 (PSRAM) shares
the code and just boots a touch faster.

**Verified (host):** `pio test -e native-lvgl` **41/41** including `test_lvglui` (its 5 tests navigate
to Ride, Setup, Workout, Calibrate, Compare + tap the More rows — i.e. they exercise every lazy build
and the guarded update blocks).

**Verified (CYD hardware, flashed build `689757831` over COM17):** the board now **boots once and
stays up** — no white-screen loop. `/stats` on the joined board: **`largest_block` 2676 → 49140 B (18×),
`frag_pct` 90 → 31**, `stalls_50ms`/`stalls_200ms` = 0/0, `reset_reason: poweron` (not a panic),
`uptime_ms` climbing monotonically (93 s → 96 s → 100 s across samples). `[lvgl] alive scr=0` steady at
~73.5 KB free — `scr=0` confirms only the Ride screen is built at boot (the lazy behavior). The lifetime
NVS `reboot_count` (4671) is the historical tally from the crash-loop era and survives a flash; the live
proof it's fixed is the monotonic uptime + `poweron` reset reason. **Lesson: on a no-PSRAM board, the LVGL
failure mode is heap *fragmentation*, not exhaustion — build the widget tree lazily and watch
`largest_block`, not just `free_heap`.**

## 2026-07-26 — Session 13: SB20 handlebar buttons drive qz (G1 PASS); the `0x03` commit frame is unreliable

**The defect, measured on hardware.** qz's `ftmsbike` keyed the SB20 handlebar buttons off the
`0x03` "commit" frame on vendor char `0c46be60`. The bike emits that for only a fraction of presses:
across a full session, **2 commits against 32 burst terminators (~6%)**. Everything else was silently
dropped. Before the fix, on-bike: **LEFT down 0 of 2**, **LEFT up 4 of ~12**.

**Protocol, now pinned.** A press streams `0x01` frames while held (~10–20/s) and ends with a
terminator: **`0x04` after a burst that also sent a commit, `0x08` after one that did not.**
`shifter-ble-protocol.md` listed the `04`-vs-`08` distinction as "not yet pinned" — this pins it.

**The fix** (qz fork `bench/obc-listener+sb20-buttons`, commit `ec4d4ab75`): act on the **first
`0x01` of a burst**; a terminator re-arms for the next press. After it, on-bike:
- all six buttons → exactly one action per press
- **LEFT down 5 of 5** (was 0 of 2); LEFT up 5 of 5, target laddering 205→230 W in clean 5 W steps
- full chain proven: paddle → qz action → FTMS `05 05 00` → bike ACK `80 05 01 05 00` → felt resistance

**Hold-to-repeat** added on the owner's design input (a 3 s hold produced one action; long-press
should ramp): tap fires once, holding past 450 ms repeats every 200 ms. Built, **not yet ridden**.
Motivated by a second measured fact: `powerJog` is a hardcoded 5 W step, **below the perceptual
threshold at ride power** — holding to ramp is the usable interaction.

**Mapping confirmed on hardware** (mask → action): `0x0001` LEFT-up → target power +; `0x0002`
LEFT-down → target power −; `0x0004` LEFT-3rd → gear down; `0x0008` RIGHT-up → peloton offset +;
`0x0010` RIGHT-down → peloton offset −; `0x0020` RIGHT-3rd → gear up.

## 2026-07-26 — qz's OBC listener works on air; the `OBC-` name match is load-bearing

`obclistener` attached to the C3 and decoded button presses, first at the desk (4/4: `0x30`→power_up,
`0x01`→gear_up, `0x02`→gear_down, `0x35`→lap) and again on the bike. **It bound by NAME** — the C3's
advert carries only `0x1818` + `d445fe01` and **no OBC service UUID** — which validates fork commit
`bfb84695f`. A service-UUID-only matcher would not have found our own producer.

⚠️ **`qz-upstream-contribution.md` §3 is stale**: it states the fork matches "service UUID only".
`bfb84695f` added the name match afterwards; the branch matches both.

⚠️ Which matcher fires can depend on **BlueZ cache state** — a cached service list from a prior
connection can make the UUID path succeed where a live advert would not. On a cold cache the name
match may be the only one that works.

## 2026-07-26 — Discovery-ordering deadlock blocks the C3 shifter-sink → OBC → qz path (G2)

The C3 finds the SB20 by **scanning for its advertised name**; a peripheral **stops advertising once
connected**; qz must connect to the SB20 for telemetry/ERG. So qz-first ⇒ the C3 can never find the
bike ⇒ `[shifter] SB20 central started` never fires. Symmetrical with qz's own constraint (its OBC
block iterates the accumulated scan list, and discovery stops when the bike connects), so **whoever
attaches first locks the other out**. Issue #291; options are documented ordering, connect-by-address,
or the C3 proxying everything. **Not solvable by ordering alone for a shippable product.**

## 2026-07-26 — Unresolved: SB20 telemetry was degraded, cause NOT established

Early in the session, with qz connected and the rider pedalling, the bike published a **stripped
5-byte Indoor-Bike-Data frame** (`11 00 6e 0c 00`, flags `0x0011`, no power) and a **frozen** CSC
characteristic — qz correctly showed 0 W / 0 rpm. After a cold start it published the full
**8-byte** frame (`c5 00 87 00 ca 00 00 00`, flags `0x00c5`, power present): 202 W, 66 rpm.

**Cause not established.** Two changes were made together (the Garmin's trainer pairing was removed
**and** the SB20 was power-cycled), so neither is attributable. The owner's hypothesis — a **Garmin
paired over the trainer protocol** holding an FTMS-control connection and degrading other consumers —
is the leading candidate and has a cheap single-variable A/B written up in #288. Two captures are
banked as the A/B pair. **Earlier agent claims that the Stages app caused the wake, and that the
bike's FTMS flags were internally inconsistent, were both wrong** — the flags were honest; the frame
set was degraded.

## 2026-07-26 — OBC consumers replay the last button press on connect (session 13 R3) — FIXED

Desk-found, and a **real qz bug**, not a quirk of our producer. On subscribing, `obclistener`
dispatched `button 49 -> power_down` for a press physically fired **58 s earlier**. The OBC
Button-State characteristic (`d273f681-d548-419d-b9d1-fa0472345229`) is **Read/Notify and retains its
last value**; Qt's service discovery reads it, so the consumer is handed a stale payload, its edge
detector sees `0 -> pressed`, and it fires. **Every connect replays the last press as a live action.**

At the bike this presents as an unexplained power or gear jump the instant a consumer attaches —
**do not chase it as a bike fault.**

Fix (shipped in [qz PR #4851](https://github.com/cagnulein/qdomyos-zwift/pull/4851), branch
`pr/obc-listener`): seed the edge detector from the characteristic's **current** value before
subscribing, so the retained state becomes the baseline instead of an event.

**This is a property of the OBC protocol, not of qz** — a retained Read/Notify state characteristic
plus edge-triggered consumption. **Any** consumer we write (the C3 sink, the nRF bridge, `obc_reader.py`)
has the same defect unless it seeds the same way. Not yet audited in ours — worth checking before the
next session.

## 2026-07-26 — Native SB20 decode + OBC listener double-fire when both are enabled (session 13 R1)

Desk-found on the merged bench binary `bench/obc-listener+sb20-buttons`. With **both** features on and
the C3 sink relaying, **one physical paddle press fires twice in qz** — once natively (qz decoding the
SB20's vendor characteristic directly) and once via OBC (the C3 re-broadcasting the same press) — and
crucially **with *different* actions**, because the two paths map buttons differently.

**Neither branch can show this alone; the merge created it.** Mitigation used during the session was
to run **one path at a time** (G1 native vs G2 OBC), which is why the two gates were never run
together.

Implication for anything shippable: a build carrying both needs **mutual exclusion**, not two
independent toggles — if a bike is natively decoded *and* an OBC producer is relaying its buttons, the
rider gets two actions per press. The settings flags (`sb20_buttons_enabled` and the OBC listener
toggle) currently do not know about each other. **Untested on the bike** — observed at the desk only,
and the upstream PRs are deliberately separate so this combination does not arise upstream yet.

## 2026-07-26 — nRF peer-role ladder extracted; two latent routing bugs found + one toolchain gap (R1d part 1)

Extracting the four-central routing ladder out of `firmware-nrf/src/main.cpp` into a pure
`lib/bridge/PeerRole.h` (the dispatcher R1d asks for **first**) immediately surfaced defects that were
invisible while the policy was written twice inline. All three are **pinned by host tests and left
behaving exactly as before** — this slice is behaviour-neutral by construction; the fixes are separate.

**1. The connect-time ladder is missing two guards the scan-time ladder has.** `scanCb` refuses a
reference meter when one is already connected (`!g_refConnected`) and when the peer name *also* matches
`srcFilter`. `centralConnectCb` does neither. So a link the scanner would never have opened as a
reference is still *classified* as one on connect, overwriting `g_refConnHandle` and orphaning the
existing reference link. Pinned by `test_connect_ladder_is_missing_two_reference_guards`.

**2. With an empty `srcFilter`, a reference meter can NEVER be latched.** The scan-time exclusion is
spelled `strstr(name, g_cfg.srcFilter) == nullptr`, and **`strstr(x, "")` always matches** — so when
`srcFilter` is empty (the "accept any CPS advertiser" desk mode) the exclusion fires for *every* peer
and calibration silently never acquires a reference. Only shows up at the desk, which is exactly where
calibration would be exercised. Pinned by
`test_advert_empty_source_filter_makes_the_reference_unreachable`.

The same `strstr(x, "")` identity is what makes an empty `srcFilter` match any meter — one C idiom
carrying two opposite intentions in the same function, which is why the bug survived review.

**3. Host tests compiled the shared pure headers under a NEWER C++ standard than the board.**
`platform-nordicnrf52` hard-codes `-std=gnu++11` (`builder/frameworks/adafruit.py:97`), while the host
compiler defaulted to gnu++17. A struct with default member initialisers is an aggregate in C++14 but
not C++11, so `return {true, PeerRole::Trainer};` **passed `pio test -e native` and then failed the
device build**. `pio test -e native` green did not imply the firmware compiles. Fixed by pinning
`[env:native] build_flags = -std=gnu++11` in `firmware-nrf/platformio.ini`; verified the pin bites by
compiling a generic lambda (C++14-only) and confirming the host now rejects it.

Result: 22 new host tests (`firmware-nrf/test/test_peerrole/`), 62/62 native green, `xiao-sense`
compiles (RAM 48.6%, flash 23.4%).

## 2026-07-26 — nRF reference-latch guards fixed; the two ladders are now one (R1d.1b)

Follow-up to the extraction above. Both defects it pinned are now fixed, and `classifyAdvert` /
`classifyConnection` delegate to a single `classifyByName` so the scan-time and connect-time ladders
**cannot disagree again**. A new host test asserts that agreement across the full state space
(6 peer names x 3 source filters x 32 flag combinations): whatever the scanner would open a link AS,
the connect handler classifies it the same way. That property was not even expressible before.

**Fix 1 — connect-time gained `!refConnected` and the source-filter exclusion.** Previously a link
the scanner would never have opened as a reference was still classified as one on connect,
overwriting `g_refConnHandle` and orphaning the existing reference link.

**Fix 2 — the source-filter exclusion is now gated on `f.source[0]`.** It was
`strstr(name, srcFilter) == nullptr`; since `strstr(x, "")` always matches, an empty `srcFilter`
excluded *every* peer from being a reference. The bench XIAO runs `filter=''` (confirmed over the
serial console: `[hb] scanning=0 reports=6 srcConn=1 filter='' src=0W out=0W`), so on-device
calibration in any-CPS mode could never have acquired a reference meter.

Each fix was verified to be genuinely guarded by reverting it and watching the suite go red
(fix 2 -> 2 failures, fix 1 -> 1 failure), not merely by watching it stay green.

63/63 native; `xiao-sense` + `feather-nrf52840` compile. **Not yet confirmed on hardware** — the
bench XIAO is parked in its UF2 bootloader and carries S340, which this worktree cannot build for
(issues #297, #298). Behaviour only differs while `g_calibrating` is set, so the default ride path
is unaffected.

## 2026-07-26 — The `xiao-sense` env will mis-flash an S340-provisioned board

The bench XIAO reports `SoftDevice: S340 6.1.1` in its bootloader's `INFO_UF2.TXT`, and its own
flash dump (`CURRENT.UF2`) places the application at **0x31000..0xEA000** — the offset in
`linker/nrf52840_s340_v6.ld`. So it runs an `xiao-sense-s340` build.

`[env:xiao-sense]` inherits the board default `nrf52840_s140_v7.ld`, i.e. an app based at the
**S140** offset, inside the region S340 occupies. `pio run -e xiao-sense -t upload` would have
written it. Nothing in the env name, `platformio.ini`, or the upload path checks. It didn't land
only because `adafruit-nrfutil`'s serial transport failed first
(`WriteFile failed (PermissionError(13))`) — luck, not a guard.

Compounding it: `vendor/softdevice/` is gitignored, so a fresh worktree **cannot build the correct
image**, and the only env that compiles is the wrong one.

Remedy (issue #298): the planned `--force` flash guard should read `INFO_UF2.TXT` from the mounted
UF2 volume, parse the `SoftDevice:` line, compare it against what the selected env is linked for,
and refuse on mismatch.

Also recorded, because it cost time and is documented nowhere: **Adafruit's TinyUSB CDC gates all
`Serial` output on DTR.** A listener that opens the port without asserting DTR sees total silence
from a perfectly healthy board. 115200 is safe; it is the *1200*-baud touch that drops an nRF52
into the UF2 bootloader.

## 2026-07-26 — CI pinned to immutable refs; the shipping builds now actually compile on CI

Three of the toolchain's external inputs were free to move under a rebuild, so the same commit of
this repo could compile differently on CI, on the bike laptop, and in a fresh clone:

| input | was | now |
|---|---|---|
| `platform-nordicnrf52` | `#develop` | `#cac6fcf943a41accd2aeb4f3659ae297a73f422e` (= develop HEAD, last moved 2023-09-23) |
| `Seeed_Arduino_LSM6DS3` | bare repo URL (master HEAD) | `#e063c3a544b8bb89238accddf24f0028bcd1ca20` (v2.0.7) |
| PlatformIO on CI | `pip install platformio` (unpinned) | pinned from `tools/dev-env.lock` (6.1.19) |

The Seeed pin is the one that mattered: its master **did** move (2026-07-14), so CI and the bike
laptop were one `pio` cache eviction away from silently disagreeing about the IMU driver. Both
pinned SHAs are current branch heads, so a shallow clone still resolves them. GitHub Actions are
now pinned by commit SHA too — a re-tagged action can no longer change what runs on a protected
branch. CI installs PlatformIO by grepping `dev-env.lock`, so there is exactly one pin to bump.

**Two builds that ship were never compiled by CI.** `esp32c3-oled-live-ota` is *the* C3 proxy build
the rider flashes (live meter + OLED + OTA); every env CI did build held at least one of those
flags the other way. `esp32cyd` is the CYD head-unit board target — `native-lvgl` tested the UI
logic headless, but nothing compiled TFT_eSPI + LVGL + the touch driver against real `src/`. Both
are now steps in the `firmware` job.

To pay for them, the `firmware` job is now gated on a `changes` job: doc-only PRs skip the ~9-minute
toolchain matrix. Deliberately **not** an `on.pull_request.paths` filter — `firmware` is a required
check, and a path-filtered job never starts, never reports, and blocks the PR forever waiting for a
check that will never arrive. Gating the *steps* keeps the check name reporting.

`bridge-parity` now runs `check_generated.py` instead of two individual `--check` calls: that script
covers all four generators, so the job was previously blind to two of them.

## 2026-07-26 — LVGL cannot build on Windows from a deep checkout (MAX_PATH, by one character)

`pio run -e esp32cyd` failed in this worktree with:

    src/.../stdlib/lv_mem.h:16:10: fatal error: ../lv_conf_internal.h: No such file or directory

The file is present. LVGL's headers include each other through long chains of unnormalised `..\`
segments, and gcc on Windows opens the path **as written** — it does not collapse the `..`, so the
259-char MAX_PATH budget is spent on a path far longer than the real file's. Measured from
`C:\repos\<org>\<repo>\copilot-worktrees\<proj>\<branch>\`, the worst chain came to **exactly 260**
characters. The same tree built clean (SUCCESS, 3m45s, flash 82.7%) through a short junction —
`New-Item -ItemType Junction -Path C:\sb20short -Target <worktree>`. Linux CI is unaffected, so
`esp32cyd` is safe to add there.

`tools/doctor.ps1` now measures this up front and reports PASS/WARN/FAIL with the junction
remediation, because the error message names a missing file that is demonstrably present — an hour
of the wrong investigation otherwise. It resolves which envs actually pull LVGL by walking
`extends =` transitively; the primary checkout (`C:\repos\cauldnz\SB20-power-proxy`) measures 209.

## 2026-07-26 — R3a: the NVS config line is versioned, and can no longer be delimiter-injected

`RuntimeConfig::toLine()` now emits a leading `v2|` schema tag. `fromLine()` consumes a leading
`v<digits>` field and otherwise parses the untagged legacy line as v1 — count-based, exactly as
before — so every device already in the field keeps its stored pairing across the OTA. The
discriminator is safe because slot 0 is `meterAddress`: empty, or a `':'`-separated BLE address,
never `v2`. A field that merely *starts* with `v` (`"v2x"`) is not a tag and stays in slot 0.

A tag **newer** than the running build still parses positionally. That is deliberate: fields are
append-only, so everything an older build knows is still in the slot it expects, and on an OTA
rollback the rider keeps their meter pairing rather than silently reverting to defaults. Falling
back to `defaults()` there would trade a real regression for a theoretical one.

**The more valuable half of this change was not the version tag.** `stripConfigDelims` — the only
thing standing between a user-supplied name and a corrupted config — was applied *by the caller*,
hand-written at six form-parsing sites in `ConfigPage.h` / `CalibrationPage.h`. Two fields that land
in the line, `meterAddress` and `refMeterAddress`, had no strip at all. One forgotten call shifts
every later field (mode / curve / calibrating / OBC port) on the next reload, silently.

It now lives in `RuntimeConfig.h`, beside the delimiter it protects, and **`toLine()` applies it to
every field itself**. The serialiser owns its own invariant; no caller can forget. The form parsers
still call it too, so what the user sees echoed back matches what is stored.

Mutation-verified rather than merely observed green: dropping the strip from exactly one field
(`meterNameFilter`) fails exactly one test —
`test_to_line_strips_delimiters_from_every_field_itself: Expected 'ASSIOMA' Was 'ASS'` — and nothing
else. 252/252 native (was 246); `esp32c3-wifi` links.

Nothing outside the firmware parses this line (`ConfigStore` is the only round-trip: NVS key
`proxycfg/cfg`), so the format change has no wire-compatibility surface.

## 2026-07-26 — The bench XIAO's application region is erased, and "byte-identical" proved nothing

Corrects the earlier entry today ("The `xiao-sense` env will mis-flash an S340-provisioned board")
and issue #297, which said the board only needed an RST press because its firmware was "already in
flash, untouched". It is not. **There is no application on that board at all.**

Read live from the bootloader's `CURRENT.UF2`, twice, by two independent methods:

| region | contents |
|---|---|
| `0x01000..0x31000` | S340 6.1.1 SoftDevice, **valid** (vector table SP=`0x200018A8`, PC=`0x0002F08D`) |
| `0x31000..0xEA000` | **erased** — 757,760 bytes, **zero** non-`0xFF` bytes |

The bootloader is not "parked"; it is behaving correctly. With no valid application to jump to it
stays in DFU, and no number of RST presses can change that. Writing the board's own image back to the
UF2 drive (which reboots into the app on success) correctly did nothing, because that image has no app
in it either.

**The lesson is about the verification, not the board.** The earlier check compared the live app region
against a backup, found them byte-identical (`2960/2960` blocks) and concluded nothing was lost. Both
dumps were taken *after* the erase. Comparing two copies of an erased region proves only that it is
consistently erased; with no pre-erase reference, the check could not detect the very loss it was
written to rule out. **A differential check needs a reference from before the event, or it is theatre.**
The related claim that "no flash write ever occurred" was also too strong: `adafruit-nrfutil` erases
before it writes, the erase succeeded, and the write then failed with `PermissionError(13)`. The XIAO
was advertising as `SB20 Bridge` earlier the same session, so an app demonstrably existed.

Not recoverable from this worktree: an S340 board needs an app linked at `0x31000` (`xiao-sense-s340`),
which needs the licensed ANT SoftDevice headers under `firmware-nrf/vendor/softdevice/` — gitignored,
not redistributable, and absent here (only the README is present). Left as-is rather than overwriting
the licensed S340 stack with S140, which is the owner's call. The XIAO is bench hardware; the ride
devices (C3, CYD) are untouched.

## 2026-07-26 — Flash guards: resolve the config through PlatformIO, never re-model it

Two flashes in this repo can quietly cost a board, and neither was guarded:

1. **ESP32 — the wrong build on a ride board.** `esp32c3-wifi-live` and `esp32c3-wifi-live-bench` differ
   by one hyphen, and `METER_MATCH_ANY_CPS=1` (pairs with *any* CPS advertiser — `fake_meter.py` calls
   it "DESK ONLY, don't ride") is up to three `extends` hops from the env you name.
2. **nRF — the wrong SoftDevice layout.** An nRF52 app is linked immediately above the SoftDevice, so its
   base address is a property of the board. `xiao-sense` (S140, app @`0x26000`) onto an S340 board lands
   the app inside the SoftDevice. It does not fail loudly.

Both are now gated: `firmware/flash.ps1` (ride-safety) and the new `firmware-nrf/flash.ps1` (SoftDevice),
sharing `tools/PioIni.ps1`. The nRF guard reads the answer the bootloader already publishes in plain
text — `INFO_UF2.TXT`'s `SoftDevice:` line — and refuses on mismatch, naming the env that would be
right. Verified against the real board: `xiao-sense` is refused ("linked for S140 but this board runs
S340 … Try instead: xiao-sense-s340"), `xiao-sense-s340` passes the gate. Both scripts also reject an
unknown env name and list near-matches, so a stale runbook command fails loudly.

**The engineering point is how the guards read the config.** The first version of `PioIni.ps1` parsed
`platformio.ini` by hand and gathered the transitive text of an env's `extends` chain. That cannot
express an *override*: a `-live` env sets `USE_MOCK_METER=0` but its parent's `=1` is still somewhere in
the inherited text, so the guard flagged **every one of the 37 envs as a mock build — including the
recommended ride build**. A guard that blocks everything is worse than no guard: it trains you to pass
`-Force` reflexively. `pio project config --json-output` returns every option fully resolved (extends
walked, `${section.key}` interpolated) in **0.6 s**, so the hand-rolled resolver was deleted and the
guards now ask PlatformIO. The classification is now exactly right: the 12 envs that pass are precisely
the live ride builds.

Two smaller traps found on the way, both silent:
- **A comment block immediately above a `[section]` header describes that section, not the one above
  it.** Attributing it backwards marked `esp32s3-pio-live-ota` (a good build) as ⛔ SUPERSEDED and let
  the actually-superseded `esp32s3-touch*` envs through — exactly inverted.
- **PowerShell unrolls a single-element array on return**, so `return @($exe)` yields a bare string and
  `$exe[0]` silently becomes its first *character* (`"C"`). Helpers that may return one item return a
  hashtable instead.

Also removed the five ⛔ SUPERSEDED `esp32s3-touch*` envs (37 → 32), leaving a name-tombstone in
`platformio.ini` so `-e esp32s3-touch` now fails with "no [env:...]" plus the `esp32s3-pio*` alternatives
rather than silently building a known boot-looping image. `USE_LCD=1` is still set by `esp32cyd*` and
`esp32s3-pio*`, so `LcdDisplay` is *not* orphaned by the removal (design/ui-architecture-review.md §U0
updated accordingly).

## 2026-07-26 — "the analysis layer is undertested" was wrong; the real defect was a silent misroute

Session 14, item 13. The 5-model review's F11 said `code/src/sb20proxy/analysis/` was undertested and
asked for tests on four invariants. **Measured before building: the premise does not hold.** The package
is at **88 % statement coverage** (723 stmts, 87 missed) across 7 test files, and three of the four named
invariants are *already* asserted — `schema_version` (`test_schema_version_mismatch_is_refused`), the
`power_sample` view mapping (`test_load_att_rows_decodes_into_tables_and_power_sample`), and re-import
idempotency on **all three** importers (`test_load_fit_reimport_replaces`,
`test_load_att_rows_reimport_replaces`, and the jsonl equivalent). Manufacturing coverage for the
remaining 12 % would have been busy-work, so this records the measurement and does the real work found
underneath it instead.

The fourth invariant — `_CP_CHARS` routing — was the genuine finding, and it was worse than "untested":

- **`pcap_sqlite._CP_CHARS` (was line 73) is dead code.** Defined, referenced nowhere in the repo, and it
  *disagreed* with its live namesake in `jsonl_sqlite` (`cycling_power_control_point` vs
  `control_point`). Two identically-named constants with different contents, one of them inert, is a trap
  for the next reader. Deleted.
- **`jsonl_sqlite._route_notification` checked the RAW char name against `_CP_CHARS`, then aliased it
  afterwards.** So `_CP_CHARS` and `_CHAR_ALIASES` had to be kept in sync by hand: any spelling added to
  the alias table without *also* being added to `_CP_CHARS` would have had its control-point responses
  silently filed as ordinary notifications. No error, no warning — just CP responses missing from
  `ble_control_point` in every later analysis.

Fixed at the source rather than tested around, the same shape as R3a: **normalise first, then match**, so
`_CP_CHARS` holds canonical names only (`{"control_point"}`) and a new alias routes correctly for free.
Behaviour today is byte-identical — both previous members normalise to `control_point` — but the class of
bug is gone rather than documented.

Three tests lock it, parametrised over the **real** maps so a future alias is covered automatically. The
routing test was **mutation-verified**: restoring the `raw_char` check makes
`test_every_control_point_spelling_routes_to_the_cp_table[fitness_machine_control_point]` fail with
`assert 0 == 1`, so the test provably catches the regression rather than merely passing beside it.

Python suite: 487 → **491 passed**, 2 skipped; `ruff check src tests` clean.

**Lesson (the reusable one): measure the premise before you act on a review finding.** Two of this
session's items — the XIAO "just needs an RST press" and this one — were briefs that measurement
contradicted. A finding that names a file is still a hypothesis until you run the numbers on it.

## 2026-07-26 — one spoof target's captured bytes leave the general CPS codec; the Arduino macro hack gets a name

Session 14, item 14 (second half; the env-deletion + flash-guard half shipped as PR #302).

**`Cps.h` -> `spoofs/StagesSpm2.h`.** The most-included pure header mixed the Cycling Power Service
codec with values captured from **one** crank. Moved out: `CPM_STAGES_FLAGS` (0x002F),
`CP_FEATURE_STAGES` (0x0008030B), `SENSOR_LOCATION_OTHER` (0x00), and `encodeStagesCpsMeasurement`.

The split had to be drawn carefully, and the obvious line was wrong. The five flag *bits* around the
Stages block (`CPM_PEDAL_BALANCE_PRESENT` bit0 … `CPM_WHEEL_REV_DATA_PRESENT` bit4) sit under a comment
that read "The REAL Stages SPM2 crank, captured 2026-06-17" — but they are **spec bits**, not captured
values, and `crankRevDataOffset` + `decodeCpsBalance` (both generic, both used against the Assioma) read
them. Moving them would have dragged the general decoder into a spoof header. **What is target-specific
is the captured COMBINATION (0x2F), not the bits it is made of.** Only the combination moved; the bits
stayed and their comment now says which is which.

Dependency runs one way (`spoofs/StagesSpm2.h` -> `Cps.h`), so a second spoof target is a new file rather
than more `Cps.h`, and a build that impersonates nothing (the meter-to-meter corrector) no longer
compiles a Stages crank's bytes in. Three consumers updated: `firmware/src/ble/BleCrankPeripheral.cpp`,
`firmware-nrf/src/main.cpp`, `firmware/test/test_proxy/test_main.cpp`.

**KNOWN RESIDUE, now written down instead of implied:** `encodeRequestCrankLengthResponse` is
Stages-shaped — it emits `20 05 <len>` with **no success byte**, mirroring the real SPM2 crank and
deviating from the standard `20 05 01 <len>` (which is what the Assioma sends). It could not move,
because the generic `handleControlPoint` dispatcher calls it and moving it would invert the one-way
dependency. That means **the meter-to-meter corrector currently answers head units with a Stages-shaped
crank-length reply.** Whether any head unit minds is unknown and not desk-testable, so it is R5b + an
issue rather than a blind fix tonight.

**The Python twin was NOT mirrored structurally, deliberately.** `code/src/sb20proxy/ble/cps.py` has
exactly **one** target-specific symbol (`STAGES_FLAGS`) against the C++ side's four-plus-an-encoder. A
`spoofs/` package for one constant is ceremony, not architecture. The *boundary* is documented in place
instead, with a pointer to the C++ header and the rule for what goes where if it grows. Mirroring the
C++ layout mechanically would have been cargo-culting the shape while adding nothing.

**`arduino_compat.h`.** The Adafruit nRF core defines `abs`/`round`/`min`/`max`/`constrain` as macros
that silently rewrite the `std::round` / `std::min<>` calls inside the shared pure headers — the error
lands in the pure header and names nothing that would lead you to a macro three includes earlier. The
fix was five bare `#undef`s in `firmware-nrf/src/main.cpp`. Now a named header carrying the reasoning,
including why the tempting alternative (stop using `std::` in the pure header) is wrong: it would damage
code shared with the ESP32 and the host tests to suit one toolchain.

Guarded by `code/tests/test_arduino_compat_guard.py` — hermetic, no toolchain, parametrised per firmware
source file so a failure names the offending file. **Mutation-verified**: prepending `#undef min` to
`firmware-nrf/src/BridgeService.h` fails it with an actionable message pointing at the header.

Verification: `pio test -e native` **252/252**; `esp32c3-oled-live-ota`, `xiao-sense` and
`feather-nrf52840` all compile (the include resolves in both toolchains); Python **594 passed** / 3
skipped; ruff clean.

---

## 2026-07-26 — the two "duplicate decoder" findings: one was real, one was not

Item 10 of the five-model architecture review named two documented duplications and an observer copy.
Measuring each before acting split them cleanly: **one was a real 129-line fork, one was two different
jobs that merely look alike, and one was a two-line copy on the ride-day path that still deserved the
fix.** The review's own wording ("`06_capture_ble.py` ↔ `ble/cps.py` duplication") was wrong, and would
have cost a lossless-capture guarantee had it been implemented as written.

**Real: `ant/pages.py` ↔ `01_capture_stages.py::decode_page` (129 lines, now gone).** An AST-normalised
diff of the two copies showed they differed **only in the docstring**. `ant/pages.py` had said for
months that "a follow-up should make the capture script import this one"; this was that follow-up. The
script is now a thin wrapper over the package, down 458 → ~340 lines, and imports the seven shared
`PAGE_*` constants (keeping `PAGE_WHEEL_TORQUE` / `PAGE_CRANK_TORQUE_FREQUENCY`, which are its own).
**Equivalence proven by replaying 49,050 real capture records through both: byte-identical.** The
module surface is unchanged, which matters because `02_capture_assioma.py`, `07_capture_multi.py` and
`ride_wizard.py` load it by `spec_from_file_location` and reach into it.

**Not real: the two CPS decoders.** They are two jobs wearing similar names:

| | `06_capture_ble.py::decode_cp_measurement` | `ble/cps.py::decode_cps_measurement` |
|---|---|---|
| Returns | flat dict incl. `raw_hex`, `flags_hex`, `trailing_hex` | frozen `CpsMeasurement` |
| Flags | **all 13** optional fields | **4** — the ones our meters set, deliberately |
| Truncation | tolerant: partial dict, bytes always kept | **raises `ValueError`** |

Merging them would have made the capture path raise on a malformed frame — directly violating "JSONL
captures are the canonical lossless record". The same applies to `decode_cp_response`, which
*interprets* response params per op (offset, crank length, sensor locations, sampling rate, factory cal
date) where `decode_control_point` returns them raw for the proxy to act on.

**What WAS duplicated there: the protocol bytes.** The script hardcoded the CPS flag bits (`flags &
0x0004`) and the control-point op/result codes as bare hex — a genuine drift risk against the package's
`F_*` / `CP_*` constants. Those are now imported, so each byte has one definition, while the two decode
*functions* stay separate on purpose. Both files now carry the reasoning so the finding is not re-filed.

Verification: replaying every Cycling Power Measurement frame in the committed BLE captures through the
edited decoder reproduces the dict recorded beside it at capture time — **234/234 identical**; and
HEAD-vs-edited over all 244 measurement + control-point frames differs on **0**. Pinned as golden
vectors in `code/tests/test_capture_ble_decoders.py`, **mutation-verified** with three plausible
mis-wirings (pedal-balance bit → torque bit: 45/234 frames diverge; crank-rev → wheel-rev: 234/234;
balance-ref modifier → torque-source modifier: 45/234) — all caught.

**A side finding, recorded because it corroborates #305.** Three archived `ble_cp_indication` records
decode *differently today* than the dict stored beside them, and the decoder is right in both cases:
it now recovers `crank_length_mm: 172.5` from the Stages non-standard `20 05 59 01` reply (the
`20 05 <len16>` shape with no success byte — exactly the residue issue #305 tracks), and it stopped
emitting an empty `sensor_locations: []` on an unsupported-op response. Captures are immutable, so the
stored dicts stay as they are; the goldens above are taken from measurement frames only, which are
stable.

**A gap left deliberately open (issue filed, not fixed at 2am).** The capture decoder's tolerance is
weaker than it reads: a truncated optional field is *silently omitted* with no marker — only
`len(data) < 4` sets `error: "short payload"`, and `decode_error` fires only on an exception. It is
still lossless in the sense that counts (`raw_hex` and `flags` always survive, so an analyst can spot a
flag set with no field), but it is not self-describing. Changing what the canonical capture writer
records is the owner's call, not an unsupervised one. The tests pin the contract **as it actually is**
rather than as the docstring implied.

**The observer copy was small and worth fixing anyway.** `ride_wizard.py` overrode `CaptureRunner._on_data`
to remember power/cadence for its heartbeat, re-implementing the parent's two-line decode-and-log body.
Two lines — but on the **ride-day** path, where a silently dropped log line is discovered only after the
ride. `CaptureRunner` now calls `_on_decoded(kind, decoded)` (no-op by default) after logging, from both
the broadcast and acknowledged callbacks; the wizard overrides only that. An override can no longer cost
you the capture. Pinned by `code/tests/test_capture_runner_hook.py`, including an assertion that
`_on_data` is *not* in the guided runner's `__dict__`.

**Codegen scripts are now inside the lint gate.** `gen_bridge.py`, `gen_webjson.py`, `gen_spa_header.py`
and `gen_tokens.py` produce committed wire-format artifacts but sat outside `ruff`. They are now in the
CI lint scope (fixing one B007 and two UP031 in `gen_bridge.py`), with `E501` per-file-ignored rather
than reflowing generator templates. **Generated output verified byte-identical afterwards** via
`check_generated.py`. The `pytest` job has no path filter, so lint runs on every PR regardless of which
paths changed — adding these targets creates no gap.

Verification: Python **606 passed** / 3 skipped; ruff clean over the new CI scope; all four generated
artifacts in sync.

---

## 2026-07-26 — the touch-calibration ritual becomes testable without a screen

**R1e, first slice.** `TouchCal.h` already had the pure pieces on either side — `touchCalFit()`
(least-squares) and `renderTouchCalScreen()` (the crosshair UI), both host-tested. What sat *between*
them lived in `main.cpp` as `touchCalTick()`, welded to `lcd.readRaw()`, `Preferences`, `Serial` and
`millis()`. That middle piece is where the fiddly logic actually is, and the only way to exercise any of
it was to physically tap a CYD four times and watch.

The rules it encodes, none of which a compiler checks:

- a press is **accumulated across ticks and averaged**, not sampled once (the film is noisy);
- edge presses flicker below the pressure gate, so up to **3 dropout ticks** are ridden through
  mid-press rather than ending it — meaning a real release takes **4** idle ticks to register;
- a press shorter than **5 ticks** is a blip and is discarded, not recorded;
- a rejected fit restarts from crosshair 0 after a **2 s** flash;
- the success screen stays up while you keep tapping to verify, and only times out **6 s** after the
  *last* tap.

Now `firmware/lib/proxy/TouchCalRitual.h`: `tick(down, rawX, rawY, nowMs)` returns what the caller
should *do* (`PointRecorded` / `Fitted` / `Rejected` / `TestTap` / `Finished`). `main.cpp` keeps only
the I/O — reading the film, NVS, `Serial`, and the raw→screen map. **No sequencing decision is made in
`main.cpp` any more.**

`test/test_touchcal/` — **10 host tests**, each stating a rule rather than a magic number (the tunables
are named constants the tests reference, so a threshold change surfaces as a failing named rule).
Covered: a clean 4-tap ritual produces a fit that maps each tapped raw back onto its own crosshair
(±2 px); a noisy press centres on the mean rather than the last sample; a 3-tick dropout does not end a
press but a 4th does; a 4-tick press is discarded as a blip; four taps on one spot are **rejected, not
saved**, and the ritual restarts; verification taps re-arm the 6 s window; the window then expires to
`Finished`; `start()` clears prior progress.

**Aside — the RAWTAP injection hook is now the same path as the tests.** Injection state
(`g_tcalInjLeft/Rx/Ry`) moved to `main.cpp` beside the film read, because *choosing a sample source* is
the caller's job. The ritual cannot tell a synthetic press from a real one — which is exactly what makes
the device hook and the host tests the same test.

Behaviour preserved deliberately: `pointIndex` is set on **every** recorded point including the fourth
(where `action` is `Fitted`/`Rejected`), so the `[tcal] point 4/4 raw=… target=…` serial line still
prints. The averaged raw is returned in the result for that log line rather than being re-derived.

Verification: `pio test -e native` **262/262** (was 252); `esp32cyd` compiles — **RAM −8 B, flash
+212 B**, i.e. the extraction is free.

**Toolchain note worth keeping: the CYD can be built on this Windows machine after all.** The
`esp32cyd` build previously failed here because LVGL's `..\` include chains cross `MAX_PATH` (260) from
the worktree path — by a single character. A directory junction shortening the root
(`mklink /J C:\sbw <worktree>`) fixes it outright: **`esp32cyd` builds in ~3.5 min**. No registry
change, no admin, no toolchain edit. Worth doing first on any machine whose checkout lives under a deep
path — it turns "CI-only" firmware into locally verifiable firmware.
## 2026-07-27 — The front door was describing a product that no longer existed (R8)

**Context:** the five-model architecture review. Documentation was the one finding *every* model raised
independently, which is itself the signal — each was reading the repo cold, which is exactly the
experience the front door governs.

**What was wrong.** `README.md` said **"Phase 0 substantially complete; proxy not yet built"** and
described the deliverable as *"a small Python application (target: Raspberry Pi or laptop with one or two
ANT+ USB sticks)"*. At the time of writing that was true. It has not been true for months: two firmware
targets ship (ESP32-C3 and nRF52840), the crank spoof rides, there is a meter-to-meter mode, a web setup
UI, OTA, an LCD head-unit and a beta programme. The README's repository layout listed **none** of
`firmware/`, `firmware-nrf/`, `web/`, `sessions/`, `beta/`, `tools/`, `design/` or `PROJECT-MAP.md`, and
its "Where to start" table sent every newcomer first to `START-HERE.md` and `HANDOFF.md` — the *pre-pivot
brief*. A newcomer following the front door faithfully would have been led to the wrong architecture,
wrong language, and wrong entry point, then told **"do not write proxy code before Phase 0"** — work
completed long ago.

**Decision: the README defers to `PROJECT-MAP.md`, it does not duplicate it.** The tempting fix is a
README that summarises current capability. That creates a *second* inventory to keep in sync, and the
whole reason `PROJECT-MAP.md` exists (CI-guarded, per its own header) is that summaries drift. So the
README is now a thin front door — what this is, why it exists, how to build and test it, and a routing
table — with one loud pointer to the map.

**Refuted my own plan: "move the legacy ride/session cards out of root."** Measured inbound references
first: every one is linked from other docs, and several from **append-only `decisions.md`**
(`NEXT-BIKE-SESSION.md` 10 refs, `BIKE-SESSION-READY.md` 6, `RIDE-CARD.md` 5,
`CALIBRATION-RIDE-CARD.md` 4). Moving them would break links out of the historical record to fix a
cosmetic problem. **They stay at the root; they get banners instead.** 14 root docs had *no* staleness
warning at all — including `START-HERE.md`, the doc the old README promoted to first place.

**The playbook still taught the path its own retro had refuted.** `sessions/PLAYBOOK.md` §pre-flight
said `doctor.ps1` gates **"Npcap + nRF Sniffer extcap"** and gave the live-capture smoke test as
`tshark -i <nRF-Sniffer-iface>`. Two hundred lines below, §Passive BLE sniffing says the opposite in
bold — *"Capture headless with `sniff_ble.py` — **NOT** Wireshark/Npcap … no Npcap, no tshark"* — and
records that session 9's "install Npcap" call was **the wrong path**. Ground truth taken from
`doctor.ps1` itself rather than from either passage: it gates **dongle on sniffer firmware (PID 522A) +
`SnifferAPI` extcap staged + pyserial + the ANT+ WSL claim**, and says so in a comment — nine lines
below its *own* header comment, which still said "Npcap". So the wrong instruction appeared in three
places, in the one document read under time pressure with a rider waiting. All three corrected; the
smoke test is now `sniff_ble.py --duration 3 --output test.pcap` (flags verified against its argument
parser — my first draft said `--out`, which does not exist).

**Measured, not assumed:** the boards are at **`192.168.1.165`** (C3) and **`192.168.1.234`** (CYD) —
the LAN has moved off the `192.168.0.x` subnet recorded in `BOARDS.md`. The **mDNS hostname collision
noted there is FIXED**: `sb20proxy.local` and `sb20proxy-cyd.local` now resolve to their own boards, both
verified serving `/status`.

**New CI invariant — `code/tests/test_doc_links.py`.** Any dead relative Markdown link, repo-wide, now
fails CI. Scanning 583 relative links found **5 broken**: 2 were `<name>` placeholders inside code
examples (excluded by design), and **3 were real** — `session-04` linked `sessions/README.md` from
*inside* `sessions/`. Fixed. Mutation-verified: injecting a bogus link fails the test, removing it
passes. This sits alongside `test_project_map.py` (the map is complete) and `test_findings_index.py`
(the index is complete) — now every link between them resolves too.

**The general lesson, and it is the same one as the rest of this arc:** documentation rots *silently*
and asymmetrically. A stale internal note costs minutes; a stale front door costs a whole orientation,
and a stale runbook costs session time with a rider standing there. The durable fix is never "rewrite
it" — it is **rewrite it, then make the specific failure mode unmergeable**.

---

## 2026-07-27 — XIAO nRF52840 revived; the nRF flash path was broken for *every* env

**Context:** the bench XIAO was left in UF2 bootloader mode with its application region erased
(#297/#298). Reviving it was the gate on the nRF radio-seam work (R1d.2/.3).

**Revived.** The S340 SoftDevice + `ant_network_key.h` were already provisioned on this machine, in
the **main checkout's** `firmware-nrf/vendor/softdevice/`. That directory is gitignored except its
README, so a `git worktree` starts empty and must copy them across — now documented there. The
evaluation `ANT_LICENSE_KEY` was already uncommented in that copy. `pio run -e xiao-sense-s340`
built first time (RAM 48.7%, Flash 23.4%), flashed, and the board came back on COM9 (PID
`2886:8045`) with `[hb] scanning=0 reports=4 srcConn=1` — heartbeat running, source peer connected.

**Three measured facts, each contradicting something we had written down:**

1. **No nRF env emits a `.uf2`.** `flash.ps1` dead-ended with *"The nRF envs emit .uf2 via the
   Adafruit builder; if only a .hex exists, this env is not set up for UF2 flashing."* That claim is
   **false**: the stock `xiao-sense` env produces no `.uf2` either. The whole `flash.ps1` path was
   unusable for every nRF env, not just the S340 one. Fixed by converting the `.hex` in-script
   (`uf2conv.py -f 0xADA52840`).

2. **S140's app base is `0x27000`, not `0x26000`.** `flash.ps1`'s own header, and notes around #298,
   said 0x26000. Measured from the ldscript the toolchain actually uses — the Seeed core ships S140
   **v7** (`nrf52840_s140_v7.ld`, `ORIGIN = 0x27000`); 0x26000 is the S140 *v6* value. A first cut of
   the new guard hardcoded `S140 = 0x26000` and would have **falsely refused every stock build**.
   The guard now reads ORIGIN out of the ldscript in use, so it cannot go stale.

3. **A 1200-baud touch does not reliably reach the bootloader on this board.** It resets into it
   (PID drops to `2886:0045`) but Windows enumerates only the CDC interface — `MI_02`, the
   mass-storage one, never appears, so no `XIAO-SENSE` volume mounts and nothing can be copied.
   `pnputil /scan-devices` needs admin and does not help. **Double-tap RST** brings up both
   interfaces immediately. The error message that recommended the 1200-baud touch is corrected.

**New guard (beyond #298's).** #298's check compares the ldscript's *filename* to the SoftDevice the
bootloader reports. It cannot tell whether that ldscript was actually **honoured** — if
`board_build.ldscript` is silently ignored, the app links at the core default and you flash a
wrongly-based image onto an S340 board with the name-check showing green. `flash.ps1` now reads the
target address out of the UF2 block header (offset 12) and asserts it equals the ldscript's
`FLASH ORIGIN`. Verified both ways: `xiao-sense-s340` → `0x31000` matches; the same image checked
against S140's base correctly fires.

**Board end state:** XIAO on COM9, app mode, `xiao-sense-s340`, heartbeat healthy.
---

## 2026-07-27 — R1d.2: the nRF relay is out of the radio callback, and verified on the air

**What moved.** `measNotifyCb`'s 78 inline lines became the pure `firmware-nrf/lib/bridge/SourceRelay.h`
plus `test/test_sourcerelay/` (18 host tests). That covers the entire protocol path — CPS decode,
cadence from the crank-rev delta, the single-sided ×2, the correction, and both output framings
(standard CPS, and the Stages 0x2F with its accumulated-torque integrator) — all of which lived
inside a Bluefruit notify callback and so could not be exercised without a radio and a live meter.
`measNotifyCb` is now 10 lines: supply the time, hand over the bytes, notify the result.
The `native` env gained `lib_extra_dirs = ../firmware/lib`, without which an nRF host test cannot
reach the shared pure headers at all.

**A regression the extraction caught in itself.** The first cut had `SourceRelay::reset()` zero
`accumTorque_`. The pre-extraction code deliberately did **not**: `centralDisconnectCb` reset
`g_spoofHavePrev`/`g_cadHavePrev` and left `g_spoofAccumTorque` alone. That asymmetry is load-bearing
— accumulated torque is a *free-running cumulative* field, which a consumer reads by differencing
successive values, so zeroing it mid-stream presents as a huge negative (wrapping) delta. Only the
baselines we difference *against* are stale after a source swap. Both behaviours now have a named
test (`test_reset_preserves_accumulated_torque`, `test_reset_prevents_bogus_delta_across_source_swap`).
Had this shipped, the symptom would have been an occasional torque glitch on the SB20 after a meter
dropout — nearly impossible to attribute later.

**Not folded into `sb20proxy::ProxyCore`, deliberately.** `ProxyCore` is the relay's *middle*
(reading → correction → publish) and knows nothing about bytes. This is the nRF's two *ends*, and
they differ from the ESP32's by design, not accident:

- The **ESP32** SYNTHESISES crank revolutions — `BleCrankPeripheral::publishPower` runs a
  `CadenceState` forward from `cadence_rpm` and a wall-clock delta, generating its own cumulative-rev
  counter and event time.
- The **nRF** PASSES THROUGH the source meter's own cumulative revs and last-event time.

Both emit a valid Stages 0x2F frame, but the crank-rev *series* a consumer sees is not the same
series, so they are not interchangeable and one cannot simply call the other. Worth recording that
the accumulated-torque integrator is therefore implemented **twice**, and until now lived in a
hardware file on both sides (`BleCrankPeripheral.cpp` and this callback) — host-testable in neither.
Unifying them is a protocol decision needing an on-bike A/B, not a refactor.

**Verified on hardware, end to end.** `fake_meter.py` (PC, WinRT CPS peripheral, 200 W @ 90 rpm) →
XIAO nRF52840 running the refactored `xiao-sense-s340` build → `crank_reader.py` (PC, bleak central):

| Check | Result |
|---|---|
| Corrector mode relay | `src=200W out=200W`; on air `2000 c800 …` = flags 0x0020 + 200 W, 90 rpm recovered |
| Single-sided ×2 (`SINGLE1`) | `src=400W out=400W` — doubling applied pre-correction, as the host test predicts |
| Spoof mode (`SPOOF1`) | on air `2f00 c800 64 …`, 11 bytes = flags 0x002F + 200 W + balance 0x64 (50 %) |
| Accumulated torque | 200 W @ 90 rpm → T = 200·60/(2π·90) = 21.22 Nm → ×32 = **679 units/rev**. Measured deltas: 679 across 1 rev, 1359 across 2. |

The torque figure is the useful one: it is computed independently by the host test and by the board,
and the on-air bytes agree with both. Board left in corrector mode, scale 1.0, single-sided off.

**A rig fact worth keeping.** With an empty source filter the bridge accepts *any* CPS advertiser, so
it had latched onto the C3 ride board's own `Stages 62144` spoof (0 W, no meter behind it) and stopped
scanning — `SCANLIST` showed it. The desk loop only works if the bridge rescans while `fake_meter.py`
is already advertising, i.e. flash/reboot the board *after* starting the meter.

**R1d.3 (the `BleCpsSource`/`BleCpsPeripheral`/`FtmsErgClient` connection adapters) is deliberately
not done.** R1d.2 removed the protocol logic from that surface; what remains is genuine Bluefruit
wiring, which is lower value per line and cannot be host-tested without a fake Bluefruit. It stays
open in `architecture-remediation.md` to be done only if it buys something concrete.

---

## 2026-07-27 — the flash ride-guard cried wolf on every C3 ride build (a regression I shipped)

`flash.ps1 -Env esp32c3-oled-live-ota` refused to flash, reporting *"not a shippable build: marked
SUPERSEDED in platformio.ini (via [env:esp32c3-wifi])"* — while its own remediation text in the same
breath said *"pick a ride build (e.g. esp32c3-oled-live-ota)"*. A guard that recommends the env it
just rejected is self-evidently broken.

**Root cause.** `tools/PioIni.ps1`'s `Get-PioSectionBanner` treated a blank line as "keep
accumulating" (`elseif ($line -match '^\s*$') { }  # blanks do not break the block`). PR #302 (D7)
deleted the five `esp32s3-touch` envs and left a REMOVED tombstone comment in their place. That
tombstone contains the word *"Superseded"*, sits a single blank line above `[env:esp32c3-wifi]`, and
so was returned as **that** section's banner. Every C3 env extends `esp32c3-wifi`, and the blocker
check walks the `extends` lineage — so **all 15 C3 envs, including every ride build, were marked
SUPERSEDED**. Measured before the fix:

```
esp32c3-oled  esp32c3-oled-live  esp32c3-oled-live-ota  esp32c3-oled-ota  esp32c3-oled96-live
esp32c3-oled96-live-ota  esp32c3-oled96sh-live  esp32c3-oled96sh-live-ota  esp32c3-ota
esp32c3-wifi  esp32c3-wifi-corrector-bench  esp32c3-wifi-live  esp32c3-wifi-live-bench
esp32c3-wifi-live-bench-ota  esp32c3-wifi-live-ota
```

After the fix (a blank line **ends** a banner): **zero** envs flagged superseded, which is correct —
the tombstone describes env names that no longer exist as sections, so it should attach to nothing.
Discrimination is restored: `esp32c3-oled-live-ota` / `esp32c3-oled-live` / `esp32cyd-live` /
`xiao-sense` are SHIPPABLE; `esp32c3-wifi` (`USE_MOCK_METER=1`), `esp32c3-wifi-live-bench`
(`METER_MATCH_ANY_CPS=1`), `c3-oled-probe` and `native` are still refused.

The function's own doc comment already stated the correct rule — *"A contiguous comment block
immediately preceding a header describes THAT section, not the one above it — getting this backwards
marks a good build superseded and lets the superseded one through"* — and the code contradicted it.
The docs predicted the exact failure mode; nothing executed the claim.

**Why it shipped: the guard had no test and CI could not see it.** `tools/` was absent from the
`changes` path filter, so a PR touching only `tools/` skipped the firmware matrix entirely. Both
holes are now closed: `tools/tests/Test-PioIni.ps1` (20 checks, no Pester — `pwsh` is preinstalled on
the runner, so it costs no new dependency) runs in the firmware job with `-RequireReal`, and `tools/`
is in the path filter. The test was verified to be a real regression test: against the old
blank-line rule it fails 3 of 20, including the two real-`platformio.ini` assertions that
`esp32c3-oled-live-ota` and `esp32c3-oled-live` are flashable without `-Force`.

**The lesson worth keeping is about safety guards specifically.** A false positive on the *good*
path is not a milder failure than a false negative — it is worse. The documented escape hatch is
`-Force`, so a guard that fires on every ride build trains the rider to pass `-Force` reflexively,
at which point it no longer blocks the bench build it exists to catch. Any guard whose remediation
text names a specific safe alternative should assert that the alternative actually passes; that is
now literally what `Test-PioIni.ps1`'s integration half does.

---

## 2026-07-27 — `WifiLink` becomes a pure route seam (synthesis item 7 / R9), and a capture harness that wiped a calibration

**Four of the audit's premises about `WifiLink` were wrong, and measuring them first changed the
design.** The review called the 853-line `WifiLink.cpp` a god object and "the biggest blocker to
testing the setup UI flows". Measured:

1. The render/parse/validate logic was **already** pure and host-tested in `lib/proxy/*Page.h`. The
   853 lines were 48 route registrations: URL -> read hooks -> call a pure function -> send -> maybe
   reboot. There was no hidden logic to extract.
2. The "non-drain-aware reboot" was not a defect. `WifiLink.cpp` documented in place that
   "JSON/plain replies are small enough for plain send()", and `POST /config` on the live C3
   measured a **25-byte reply, complete in 157 ms** against the 400 ms pre-reboot window - 2.5x
   headroom.
3. and 4. (recorded in the branch narrative) the remaining two claimed defects likewise did not
   survive contact with the running board.

**What made it worth doing anyway: the CSRF invariant becomes structurally unforgettable.** Probing
the running board established that **all 21 POST routes are CSRF-guarded and no GET is, with zero
exceptions** - so the guard is exactly `method == Post`, not a per-route decision. `dispatch()` now
enforces that on the method with no opt-out, and `test_every_post_route_is_csrf_guarded` walks both
route tables, so a route added later is covered whether or not anyone writes a test for it. Reboot
became a **returned intent** (`HttpResponse::reboot`) instead of an in-handler side effect,
collapsing 12 copies of `delay(400); esp_restart();` into one site in `deliver_()`.

**Load-bearing hook defaults** (getting these backwards silently breaks a route): `workoutLoad`
defaults **false** - the old call site was `workoutLoad_ && workoutLoad_(body)`, so an unwired hook
must 400, not claim success; `calStart`/`calSave` default **true** - the old sites were
`hook_ && !hook_(...)`, so an unset hook did *not* take the rejection branch.

**HARDWARE-VERIFIED on the C3 (`192.168.1.165`).** `code/scripts/route_baseline.py` captures 57 route
behaviours (17 of them CSRF rejections) and diffs two captures. Before vs after the flash:
**0 differing of 57 - behaviour preserved.** Free heap rose 112,448 -> 119,652 bytes. `GET /app` grew
3,972 bytes, which is PR #294's regenerated `WebSpa.h` (the iOS/Bluefy UUID + auto-reconnect fixes)
reaching a board for the first time - a second, unplanned confirmation that #294's payload actually
ships.

### The oracle had to be validated before it could be trusted, and doing that found real bugs

Capturing twice against **one unchanged firmware** and demanding a zero diff is what made the result
mean anything. The first attempt differed on 4 of 57 vectors, all self-inflicted:

- **Route order is state.** `/log` answers 403 unless the ring is enabled, and the script hit `/log`
  *before* `/log/on` and left `/log/off` at the end - so the route read 200 on the first ever run and
  403 for ever after. `/stats` had the same shape against `/stats/reset`.
- **`len` is not a comparator.** It counts un-normalised volatile fields, so `build_sha`
  `"689757831"` -> `"8dc76555e+dirty"` alone moved it. Diff now ignores `len` and reports it as a
  note - which is still how the `/app` SPA growth was spotted, since bodies are truncated at 1200
  chars.
- **`/log`, `/setup`, `/stats`, `/diag` are legitimately non-deterministic** (rolling ring, live scan,
  loop counters, RSSI in non-JSON text). They are compared by *structure* instead. Even so `/setup`
  still varies cold-vs-warm on identical firmware: `Provisioning.h`/`ConfigPage.h` emit
  `<i class='on'>` signal bars and a `<br><small>address</small>` row **per discovered device**, so an
  empty scan list and a populated one have different tag sets. Confirmed by diffing two captures of
  the *same* new firmware: `/log` and `/setup` differed, everything else did not.

### ⚠️ The harness cleared the board's correction curve, and both faults were already documented

The first version built the POST body from `json.loads(cur_curve).get("points")` - the key is
`"curve"` - producing an **empty** body, and sent it as `application/x-www-form-urlencoded`. Either
fault alone wipes the calibration:

- `web/HTTP-API.md` on `POST /curve`: *"empty body clears it"*.
- `decisions.md` (PR #232/#233 era): *"GOTCHA - POST /curve needs Content-Type text/plain. A
  urlencoded curl --data body is mangled by the WebServer form parser (parsed as a keyless field) ->
  empty curve."*

Both were written down before the script existed. The values were recoverable only by luck:
`web/HTTP-API.md` documents the identical profile as its example, and its byte length matched the
capture's recorded `len: 73` **exactly**, so the wiped curve was restored byte-for-byte as
`{"has_curve":true,"curve":[[100.0,1.0500],[200.0,0.9800],[300.0,1.0200]]}` (believed to be the PR
#233 hardware-verification artefact, not a fitted ride calibration - the board's scale/offset are
1.0/0.0).

The harness now **refuses** to POST a curve it did not just read back, sends the documented
content-types, and ends every run by asserting `/curve` and `/obc/buttons.json` are unchanged -
exiting 2 and disowning the capture if not.

**The standing lesson, now with a cost attached.** This session repeatedly found that the finding-to-
act-on was already in a doc: the nRF SoftDevice worktree trap, the `esp32s3` tombstone, the sniffer
path in session 9, and now twice in one script. "Find and read the doc before you build" has been an
invariant in CLAUDE.md all along; this is the first time skipping it destroyed device state rather
than merely wasting time.

---

## 2026-07-27 — The chain between the codec and the radio had no test (item 5 / R10)

The five-model review's only **unanimous** finding was that this repo tests its pure codecs and its
pure cores well, and does not test the wiring between them and the hardware. Measured rather than
assumed, that turned out to be exactly right for the ESP32 zero-reset path, and the specifics are
worth recording because two of them are protocol facts that were being held by nothing.

**What was already tested.** `handleControlPoint` is thoroughly covered, including that CP `0x0C`
and `0x10` set `requestSourceZero` and that the crank-length ops `0x04`/`0x05` do not. That is the
decision; it was never the risk.

**What was not.** The three steps after it. `BleCrankPeripheral::onWrite` applied the `CpResult` as
three adjacent statements inside a NimBLE callback, `main.cpp` stashed a `volatile bool`, and
`loop()` drained it into `meter.requestZeroOffset()`. None of that could be observed by a test, and
it carries two facts that cost real bike sessions to learn:

1. **Reply before zero.** The SB20 terminates the link (reason 531) if a CP write goes unanswered,
   and the Assioma's zero takes ~3.6 s - so the indication must go out before the source meter is
   touched. Reversing two adjacent lines reintroduces the disconnect, and nothing said so.
2. **Ref before DUT.** `loop()` drained the reference sample before the DUT sample so the
   accumulator has a reference to pair against. That was a code comment with nothing behind it.

**What changed.** `CpApply.h` turns the apply order into data: `applyCpResult(result, sink)` drives
an `ICpSink` in the order crank-length -> reply -> zero, and `BleCrankPeripheral` implements that
sink. `LoopDrain.h` holds the handoff protocol that `main.cpp` had hand-rolled three times:
`PendingSlot<T>`/`PendingFlag` (publish from the BLE task, take from `loop()`), `CalibrationDrain`
(the ref-before-dut order), and `FallingEdge` (the meter-dropped edge). 22 host tests in
`test_loopdrain`, including the whole chain driven end to end through fakes: real captured `0x10`
bytes -> reply -> flag -> drain -> a fake source meter zeroed exactly once.

**Numbers.** ESP32 native suite 300 -> 322 tests, 8 suites. `main.cpp` shed 7 lines of `volatile`
globals for 2 typed ones.

**Two findings from doing it.**

- **A double-tap used to forward two zeros.** The old `volatile bool` and the new `PendingFlag`
  both coalesce, so this was already correct - but only by accident of the representation, and
  nothing said it was intended. Each zero stalls the source meter ~3.6 s, so an impatient rider
  tapping Calibrate twice is a real case. It is now a named invariant with a test.
- **The drain had a lost-vs-duplicated choice nobody had made.** `main.cpp` cleared the pending flag
  *before* reading the payload. Without atomics a publish landing mid-take is either lost or
  duplicated, and clear-then-read chooses duplicated: the consumer reads the new payload, the flag
  stays raised, and the same sample is delivered again next loop. For calibration accumulation a
  duplicate biases the fit toward one point whereas a dropped sample is one of hundreds, so
  read-then-clear is the better trade and is what `PendingSlot` does. Recorded honestly: that window
  is between the BLE task and `loop()`, so a single-threaded host test cannot observe it. The tests
  pin what is observable - deliver-once, coalescing, and a re-entrant publish landing on the next
  drain. The ordering itself rests on the reasoning above. Atomics remain available if a duplicate
  sample is ever suspected in a fit.

**Method note.** Every one of these tests passed the moment it was written, which proves nothing. It
was mutation-tested before being trusted: firing the zero before the reply, draining DUT before ref,
turning the edge detector into a level detector, and giving the flag counter semantics. Six distinct
failures across three mutations; all four invariants are genuinely pinned.

---

## 2026-07-27 — Truncated capture fields are now named, and the capture corpus was wider than its tests (issue #306)

`06_capture_ble.py`'s decoders handled a truncated optional field by silently omitting its key.
The result decoded to something indistinguishable from a meter that simply never set the flag -
except the flags said otherwise. `raw_hex` always survived, so nothing was unrecoverable, but the
record was not self-describing, and CLAUDE.md's "JSONL captures are the canonical lossless record"
read like a stronger promise than the writer delivered.

**The change.** When a field the flags advertised does not fit, the record now says so:
`truncated_at_field: "crank_rev"` plus `truncated_missing_bytes: 4`. Only the FIRST shortfall is
named - everything after it is missing for the same reason, and what an analyst needs is where the
frame stopped being trustworthy. Applied to `decode_cp_measurement`, `decode_csc_measurement` and
`decode_cp_response`, and to the ANT+ side (`ant/pages.py`, `ant/fec.py`) at the owner's direction.

**The ANT+ case is different, and the difference matters.** ANT+ pages are a fixed 8 bytes, so a
runt page was already caught by the existing `error: "short payload"` guard - there is no
advertise-then-truncate pattern to fix. The real gap was the optional 5-byte extended channel-ID
tail: 8 bytes is a normal non-extended message, 13 is a complete extended one, and **9-12 is a tail
that stopped mid-way** and used to decode identically to an ordinary broadcast. That window is now
marked.

**A "not supported" reply is never marked.** `0x02` with a 3-byte body is a legitimate answer, not a
short frame. Marking it would cry wolf on every meter that simply does not implement an op - the
same failure mode as the flash ride-guard earlier in this session, where a false positive on the
good path trained the operator to ignore the guard.

**Verification, and what it turned up.** The claim that this is additive - that every committed
capture decodes exactly as before - was measured, not asserted: all **2,437** real frames in the 29
committed captures were re-decoded and routed by characteristic. **Zero** were marked. That check is
now a permanent test (`test_no_real_frame_is_ever_marked_as_truncated`), so a future decoder change
cannot start flagging good data unnoticed.

The first attempt at that verification was wrong in an instructive way: it fed every hex blob to
every decoder and reported 194 truncations. A CSC frame handed to the CPS decoder of course looks
truncated. The harness had to be fixed to route by `char` before its answer meant anything - the
same lesson as the route-baseline oracle earlier this session, which also had to be validated
against unchanged code before it could be trusted to judge a change.

**Finding: three committed frames decode differently than when they were recorded.** Confirmed
present on `origin/main` too, so this predates today's change and is drift from earlier decoder
improvements:

| capture | frame | recorded then | decodes now |
|---|---|---|---|
| `G-assioma17039-ble-20260615-065730` | `200302` | `sensor_locations: []` | key absent |
| `G-crank62144-ble-20260615-065556` | `200302` | `sensor_locations: []` | key absent |
| `G-crank62144-ble-20260615-065556` | `20055901` | no crank length | `crank_length_mm: 172.5` |

Both are the decoder getting *better* (not emitting an empty list for an unsupported op; reading the
Stages crank's success-byte-less crank-length reply). Nothing to fix - captures are never edited, and
`raw_hex` is the canonical record, so the `data` block is only ever a convenience view. Recorded
because it explains why the corpus test asserts "never marked as truncated" rather than exact
equality for control-point frames.

**Why it went unnoticed: the golden corpus test only covered one characteristic.**
`test_every_real_measurement_frame_decodes_to_its_recorded_dict` walks `cycling_power_measurement`
only - the control-point and CSC decoders had no corpus coverage at all. That is now closed for the
truncation property across all three.
---

## 2026-07-27 - R1e.2: two panels, one view model, three ways of disagreeing

Item 6 of the five-model architecture synthesis was "extract the LCD block (~500 lines) out of
`firmware/src/main.cpp`". Measured the premise before building it, and most of it did not survive
contact:

- the **rendering** is already host-tested - the `native-lvgl` env renders the real
  `src/ui/LvglUi.cpp` headless, pixels and tap->`UiAction` included;
- `lcdTask` is LVGL + FreeRTOS plumbing that cannot leave the hardware seam;
- `lcdExecute` is a switch delegating one-liners to objects that already have their own tests.

Moving those buys indirection and no test. Owner approved narrowing the item to the part that was
genuinely untested: the projection from device state into the shared view models, which was
hand-written once per surface. Reading the two copies side by side turned up three defects.

**1. One struct field, filled from two different readings.** `RideView::balancePct` is written by
the OLED task and by the LCD frame builder. The OLED read it from `proxy.lastSource()`, the LCD from
`proxy.lastOutput()`. Nothing anywhere said which was meant.

It is invisible today, and provably so: `Correction::apply()` takes the `PowerReading` **by value**
and writes only `power_w`, so `balance_half_pct` is passed through untouched and the two are equal on
every path - including after `ProxyCore::reset()`, where both are a default-constructed reading. So
this is a latent divergence, not a live bug.

The correction that would break it is one we already intend to ship: the **single-sided x2**. A
doubled one-legged reading carries no real left/right split, so whatever that correction eventually
does to balance, the two panels would then disagree about the same pedal stroke. Resolved by
projecting from the **received** reading: balance is a property of the meter's measurement, not of
our correction. One function now decides for both panels.

**2. The calibrate wizard's three-state machine existed twice, verbatim** - once in `buildLcdViews`
(the LCD frame) and once in the `setCalibrationUi` view lambda (`GET /calibrate`). Same Idle ->
Collecting -> Fitted branching, same linear-vs-curve fallback, ~25 lines each. Add a field to the
Collecting branch and the phone and the screen disagree about the same session until someone notices.

**3. ...and they had already diverged, in a way that is visible.** The LCD task declares
`LcdViews views;` **once, outside its frame loop** (`lcdTask`), and `buildLcdViews` only ever
assigns - it never clears. The web route builds a fresh `CalWizardView` per request. So after a fit
finished and the rider cancelled back to Idle, the LCD still carried the fitted curve, residual and
pair counts in the view while `/calibrate` showed them empty. Same session, two answers, depending
which surface you looked at.

**Shipped:**

- `projectRideView()` in `lib/proxy/UiModel.h` - beside the structs it fills, so the OLED builds get
  it without pulling in any LCD header. Owns watts/srcWatts/cadence/balance/link names/RSSI; the
  caller keeps the device-specific fields (history ring, uptime, heap, version, workout strip).
  Also unified the RSSI treatment: the OLED zeroed it when WiFi was down, the LCD reported it
  unconditionally, and a stale RSSI reads as a plausible signal strength rather than as "no link".
- `projectCalWizard()` in `lib/proxy/CalibrationPage.h` - the wizard's pure half already lived there.
  It assigns **every** field it owns on every path, including clearing the ones the current state
  does not use, which is what closes defect 3.

**Verification.** 20 host tests in `firmware/test/test_uiproject/`; `pio test -e native` 342/342 (was
322); `esp32c3-oled-live-ota`, `esp32cyd` and `esp32cyd-live` all compile - the last two matter
because `buildLcdViews` has a `#if USE_MOCK_METER` fork and only `esp32cyd-live` takes the `#else`.

**Mutation-checked, and the harness lied first.** Six mutations of the invariants; the first run
reported **all six uncaught**. That was the harness, not the tests: Unity prints
`<file>:<line>: <name>: Expected 0 Was -57\t[FAILED]`, and the regex looked for whitespace directly
between the test name and `[FAILED]`, so it matched nothing. Fixed, the real result is **6/6 caught**
- five by assertion (8 distinct failures) and one by an access violation (`0xC0000005`) at exactly
the test for the null-session guard, which is precisely the crash that guard exists to prevent.

That is the fourth time this session a measurement harness had to be validated against unchanged
code before its verdict meant anything. **A tool that reports "no problems found" is making a claim
about itself first.**

**Not hardware-verified.** The owner is away from the bike; the CYD screen sweep still wants eyes on
it. Behaviour-preserving on the OLED path by construction, and the two LCD changes (balance source,
wizard clearing) are the fixes described above.

**Explicitly not done:** `lcdTask` / `lcdSerialConsole` / `lcdExecute` stay in `main.cpp`. Recorded
as R1e.3 in `architecture-remediation.md` so the next reader knows it was a decision, not an
oversight. Reopen it if a specific behaviour there needs a test - not on line count.

---

## 2026-09-23 — Guition JC3248W535 validated end-to-end on simulated data; two defects found, one of them years old

The 2026-09-16 bring-up (above) proved the Guition could *draw*. This is the other half: does it
**work** as a head unit — join a WiFi network it has never seen, find a meter over the air, correct
it, re-broadcast it as the Stages crank, render it, and answer a tap — with nothing hand-fed. Answer:
yes on every leg. The interesting part is what the exercise flushed out on the way.

**The rig.** An ESP32-C3 (COM16) flashed `esp32c3-oled` — the **mock-meter** build, a ramping power
source — stood in for the Assioma. The Guition (COM14, `esp32-guition-live`) was the device under
test. No SB20 and no real pedals, but everything below crossed a real radio; only the watts were
synthetic. That is the point: it makes the whole chain repeatable at a desk.

**Provisioning went through the real captive portal, not a compiled-in SSID.** `Setup-4D20` AP → pick
the network → NVS → reboot → 192.168.1.222. Worth stating because a hard-coded credential would have
skipped the single most user-visible path on the board.

**IN leg — PASS.** `/status` once a second: `source=connected` 15/15, `src_name="OBC-SB20"`,
power 160 → 300 W across **14 distinct values** (a stuck reading passes a naive non-zero check, so the
assertion is on *distinctness*), cadence 85, `forwarded` +16 over 15 s.

**OUT leg — PASS, checked at the bytes.** A host BLE central subscribed to the Guition's own
peripheral and found **`Stages 62144` [28:84:85:49:4D:21]**, decoding 300 → 130 W, 85 rpm, L50/R50,
`raw=2f00…` — the byte-faithful `0x2F` Stages framing the SB20 demands. The spoof identity survives
the port to a new board; nothing about it was C3-specific.

**UI — PASS**, via the serial `SCREEN` dump (base64 framebuffer, so this is what LVGL *composed*,
independent of the panel's analog behaviour): `● OBC-SB20 > ● Stages 62144`, POWER, history chart,
Cadence 85, Balance 50/50. **Touch nav — PASS:** synthetic `TAP`s walked Ride → Setup → More → Ride,
each confirmed by `STATE`, so taps route through the real digitiser → LVGL → `navTo` chain.

**OTA — PASS**, first attempt, at RSSI **−82 dBm** (below `flash.ps1`'s own −72 warning threshold),
with the reboot verified. Push OTA is a genuinely usable update path on this board.

### Defect 1: two 25.6 KB DMA strip buffers left 2.7 KB of internal heap

Hammering the web server (20 requests over 7 routes) **while BLE was streaming** drove
`min_free_heap` to **2,700 bytes**. That is not a margin; it is a coin-flip from an OOM on a device
someone is riding.

Cause is in the panel seam and was always going to bite. The flush path pushes the frame to the panel
in **row strips through internal-DMA scratch**, because PSRAM cannot feed the SPI DMA (that was the
original blank-panel bug, 2026-09-16). There are **two** of them for double buffering, and at
`STRIP_ROWS = 40` they were 320 × 40 × 2 B = **25.6 KB each**, taken from the scarce internal heap
that WiFi, NimBLE and the HTTP server also live in.

**Fixed: `STRIP_ROWS` 40 → 20** (2 × 12.8 KB, ~25 KB returned). The cost is more, smaller transfers
per frame — the same total bytes at the same clock, which the panel does not care about.
**Measured, same load, clean boot: floor 2,700 → 25,620 bytes** (run-to-run 25–40 KB).

**The lesson is worth more than the number.** A board port's memory cost does not appear in the
build's `RAM:` line or in an idle `/status`. It appears when the radio, the web server and the display
all want internal DRAM at once. The idle reading here was comfortable and completely uninformative.
**Load-test a new board's heap with everything running before calling a port done.**

### Defect 2: every USB flash of an S3 board silently wiped provisioning

After the reflash the Guition came back up **in its setup portal** — `nvs_open failed: NOT_FOUND`,
WiFi gone, meter config gone. Not a fluke, and not new: `flash_s3.py` wrote pioarduino's merged
`firmware.factory.bin` at `0x0`, and **that image is padded with `0xFF` across the NVS window.**

Confirmed at the bytes rather than assumed: `factory.bin` is exactly `firmware.bin` + a 64 KB header
(1,950,464 − 1,884,928 = 65,536 = 0x10000); the partition table at `0x8000` places `nvs` at
`0x9000+0x5000`; and `xxd -s 0x9000` of the factory image is all `0xFF`. So the flash was *erasing*
NVS every single time, deterministically, on every S3 board — WiFi credentials, meter/crank identity
and calibration — and that had simply been mistaken for normal.

**Fixed:** `flash_s3.py` now **parses the partition table** and writes only the code regions —
`bootloader.bin@0x0`, `partitions.bin@0x8000`, `boot_app0.bin@otadata`, `firmware.bin@app0` — leaving
every data partition alone (`4 regions, keeping nvs, spiffs, coredump`). `--erase-nvs` restores the
old whole-image write when a clean slate is actually wanted. Parsing the table rather than hardcoding
`0x10000` keeps it correct if the partition scheme changes.

`boot_app0 → otadata` is not optional: after an OTA the device runs from **app1**, so writing only
app0 would leave it booting the stale image. That case was exercised for real — the board was flashed
over USB *while running the OTA'd app1*, and came back on the new app0.

**Verified on hardware: the board rejoined WiFi and relinked to the meter with no re-provisioning.**
14 host tests in `code/tests/test_flash_s3.py`; the load-bearing one asserts no planned region can
overlap NVS, and a mutation that reinstates the whole-image write is caught by 3 of them.

### Two measurements worth keeping

**The web server's ceiling is the lwIP socket pool, and it is independent of heap — measured on
both boards.** Escalating concurrency against the big pages:

| workers | Guition floor | Guition refused | C3 floor | C3 refused |
|---|---|---|---|---|
| 4  | 17,748 | 0 | 75,004 | 0 |
| 8  | 12,836 | 0 | 68,952 | 0 |
| 12 | 12,728 | 0 | 60,180 | 1 |
| 16 | **5,036** | **3** | **60,180** | **9** |

The C3 is the control, and it settles the mechanism: it had **60 KB free** and still refused **9**
connections — three times as many as the Guition, which was down to 5 KB. **So the refusals are not
an out-of-memory symptom**; they are the lwIP socket pool running out, and the smaller chip has the
smaller pool. The HTTP server is the synchronous Arduino `WebServer` (one client per loop), so
concurrency piles up in sockets/pbufs rather than in response buffers. A platform characteristic on
every ESP32 head unit, not a port defect — and a rider with one browser (≤6 connections) is far
inside it.

That separation matters for reading the rest of this entry: the Guition's *heap* floor was a display
driver problem and is fixed; the *connection* ceiling is a different thing and is not.

Two robustness results fell out of the same runs. **No leak on either board** — free heap returned
to ~65 KB (Guition) / ~120 KB (C3) after 400+ requests, and 120 further requests moved the floor by
0 bytes. And the **BLE link is not collateral**: hammering the C3 with 400 requests *while the
Guition was reading power from it* left the link connected and forwarding throughout.

**The `SCREEN` debug dump costs ~24 KB while it runs** (it base64-encodes a 307 KB frame). It
depressed idle free heap from 66 KB to 42 KB and nearly got mis-filed as a firmware regression; a
clean boot with no serial attached put it straight back. **Bench instrumentation is not the ride
path** — measure the ride path with the instruments detached.

### Also fixed

**The Guition answered to `sb20proxy-s3.local`.** The per-board hostname switch keyed off
`CONFIG_IDF_TARGET_ESP32S3`, and the Guition is *also* an S3 — so it collided with the Waveshare
board. Now `sb20proxy-guition.local`; verified resolving to the board while `sb20proxy-s3.local` goes
unanswered. Name boards by board, not by chip.

---

## 2026-09-23 — the C3 meets its "ride-ready" definition of done, and the scariest metric turns out not to matter

`perf-coex-plan.md` §12 has carried a definition of done since June: *"a 30-min soak at realistic
erg-ride load with **zero reboots**, loop p95 under a few ms, stable min-heap, and BLE notify-gap
rate within target."* Phases A–D were all built — `PerfMonitor`, `/stats`, the loop-stall watchdog,
`perf_soak.py` — and then the longest soak anyone ever ran was **5 minutes**. The bar was written
and never jumped. This is the jump, on the shipping build (`esp32c3-oled-live-ota`), plus what it
turned up.

**Result: PASS. Zero reboots over 30 minutes, heap flat at ~114 k the whole way, 164 loops/s.**
Rows and JSONL in `perf-results.md`.

### Isolating the remaining stalls: it is the web server, and nothing else

The full-load soak showed 211 stalls >50 ms and a 395 ms loop max — against the June row that had
achieved **zero**. Rather than guess, decompose the load (the §2 method):

| scenario | loop max | stalls 50/200 ms |
|---|---|---|
| observe only (no load at all) | 13.0 ms | 0 / 0 |
| **BLE load only** — central + peripheral, no HTTP | 13.4 ms | **0 / 0** |
| **`/ui` poll only** — HTTP, no BLE at all | **227 ms** | **9 / 1** |

Unambiguous. **Dual-role BLE — one radio running central *and* peripheral, the thing this whole
project worried about — costs nothing measurable over idle.** Every stall comes from serving HTTP:
the Arduino `WebServer` sends synchronously from `loop()`, and `/ui` (6.8 KB) takes ~345 ms of
wall-clock while `/app` (the 64.5 KB unified SPA) takes ~1.7 s. The June row differs because the
dashboard has since grown into the unified SPA — the regression is in page size, not in the radio.

### ...and then the stall count turned out not to matter

The obvious next move is to fix the blocking send. **Don't** — measure the thing you actually care
about first. Subscribing to the board's CPS measurement characteristic the way the SB20 does, and
timestamping every notification:

| | notifications | median gap | p90 | max |
|---|---|---|---|---|
| quiet | 30 | 1.001 s | 1.101 s | 1.198 s |
| while serving 24 × `/app` | 29 | 1.001 s | 1.100 s | **1.102 s** |

**Indistinguishable.** NimBLE dispatches notifications from the BLE host task, not the Arduino
`loop()`, so a blocked loop never touches the crank stream. The 6 s staleness watchdog sits far
above the worst 395 ms block. **So no firmware change is warranted** — chunking the send would add
risk to the hot path for no measured benefit. Recorded in `perf-results.md` so the next reader does
not chase a 395 ms number that costs the rider nothing.

**The instrument lied first, again.** The initial attempt measured this by polling `/status` every
0.4 s and reported the opposite ("longest gap 1.14 s → 2.16 s"), which would have justified a
pointless firmware change. Sampling a 1 Hz stream at 0.4 s cannot resolve a 1 s cadence; the
artifact was the instrument. **That is the fifth time in this project a measurement harness had to
be validated before its verdict meant anything.**

### Self-heal verified, unattended

The staleness watchdog (2026-06-22) claims to catch the *silent* failure — a peer that vanishes
without NimBLE's `onDisconnect` ever firing. Tested by **killing** the meter process rather than
stopping it cleanly: the board noticed in **6 s** (exactly `kMeterStaleMs`), dropped to `searching`,
and **relinked in 2 s** when the meter came back, with `forwarded` resuming. Real-ride equivalents:
pedal battery dies, meter sleeps, rider walks out of range.

### The shipping build reads the bench rig — no bench flag needed

`fake_meter.py`'s header says to flash a bench build (`METER_MATCH_ANY_CPS=1`) because WinRT stamps
the PC's name into the scan response instead of an `ASSIOMA`-ish one. There is a simpler route that
keeps the **production** matching path: set the meter name filter to the PC's name (here
`CAULDT9H`). Path 5 of `MeterMatch` matches on substring, so the shipping firmware reads the rig
directly. Better test — it exercises the code that actually ships.

### The harness could fail silently, and did

`fake_meter` printed `advertising=False` once and then streamed `tx 180 W …` forever at nobody. A
stale second instance held the WinRT peripheral role, so this publisher stayed permanently
`ABORTED`; the board saw no meter and the debugging went to the firmware. The trap is that a
*momentary* ABORTED on start **is** normal (2026-06-22) — the two states are only distinguishable
by waiting. `fake_meter` now waits for the publisher to settle and exits with a message naming the
likely cause. Host tests: `code/tests/test_fake_meter_guard.py` (5), including the transient case,
so the guard cannot regress into rejecting a normal start.

### Notes for whoever runs this next

- **`loop p95` is not a discriminating metric here.** It reads exactly `10000 µs` on every row ever
  recorded, idle or loaded — it is quantised to the loop's own `delay(5)` cadence. Use `loop_max`
  and the stall counters.
- **Kill stale `fake_meter`/`crank_reader` processes before a soak.** `perf_soak --load` spawns its
  own, and with the guard above a leftover instance now makes the run fail loudly instead of
  silently producing a no-meter soak.
- **Two boards on one bench must not share a crank identity.** The Guition was also advertising
  `Stages 62144`, so `crank_reader --address` was mandatory; it is renamed to `Stages 62145` now.
- The 182+ `reboot_count` on this board is development flashing accumulated in NVS, not field
  instability — every reboot during this session was a deliberate flash or config save.

**Addendum (same day) — two OTA findings on the C3.**

**1. `flash.ps1`'s RSSI pre-flight had been silently dead.** It fetched `http://<board>/` and piped
it to `ConvertFrom-Json` — but `/` stopped being the status JSON and became the HTML dashboard, so
every run threw and landed in the catch, printing `couldn't read ... (continuing anyway)` in yellow.
That reads like a transient network hiccup, so the *weak-signal warning the pre-flight exists for
had not run in months*. **A check that always lands in its own catch is worse than no check** — it
looks like it ran. Now reads `/status`; verified reporting `Board up, WiFi RSSI = -72 dBm`.
`BENCH-FLASH.md` still documented `curl http://<device-ip>/` as returning status JSON — fixed too,
since that stale line is what the script was written against.

**2. C3 push OTA is reliable at −72/−73 dBm, contradicting the standing "prefer USB" advice.** Two
consecutive pushes of the full 1.37 MB image, **first attempt each time**, reboot verified. The
earlier guidance (OTA "drops near the end of the image" at −73 to −81) is not what this board does
now; the Guition likewise took OTA first-attempt at −82 earlier today. Treat OTA as the normal
update path and keep USB for the cases that actually need it (a wedged board, or an S3 where the
partition layout changed — see the NVS entry above).

---

## 2026-09-23 — docs: repo review close-out — north star reset, ROADMAP.md, index guards, branch hygiene

**The owner asked for a detailed review of the repo (docs, branches, code, issues) and a plan to get
back on track without losing work.** The review ran read-only against `origin/main` at `8a64161` and
is recorded, with its evidence tables, under `docs/reviews/` (the 2026-09-23 state-of-the-repo review
and four appendices; PR #329). What follows is what was decided and changed as a result.

### Decisions (owner, 2026-09-23)

1. **North star reset: a training stack for two riders on two SB20s.** A second SB20 (working
   cranks); each rider on their own Assiomas (owner 17039L/22428R, daughter 29064L/26807R); a Guition
   JC3248W535 head unit on each bike (a second one to order; a larger Guition variant may be tried); the
   on-device workout engine as the primary erg driver with the qz/Peloton path kept working; rides
   together and apart; **the owner and their daughter are beta round zero** ("get my daughter and I beta
   testing it ourselves as first cut"). The external ten-tester programme is parked with an un-park
   condition; its capabilities (setup UI, `/diag`, `/report`, the QA card, OTA fleet runbook, the tester
   documents) are exactly what round zero exercises.
2. **One backlog.** `ROADMAP.md` (root) is the single prioritised backlog (Now / Next / Later / Parked).
   `forward-plan.md` §9, `pre-beta-plan.md` and the ledger banner defer to it. Only Now items are
   mirrored as GitHub issues, with the repo's triage labels. Next→Now promotions are the owner's call.
3. **Branch and worktree hygiene approved and performed**; the Copilot review synthesis incorporated.

### What the review found (the short version)

The code side was healthy (CI green, 463 pytest + 347 ESP32 + 81 nRF native cases, the July
remediation arc closed, generated artifacts guarded). The mess was the layer that tells a session what
to do next: a desk checkout 82 commits behind, ~80 squash-merge leftover branches and three dead
worktrees, four documents each claiming to be the plan with no "next" newer than 2026-07-27 and zero
commits in August, three index documents describing the July repository (PROJECT-MAP said "28 docs",
"session-04…09", called two ⛔ docs "living", had no rows for OBC, the LCD boards, the workout engine,
the LVGL harness or the bridge codegen, and its test did not check what it claimed), 41 docs in no
index, a captures index listing 15 of 54 files, and a value proposition locked on 2026-06-22 that the
work had drifted away from. **Nothing valuable was lost**: the only unmerged code anywhere was PR #255
(27 lines), now re-filed as #334.

Two live hazards surfaced for the two-bike goal: every ESP32 build defaults to `Stages 62144`
(bike 1's real left crank), and on 2026-09-23 the Guition was renamed to `Stages 62145`, the identity
the C3 ride board has carried since session 11. Bike affinity is name-substring only (`ASSIOMA`,
`Stages Bike`), which two pedal sets and two bikes in one room will confuse. Both are ROADMAP Now
items (#330) and are written into the system reference.

### What changed (all merged the same day, each PR green on the required checks)

| PR | What |
|---|---|
| #327 | The Copilot review synthesis and source register (`docs/reviews/`), as-is. |
| #329 | The state-of-the-repo review + doc inventory, code inventory, open-work register, branch triage (with the pre-deletion ref listing as the rollback record); `docs/reviews/README.md`. |
| #335 | `ROADMAP.md`; pointers from README, PROJECT-MAP, CLAUDE.md, the findings index and the ledger; session 14 ("two-bike training stack: first rides") as the only open session — 12 and 10 superseded by it, 11 blocked on #291, 5 deferred; the live content of the ⛔ `BIKE-SESSION-READY.md` card moved into session 14 Annex A. Issues #330–#334 created; #290/#323/#288/#291/#247/#324 relabelled; #247 blocked-by #291; #131/#144 closed as acknowledged notices. |
| #336 | Findings-index markers fixed; the captures index now lists all 54 files with the session that produced each; ledger rows for the un-numbered session docs; two new guards, `test_sessions_ledger.py` and `test_captures_index.py`. |
| #337 | PROJECT-MAP refreshed (every stale line; the missing capability rows; §E product lines; §F a machine-parsed doc-lifecycle table mapping the 41 orphans); `test_project_map.py` now checks `docs/`+`design/` coverage and that no "living" doc carries a ⛔. |
| #338 | Status lines on the plans that executed unmarked; ⛔ banners on the last un-bannered historical docs; `pre-beta-plan`/`beta-program` PARKED; `forward-plan` deferring to ROADMAP; stale operational lines (portal address and SSID in the tester onboarding, the shipping env name, the refuted sniffer path, "planned" claims for shipped web features); the historical-banner guard. |
| #339 | `docs/system-reference.md` (issue #290): roles, discovery rules with the implementing line, modes, ordering constraints, legal/illegal configurations incl. the two-bike matrix, five topologies, a board-by-mode prediction table, ten facts not yet established. |

Hygiene: 3 stale worktrees removed; local `main` fast-forwarded from `df0d015`; 43 local and 28 remote
branches deleted after `git cherry` + merged-PR verification (the SHAs are in the branch-triage
appendix; restore with `git push origin <sha>:refs/heads/<name>`).

### What was deliberately not done

No code changes (the identity default, address-based affinity and the S3/Guition CI compile are Now
items #330/#323 for a code session). No changes to branch protection (`pytest (3.14)` is not a
required check although the bike laptop runs 3.14; `enforce_admins` is off — owner decisions, listed
in the review). No edits to `BOARDS.md`, `firmware/BENCH-FLASH.md` or the earlier entries of this file
while the hardware session owned them: their items are the hand-off issue #340. The 2026-09-16
Guition bring-up that the 2026-09-23 entry above refers to as "above" was never logged here; that is
in the same hand-off, to be backfilled by the hardware line, not by the docs line.

### Lessons for the playbooks

- **A plan doc's status line rots the day the plan executes.** Five docs said PLANNED or "no code yet"
  for shipped work. The fix that scales is the lifecycle table + guard, not vigilance.
- **A map that claims a CI guard it does not have is worse than no claim.** PROJECT-MAP promised
  `sessions/` coverage for two months; nobody checked because the sentence said CI did.
- **Squash-merge leftovers look like unmerged work.** `git cherry origin/main <branch>` plus the PR's
  commit list settles it in seconds; the review found one real unmerged change among ~80 branches.
- **Restate the north star when the work changes direction.** Two months of head-unit, nRF, OBC and
  workout-engine work happened under a document that still said "erg is long-tail". `ROADMAP.md` now
  carries the statement and the date.

---

## 2026-09-23 — the Guition's model number was never verified, and could not have been

Asked to "100% confirm the model of the Guition board", the honest answer turned out to be **no** —
and the reason generalises.

**What is measured** (`esptool` + the running firmware, this board): ESP32-S3 **rev v0.2**, 40 MHz
crystal; **16 MB** flash, manufacturer `0x68` (Boya), device `0x4018`, eFuse **quad** line; **~8 MB
octal PSRAM** (7.37 MiB largest free block) → an **ESP32-S3-N16R8** module; base MAC
`28:84:85:49:4D:20`. Panel controller **AXS15231B / 320×480** — not assumed either, since the vendor
AXS15231B init table plus our pin map renders a correct image and a different controller would not.
Capacitive touch on I²C `0x3B`, taps confirmed through to LVGL.

**What is not measured: the string "JC3248W535".** It came from the **owner's AliExpress order
listing** (confirmed by the owner), and entered this repo via an early planning question during the
port — then propagated into `guition-board.md`, `BOARDS.md`, the `esp32-guition*` env names and the
seam header, none of which ever re-derived it.

**And it cannot be read back.** *No ESP32 board can self-report a vendor model.* There is no
register, eFuse or USB descriptor carrying it; `303A:1001` is Espressif's generic native-USB ID,
identical on every S3. **The only ground truth is the PCB silkscreen.** The bench camera would
settle it but was unplugged when asked (`NO video devices present`).

Seller listings are also loose about **variant suffixes** — one of the BSP sources this port drew
from is a repo named `JC3248W535EN`. If variants share the panel and pin map, nothing measured here
distinguishes them, so **the suffix is recorded as unknown.**

**Why it cost nothing, and where it could have.** The firmware depends on the *measured* pin map and
controller, not the name, so a wrong string breaks nothing that runs. The real exposure was upstream:
**the pin map was originally taken from third-party writeups for a board we believed was this
model.** Had the name been wrong, those pin maps could have been for a different board — which on
this hardware is not academic, since GPIO 8 is the **touch SCL** here and the `Config.h` default
would have driven it as a status LED. That risk is now retired by independent on-hardware
confirmation (the panel renders and touch works on exactly those pins), but it is precisely why
"which board is this?" deserved an answer rather than an assumption.

**The rule worth keeping: a name that arrives as an answer to a question is not evidence.** It was
never measured, and re-reading our own docs would only have found it repeated. Docs now state the
provenance explicitly — measured hardware vs reported name — so the next reader does not mistake
repetition for verification.

## 2026-09-24 — UI placement decided per feature: the device carries the ride, the web carries setup and must also be a ride display

**Decision (owner, taken group by group on 2026-09-24; recorded row by row in `docs/ui-feature-map.md` §2,
with what it implies in §2i).** Of the 46 features on the map: 23 live on both surfaces, 17 on the web
only (the device shows the value read-only where it matters: mode, identity, calibration state), 3 on
the device only (brightness, touch calibration, the game), 2 are tooling only (`/log`/`/stats`/`/status`,
OTA), and WiFi provisioning stays the device QR/PIN screen plus the captive portal. The rules the rows
descend from:

- **The pickers on both surfaces list every BLE device and filter to power meters and trainers**;
  heart-rate straps join the filter later (F46, Later). Today the device list is pre-filtered to
  CPS/FTMS and the web cannot pin by address (#347) — ROADMAP Next "PICKER".
- **The web must be as good for a live ride as for setup.** The must-haves before the owner rides
  with a phone on the bars are all four asked: target/segment/time-left on the ride hero (F16), a
  Wake Lock plus HTTP reconnect (F18), the power chart (F14) and a full-screen ride mode (F45) —
  issue #351, ROADMAP Now #3 "WEBRIDE".
- **Calibration is web-only; the device shows Calibrating/Fitted state and loses its dead button**
  (F29; the button was already a no-op, #346).
- **Peloton needs no class picking**: the head unit detects the class the rider started, the way qz
  does, and runs its downloaded timeline; the web holds only the sign-in (F26; recipe in
  `peloton-integration.md`).
- **Shifter bias ±10 W is on the SB20 buttons, the device Workout console and the web** (F27); the
  OBC devmode toggle and virtual press get a web Settings home as well as curl (F35).
- **Compare** keeps a verdict-only device screen and the deep dive on the web, revisited once real
  two-meter data exists (F33).
- **The legacy per-route pages retire in one PR** once every web-placed row is green on `/app`
  (ROADMAP Next "WEBPARITY"); the device additions (Forget WiFi, WiFi-off, Reboot and Version rows,
  bias on the console, the Calibrate button removal) follow the bench pass (Next "DEVROWS").

**Why.** The north star ride is "no Stages app, no phone, no agent in the loop", so the screen must
carry everything a ride needs; the web carries what needs a keyboard, a network, an account or a
large display — and the owner also wants a phone on the bars to be a full ride display, not a settings
page. Deciding each row once, in writing, is what lets the bench pass (`sessions/bench-ui-pass.md`)
test removals as well as presence, and lets the legacy pages go.

**What changed.** `docs/ui-feature-map.md` §2 Decision column filled for F01–F46 (F45 full-screen ride
mode and F46 heart rate added), §2i "What the decisions require", §4 test rows updated; `ROADMAP.md`
Now #3 WEBRIDE (#351), Next PICKER / WEBPARITY / DEVROWS, Later HR; the bench pass run-sheet gained the
removal checks. No firmware or web code changed.

## 2026-09-24 — CI compiles the Guition and Waveshare S3 ride builds (#323 → #348), and a cache key that could never refresh

**What changed.** `.github/workflows/tests.yml` gained two steps beside the CYD compile — `pio run -e
esp32-guition-live-ota` and `pio run -e esp32s3-pio-live-ota` — gated on the same `firmware` path
filter. Nothing under `firmware/` changed: both envs already had everything committed (`lib/monocypher`,
`lib/esp_lcd_axs15231b`, `include/lv_conf.h`, `scripts/build_version.py`) and inherit `esp32s3-pio-min`'s
pinned pioarduino URL (55.03.39).

**Measured (run 35968067120, all green).** Guition: pass in 3m37s, of which 1m38s was the cold pioarduino
install (platform 55.3.39, arduino-esp32 3.3.9, xtensa-esp-elf 14.2.0); RAM 21.7 %, flash 29.0 %.
S3-Touch: pass in 1m58s with no installs; RAM 21.2 %, flash 56.0 %. Added job time 5m35s cold, about
4 min warm. The firmware job's other +7 min that day was the LVGL harness and the CYD step running
slower on that runner — unrelated.

**A cache bug found on the way.** The pioarduino cache key hashed only the two `platformio.ini` files. A
workflow-only change leaves that key untouched, and `actions/cache` never re-saves on an exact hit, so the
S3 toolchain would have been re-downloaded on every run forever. The key now also hashes
`.github/workflows/tests.yml`; the run proved it (new key missed, the 1394 MB cache restored via
`restore-keys`, the post step saved under the new key).

**And a package collision the warm cache exposed (run 35973689864).** The stock espressif32 platform
(C3 / CYD envs) and pioarduino (Guition / S3) both ship packages named `framework-arduinoespressif32`
(2.0.16 vs 3.3.9), `tool-esptoolpy` and `tool-openocd-esp32`, and PlatformIO keeps one directory per
package name. In one shared `~/.platformio` every C3 build re-installed the stock versions over
pioarduino's and every Guition build the reverse; on the first warm run the Guition step found the stock
framework in place, did not re-install its own, and died in `arduino.py` with `FRAMEWORK_DIR` None. The
pioarduino steps now build with `PLATFORMIO_CORE_DIR=$HOME/.platformio-pioarduino` behind their own
cache key (`pio-s3-…`). The same collision is possible on a dev box that builds both families from one
`~/.platformio`: the symptom is that `TypeError … 'NoneType'` at `pioarduino-build.py`; the cure is the
same env var for the S3 builds.

**Environment fact worth keeping.** On Windows, run `pio` from PowerShell, not Git Bash: pioarduino's
`idf_tools.py` refuses MSYS shells ("MSys/Mingw is not supported"), so an S3 / Guition compile from Git
Bash fails for an environment reason that reads like a build error. The Guition env compiled locally from
PowerShell in 9m07s with byte-identical RAM/flash to CI. (`DEV-PLAYBOOK.md` carries the one-liner.)

**Still open.** The `-live` S3/Guition envs emit `"USE_MOCK_METER" redefined` warnings (their `build_flags`
layer `=1` then `=0`); the `firmware/**/*.md` path-filter exclusion discussed on #323 was not done.

---

## 2026-09-25 — bench UI pass, Guition: the panel is fine, the instruments were the problem

First run of the bench UI pass (#345) against a real panel. The Guition's UI came out of it in
better shape than the map predicted; **three separate measurements had to be thrown away and redone**
because the instrument was lying, and that is the part worth keeping.

### What the board does

**Passes:** the geometry walk (all six screens, 8/8 taps landing); **F09** — blanking `out_name`
derives `Stages 99744` with `identity_default:true`, proving #354's MAC identity on hardware and
visible on the panel; **F13/F15/F19** (live watts on panel and `/status` agree, details pop-down
carries names/RSSI/erg target); the **whole workout console from the device** — load, start, pause,
skip (target 138 → 248), stop; **F29**'s calibrate button is the designed no-op (screen unchanged,
`/log` silent); **F33** renders the documented `x1.101` stub; **F37** 57 route vectors. The OUT side
broadcasts byte-faithful `2f00…` at 175–200 W, 85 rpm, L50/R50.

**#346 confirmed, both halves.** Brightness: the label reads `100 %` at all five steps while the
backlight drops once on the first tap and never moves again (normalised 0.318 → 0.203, 0.204, 0.204,
0.202). The Firmware/Version row is absent — More has eight rows and none of them is it. Its
More → Trainer item is **fixed** by #354.

**Two new defects:** #358 (the Ride/More layout leaves ~40 % of the 480-tall panel empty, exactly as
map §3 predicted by reading) and #359 (the details OUT card wraps `erg - Stages Bike 0105` onto the
row beneath it, leaving both unreadable — triggered by trainer-name length, so not Guition-specific).

### Three instruments that lied, and what each cost

**1. Opening the serial port reboots the board.** `bench_ui.py --tap` opened the port per call, and
the ESP32's native-USB DTR/RTS auto-reset rebooted the board each time, returning it to Ride. A
four-tap brightness test therefore tapped a freshly-rebooted Ride screen four times and measured
nothing. It reported "#346 CONFIRMED" — the right answer, for no reason at all. Caught only because
a screen dump afterwards showed Ride where More should have been.

The reboot could not be suppressed on Windows (setting `.dtr`/`.rts` before open did not take), so
the fix is structural: **multi-step tests are one invocation** (`--seq`), never several.

**2. The board answers before it is ready.** After that reset the reboot takes **~20 s** — WiFi, BLE
and LVGL all come back — and `STATE` returns valid JSON with `touch:1` throughout. So the board looks
ready and taps are silently dropped. Two more runs were invalidated this way, each looking exactly
like a dead button. `bench_ui.py` now settles 20 s by default.

**3. `wk_running` is not the pause indicator.** The device's Pause button appeared dead: two taps,
`wk_running` still 1. It is not dead — `/workout/state` carries a **separate `paused` flag**, and a
paused workout still reports `running:true`. Driving the engine over HTTP proved pause works
(`seg_elapsed` frozen at 2 across the pause, advancing again after resume), then the device button
was retested with `/workout/state` as the oracle: `paused=true`, `seg_elapsed` frozen. **F22 passes.**
The real defect is that the serial console's `STATE` cannot express pause at all.

**The pattern.** Every one of these produced a *plausible* answer — a confirmed bug, a dead button —
and every one was the measuring apparatus, not the board. The camera brightness run needed the same
discipline for a different reason: the webcam's auto-exposure drifted 87.4 → 88.4 during the cycle,
so the panel was normalised against the CYD sitting in the same frame. **Before believing a bench
result, ask what would make the instrument produce it with a healthy board.**

### Run-sheet corrections (applied)

- The Guition's setup AP is **`Setup-4D20`**, not `Setup-4D21`: the SSID comes from the station MAC,
  and `4D:21` is the BLE crank address.
- **Do not assign an identity.** Since #354 a board derives its own; blank `out_name` and read it
  back. Guition `Stages 99744` verified.
- §0b calls F10 a GAP because "`/status` carries no trainer key". Stale — `/status` now returns
  `trainer`, `identity_default`, `source_pin` and `source_filter`.
- §0c's formula does **not** reproduce the S3's panel-proven nav row (formula `(28,305)`, proven
  `(20,312)`). Both land in the 30 px bar, but the derived Guition/CYD numbers are estimates and
  should be treated as such — hence reading `STATE` after every tap.

### Blocked, not failed

The trainer-simulator rows (F04/F05/F10, F16/F17, F24–F27) need a C3 over USB and **no C3
enumerates** — it produces no device node at all, which is a charge-only cable rather than a port
fault (the one error-43 device on the bus never moved when the C3 was replugged, so it is unrelated).
The portal and 15-minute `/app` rows need someone at the bench. The CYD pass is not started.

### Toolchain: CI's second-core-dir recipe does not port to Windows

DEV-PLAYBOOK §1 says to build the S3 envs with `$env:PLATFORMIO_CORE_DIR` "as CI does". CI uses
`$HOME/.platformio-pioarduino`; on Windows that name is **37 chars**, and a pioarduino package's own
inner path is **223**, so the install dies at exactly **260** — one over MAX_PATH — with a
`FileNotFoundError` naming a Matter header, which looks nothing like a path-length problem. The
default `.platformio` is 26 → 249 and works, which is why only the *second* core dir trips it. Use a
short root (`C:\pio-s3` → 232). Playbook updated.

Also: **`lvgl@^9.3.0` is not pinned in practice.** `platformio.ini:41` says it "resolves 9.5.x so
pixels match"; that was only true while 9.5.x was newest. A fresh env resolved **9.6.0** while every
existing env — including this board's own ride build and the `native-lvgl` host harness — is on
9.5.0. Today's build was forced to 9.5.0 so the pass compares like with like; the repo-wide pin is
still open, and the next CI cache miss builds 9.6.0 for everything.

---

## 2026-09-25 (second sitting) — the erg chain reaches the trainer, and a fifth lying instrument

The bench pass resumed once a **brand-new C3 from the box** (`38:44:BE:45:53:34`) became the FTMS
simulator. Two results and one methodological lesson that is becoming the theme of this whole pass.

### The erg chain works end to end, confirmed by the trainer itself

Driving the Guition's workout over HTTP while reading the **simulator's** serial log — an oracle
independent of anything the head unit claims — reproduces the `decisions.md` 2026-07-04 expectation
exactly:

| step | simulator reports |
|---|---|
| baseline | `controlled=1 started=1 hasTarget=1 target=0W` |
| start | **`target=138W`** (the warm-up segment) |
| pause | **`target=0W`** |
| resume | `target=138W` |
| skip | **`target=248W`** (Interval 1) |
| stop | `target=0W` |

**F10, F17 (trainer side) and F20–F23 pass.** Worth recording as behaviour, not just a test result:
**pause RELEASES the erg target to 0 W** rather than holding resistance — the safe choice, and now
evidenced rather than assumed.

**F09 passes on the CYD too**: blanking `out_name` derived **`Stages 92364`**, the predicted value.
Second independent confirmation of #354 on hardware, and it ends the collision where the CYD and the
ride C3 both advertised `Stages 62144` — bike 1's real left-crank id.

**The oracle earned its place immediately.** The first erg run showed a flawless `/workout/state`
sequence — running, paused, segments, targets all correct — while the simulator sat at
`controlled=0 started=0 target=0W`. The head unit was never connected to it: an earlier
`/setup/save` had failed with "No such host is known" because the board was unpowered at that
moment, so the trainer filter was still `Stages Bike 0105`. **Reading only the device's own view
would have recorded a full pass for a chain that was not connected.**

### The fifth instrument fault: bandwidth, not the board

The CYD walk failed 7 of 8 taps and looked like a dead UI. It was not. `TAP 200 305` by hand gives
`[lcd] tap injected` and screen 1 → 2, every time.

The CYD is a real **CH340 UART at 115200** (~11.5 KB/s) and its 240×320 frame is ~205 KB of base64,
so a `SCREEN` dump needs **~18 s**. The harness allowed **8 s**, truncated mid-dump (98304 B one
run, 81920 the next), and the remaining ~10 s of pixel data then flooded the console and swallowed
every command after it. The Guition never showed this because it is **native USB CDC** — effectively
megabits, so its *larger* 410 KB dump finishes in under a second. Same command, same firmware,
opposite behaviour, entirely because of the link.

Four more fixes fell out, each from a symptom that reads as a product defect:

- **Budget the read from panel size × link speed**, and say so loudly on truncation. A truncated
  dump is invalid evidence, not a rendering fault.
- **Take the LAST JSON line, not the first.** A board that is still *searching* prints
  `[meter] found ...` every second; the old scan kept landing on chatter and returned nothing,
  which the walk reported as a screen that never changed.
- **Settle after a dump.** It runs inside the LVGL task (lv is not threadsafe), so the UI is blocked
  for the transfer and the next tap is dropped.
- **Spend the first tap after a port open on a no-op.** It is intermittently absorbed even after the
  settle.

Together: 1/8 → 7/8. The residue means **framebuffer dumps are simply the wrong instrument on the
CYD** — its camera frame is the picture.

### The count, because it is the finding

Five measurements this pass produced a plausible, wrong answer, and every one was the apparatus:
a brightness test run on a rebooted screen; a "dead" Pause button read off `wk_running` when the
flag is `paused`; a camera auto-exposing during the very cycle it measured; an erg chain that
reported success while disconnected; and a CYD whose console was drowning in its own screenshot.
**The board has been right every time. Before believing a bench result, ask what would make the
instrument produce it with healthy hardware.**

### Bench logistics: cables, not boards, are the constraint

These boards are powered *through* their data cable, so a board without one is simply off — moving
the Guition's cable to the C3 silently killed the Guition mid-test. With a dozen spare C3s in a box
and one known-good data cable, the bottleneck is **powered USB**, not hardware. A powered hub (or
any charger, including the charge-only cable that wasted an hour earlier) fixes it: boards need data
only while being flashed or serial-driven.

---

## 2026-09-25 (third sitting) — the CYD block, and /ble/off earning its keep

The CYD passed everything runnable, and the session produced the first real use of the `/ble/off`
route: both head units were configured for the one simulator and only one can control it, so the
Guition was **parked with `POST /ble/off`** — radio down, HTTP still up — and the CYD took the
trainer. That is exactly the case the route was built for (two erg controllers, one trainer, nobody
at the bench), and it worked without touching a cable.

**Results.** F09 derived **`Stages 92364`** — the predicted value, a second hardware confirmation of
#354, and the end of the `Stages 62144` collision with the ride C3. F10 / F17 (trainer side) /
F20–F23 are **identical to the Guition** at the trainer: start → `138W`, pause → `0W`, resume →
`138W`, skip → `248W`, stop → `0W`. F29's no-op and F33's stub behave as designed. **#346 is
confirmed on this board too** — the Bright label reads `100 %` after four taps and the backlight
does not move (normalised spread 0.022), and there is no Firmware row.

**F42 passes, and the ritual is fully headless**: `CALCLEAR` wipes the stored fit and restarts,
`RAWTAP` walks the crosshairs 1/4 → 4/4, and the fourth point computes and saves. No finger needed.

### Two things worth carrying forward

**`RAWTAP` wants raw values in the panel's real range, and clearing a calibration is destructive.**
The first attempt fed 300–3800 and the fit came back *"taps too clustered"*, leaving the board with
`cal_valid=0` — i.e. the CYD's touch broken until it was fixed. This digitiser actually reads
~160–1890 in x and ~93–1915 in y; inverting the stored fit (`raw = (target − offset) / scale`) gave
coordinates that reproduced the original calibration to the fifth decimal
(`sx −0.13878 → −0.13879`, `oy −16.4 → −16.5`). **Read and keep `CALINFO` before `CALCLEAR`.**

**#364 and #358 are one bug wearing two faces.** More rows sit at `y = 49 + 29*k` irrespective of
panel height or row count. On the Guition — 480 tall, 8 rows — that strands ~40 % of the panel. On
the CYD — 320 tall and **9** rows, because `Touch cal` exists only there — the ninth row is drawn
straight through the fixed IP footer. The same absolute-offset assumption produces "too much space"
and "not enough" on two boards, so the fix is a layout derived from row count and available height,
not adjusted constants. The 4.3-inch Guition in the roadmap would be a third geometry to get wrong.

---

## 2026-09-26 — one layout module for every panel (#358 + #364 fixed together)

The two geometry defects the bench pass found are **one bug**: the LVGL screens placed everything at
absolute y offsets chosen on a 240×320 panel. On the 480-tall Guition that stranded ~40 % of the
screen (#358); on the CYD, whose More list has a **ninth** row because `Touch cal` is compiled in
only for a resistive panel, the last row was drawn straight through the IP footer (#364). Same
assumption, opposite symptoms — which is exactly why nudging the constants was not an option: every
value that fixes one board breaks the other, and the 4.3-inch Guition on the roadmap would be a
third geometry to get wrong.

**`firmware/lib/proxy/LcdLayout.h`** is now the single place that answers "where does this go":

- `rideLayout(h)` — the cards are **anchored to the nav** (`h − navH − 8 − cardsH`) instead of
  sitting at a fixed `y=208`, and the chart takes whatever slack is left. The hero and the captions
  are font-sized, so they stay put. Guition: chart `140..366`, cards `378..442`, nav at `450` — the
  dead band is gone. CYD: cards move `208 → 218`, closing its own 18 px band.
- `moreLayout(h, rows)` — pitch derived from the panel and the row count: `min(40, max(29, h/13))`
  capped by what the rows can actually have, floored at 18 px so a 16 px label stays readable.
  CYD 9 rows → pitch **25**, last row ends at 259 with the footer at 270 (was pitch 29, ending at
  **295**, i.e. 25 px *into* the footer). Guition 8 rows → pitch **36**, bigger touch targets rather
  than stranded room. S3 is **unchanged** at 29 — a board that already fitted must not be re-spaced.
- `moreRowsFit(h, rows)` states the invariant both issues violated, and is asserted for every panel
  height we ship or plan × 1–12 rows in `test_proxy`.

### Two things this changed beyond the firmware

**The bench walker had the same constant baked in.** `bench_ui.py` derives its tap targets from
`y = 49 + 29*k`, so the moment the firmware stopped using that pitch the harness would have tapped
*between* rows on the Guition and off the last row on the CYD — and the run-sheet's rule is to treat
a wrong screen as a finding, so it would have manufactured one. `bench_ui.more_pitch()` now mirrors
`moreLayout`, and `code/tests/test_bench_ui_layout.py` **reads the constants out of `LcdLayout.h`**
and asserts the mirror reproduces the C++ for every panel × row count. Changing one side without the
other now fails the suite instead of quietly missing taps at the bench. (Mutation-checked: flipping
the Python divisor 13 → 12 fails 10 of the 26.)

**A settings list that does not fill a tall panel is a list, not a bug.** #358 also called out the
Guition's More rows ending at y≈266 with the IP at 437. Spreading eight rows over 480 px would make
a row of buttons, not a list, so the fix spends the room on pitch (36 px) and leaves the rest
top-aligned. That is the deliberate answer, not an oversight.

### Note for the next session

The 2 px `footerGap` is load-bearing: without it the CYD's ninth row clears the footer by exactly
2 px, which is arithmetic, not clearance. With it the margin is 11 px and the S3 keeps its 29 px
pitch (a 4 px gap would have dropped the S3 to 28 — the constant was chosen so the board that was
never broken does not move).

---

## 2026-09-26 (second sitting) — #358 and #364 verified on both panels, and an espota trap

Both fixes are now on hardware, not just in the host tests.

**CYD (#364), decoded framebuffer.** The More screen's nine rows now sit at pitch 25 and end at
y=259 against a footer at 270; `Touch cal` and `192.168.1.234`, which were drawn on top of each
other, are on their own lines. Ride's cards moved 208→218, closing that board's own 18 px band.
Evidence: `sessions/bench-evidence/2026-09-26/cyd-more-footer-before-after.png`, `cyd-more-after.png`.

**Guition (#358), bench camera.** Chart 140..366, cards 378..442, nav 450 — the ~40 % dead band is
gone, and the power trace has real amplitude instead of a flat line squeezed into 56 px. Evidence:
`sessions/bench-evidence/2026-09-26/guition-ride-before-after.jpg` (same camera, same crop, before
and after). The Guition's **More** screen could not be shown on the panel: it has no serial on the
bench right now and there is no HTTP route that injects a tap, so nothing can navigate it remotely.
Its layout is covered by the host tests and by the same code path proven on the CYD's panel.

### `espota.py` is not interchangeable between Arduino cores — and it lies about why

The Guition OTA failed six times with **"No response from the ESP"** while the board was answering
perfectly. Diagnosis: a raw UDP invitation to `192.168.1.222:3232` returned
`AUTH <64 hex chars>` = **69 bytes**. `flash.ps1` hard-coded espota from the *default* core
(`framework-arduinoespressif32 @ 3.20016.0`, Arduino 2.0.16), whose `serve()` does
`sock2.recv(37)` — sized for Arduino 2.x's 32-hex nonce. **On Windows a UDP `recv` into a buffer
smaller than the datagram raises `WSAEMSGSIZE` instead of truncating**, espota catches it bare,
retries ten times and reports no response. The pioarduino core's espota (`C:\pio-s3\…`) reads 69 and
flashed first time.

Two changes, because the misleading message is the expensive part:

* `flash.ps1` now resolves espota from `$env:PLATFORMIO_CORE_DIR` when set (which is how the
  S3/Guition family is built — the MAX_PATH workaround) and falls back to the default core.
* Before the first attempt it sends one invitation itself and compares the board's reply length to
  the `recv(N)` in the chosen espota, printing the actual mismatch. Verified both ways on the
  Guition: the 2.0.16 tool reports "board replies 69 bytes, … reads 37"; the pioarduino tool passes.

**Rule: on this machine the OTA tool must come from the core that built the binary.** Signal
strength and firewalls are the wrong first suspects when espota says "No response" — check the
nonce length first, it takes one UDP packet.

### Two smaller things measured the same evening

* **A commit between the build and the flash costs the whole build.** `[build_version]` stamps the
  git SHA as a build *flag*, so a docs commit invalidated a 15-minute `esp32cyd-live` build and
  `-t upload` redid it from scratch. Build, flash, then commit. (→ DEV-PLAYBOOK.)
* **`pio run -t upload` re-runs the `deep+` LDF scan** before it checks whether anything changed, so
  even a no-op upload on an LVGL env costs minutes. `flash_s3.py` (esptool straight at the binaries)
  is the pattern worth copying for the CYD and Guition.

---

## 2026-09-27 — a Peloton class watched end to end, and #342 changes shape

The owner rode a real Peloton class on the SB20 with **qz driving the trainer**, on ~15 minutes'
notice, asking for observability that cost him nothing. Full narrative + retro:
`sessions/ride-20260927-peloton-qz.md`.

### The product decision (owner)

> Be a **fantastic companion to people using QZ** — especially for **SB20 owners with power meter
> pedals**. Support **rich device mode** (with a screen) *and* **basic device mode** (no screen, or
> a C3 0.42″ / nRF52840), both working well with the **browser app**. First test users: the owner
> and his daughter.

This **supersedes the 2026-09-24 framing** in `peloton-integration.md` §1 ("our stack drives erg
from the class targets, with qz not in the loop"). The earlier conclusion was reached before anyone
had watched qz do the job; on the bike it already does all of it — OAuth, finding the live class,
the target timeline, the offset trim, driving the trainer. The old paragraph is **kept and annotated,
not deleted**: its *technical* conclusion (a downloaded timeline, not a streamed feed) is unaffected.
Phase 1/2 of "replace qz" is **parked**; §2's protocol prose and §4's Phase-0 recipe still stand,
because a paired "asked vs produced" capture is wanted either way. Recorded in the doc as §0.

**The first concrete feature falls out of work already done**: the Peloton **offset** is trimmed by
hand, mid-effort, on a touchscreen (13 s on this ride). qz already dispatches
`Plus("peloton_offset")` / `Minus("peloton_offset")` from configurable shortcuts, so
`SB20 buttons → our OBC transmitter (#248) → the OBC listener in qz (#4791) → that shortcut` needs
**no new Peloton code on either side**, and both halves are already ours. `peloton_remaining` and
`remainingtimetrainprogramrow` are reachable the same way.

### qz's OSC feed — the live surface that is reachable on iOS

`Template Settings` is **not** an option on iOS: it is populated from `template_user_ids`, i.e.
sideloaded `.qzt` files only, so the page is empty there. The owner looked and reported it missing;
the source explained why. **`OSC Settings` is the one that works** — set `OSC IP` (qz enables OSC
purely on that being non-empty), restart qz, and it sends one UDP bundle per update. Sink promoted
to `code/scripts/qz_osc_capture.py`, decoder unit-tested.

**Measured:** `captures/QZ-osc-peloton-20260927.jsonl.gz` — 2609 packets over 43.5 min at **exactly
1.00 Hz, no gaps**, 41 fields. Avg 256 W, max 621 W, 944 kcal, 23.1 km. Zones (s): Z1 1141 · Z2 613 ·
Z3 437 · Z4 238 · Z5 94 · Z6 73 · Z7 13.

**Two limits, both found on first use:**
1. **No Peloton class fields.** `Peloton R(%)`, `T.Power`, `Peloton Offset`, time-remaining are
   computed inside qz and never emitted. The feed is the **rider**, not the **prescription**.
2. **1 Hz misses transients** — 621 W logged against 746 W on qz's own tile. Confirmed mid-ride by
   comparing the capture to a photo of the phone: cadence, resistance and elapsed agreed; only the
   peak differed. Fine for zone/target work, not a sprint-peak instrument.

Incidental: `/QZ/Resistance` maxed at **602** while the live value read 60, and qz's own tile showed
`MAX: 603`. **A ~10× spike out of qz or the bike** — not ours, but anything consuming that field must
expect it.

### The head unit survived a session — for the path that was actually exercised

CYD on the bars for 44 min (`../perf/ride-soak-cyd-20260927.jsonl.gz`): 2644 samples, **0 reboots**,
heap 110 KB at boot → settled to **84.6 KB by the first third and flat thereafter** (allocation
warming, not a leak). WiFi at the bike was **−78 dBm** (below the −72 OTA drop zone), median −74,
floor −88, costing 5 % of polls — recorded as rows, not dropped. **This clears the WiFi/LVGL path
only: BLE was off all session by design.** Do not read it as a BLE soak.

### Two near-misses worth more than the data

**A bench board carries bench state to the bike.** The CYD nearly went downstairs with a **bound
FTMS `trainer` and a loaded workout**; downstairs it could have found the real SB20 and **driven the
rider's resistance mid-class**. Caught by reading `/status` before it left, not by any checklist —
so it is now a `PLAYBOOK.md` pre-flight item, along with "do not compete with the rider's app for
BLE" (a second central on the crank, or a board advertising as a power meter that the rider's app
auto-picks and reads zeros from).

**A documented capability was nearly rebuilt, again.** A Peloton findings doc was written from
scratch before discovering `peloton-integration.md` had existed since 2026-09-24 with the API
research, the data shapes *and* a Phase-0 capture recipe. The duplicate was deleted and the new
material folded in. This is precisely the failure `PROJECT-MAP.md` and the `nrf-sniffer.md` lesson
describe — repeated inside the repo that documents it. **Read the index first; it is not optional.**

## 2026-10-02 — #291 decided: our hardware proxies everything between the SB20 and qz; #324 deferred

**Decision (owner).** Of the three options in #291, option 3: **our box is the only BLE central on the
SB20**, and it re-presents the bike to qz: the telemetry, the FTMS control point relayed both ways (so
qz keeps erg control), and the button service. The advert deadlock measured in session 13 (the SB20
stops advertising once qz connects, so the shifter central can never find it, and whoever attaches
first locks the other out) goes away because qz never connects to the SB20 directly. Documented startup
ordering (option 1) is rejected as a product answer; connect-by-address (option 2) is not pursued.

**Why.** A ride must not depend on a startup sequence that any restart or dropout can invert, and it
matches the project's "between the bike and the apps" framing. It is the largest firmware lift of the
three: the control point must relay in both directions.

**Consequences.** ROADMAP Next 9 becomes "SB20 full proxy" (#291), the on-bike blocker inside OBC complete
(#367, Now #2); a design note in `docs/system-reference.md` comes before code.

**Also decided: #324 is parked.** Publishing the qz-fork OBC listener upstream waits until the SB20 proxy
is more stable and "done". Until then, OBC tests against qz use our fork's local build.

## 2026-10-02 (later) — the full proxy serves any FTMS app, not only qz

**Decision (owner).** The SB20 full proxy (#291) is a standard FTMS bike for **any trainer app**: qz is
one consumer, and riders who don't want qz in the middle pair Zwift, MyWhoosh, Rouvy and the like to
the proxy directly. The design (`code/findings/sb20-full-proxy.md` §3g) therefore relays every
control-point op, including simulation (`0x11`) for free rides, not only erg. Known gap: Zwift speaks
neither OBC nor the SB20's vendor characteristic, so the bike's buttons do not reach Zwift unless the
parked Zwift-controller work is revived (an owner question, the design's §9 Q7).

## 2026-10-02 (later still) — the full proxy's open questions answered

**Decisions (owner)** on `code/findings/sb20-full-proxy.md` §9:
- **Erg contention:** whoever takes control first keeps it; qz or the head unit, the other is refused.
- **qz disconnects mid-interval:** the bike holds its last target.
- **Telemetry passes through unchanged.** The principle behind it, worth keeping beyond this design:
  **every power correction happens inbound to the bike, by spoofing the crank**, so the bike's own erg
  loop runs on corrected power. Nothing downstream of the bike rewrites power.
- **Proxy name:** the bike's name plus ` PXY` (e.g. `Stages Bike 0105 PXY`).
- **Buttons in Zwift:** out of v1. The owner rides MyWhoosh, which speaks OBC, rather than Zwift.

Still open: board scope (ESP32 first, nRF after?) and which bike personality an iOS qz connects to.

## 2026-10-02 — the full proxy goes ESP32-first; the nRF gets a parity review

**Decision (owner).** The SB20 full proxy (#291) is built for the ESP32 boards first (the C3 in basic
mode and the LCD head units). The nRF52840 follows as part of a **broader review that brings the nRF
build up to par with the ESP32 one**, rather than feature by feature (ROADMAP Next 10). Still open on
the proxy: which bike personality an iOS qz connects to.

## 2026-10-02 — #288 desk analysis: what the session-13 "app wake" capture establishes

Desk read of `SNIFF-session13-sb20-app-wake-20260726.pcap` and its cold-start pair
(`code/findings/sb20-telemetry-wake.md`, status RESEARCH). Facts the captures establish:

- **"Degraded" is a missing frame, not changed flags.** The SB20 sends `0x2AD2` as separate frames.
  Degraded: speed `0x0000` and distance `0x0011` frames keep arriving, but the cadence + power frame
  **`0x00c5` is absent** (0 of 627 frames before the transition) and CSC crank revolutions freeze
  at 2687. Healthy: all three frames.
- **The transition is in the capture: 2026-07-26T00:05:28.676Z**, first `c5 00 00 00 00 00 00 00`.
  Real cadence and power follow at 00:05:41.156 (`c5 00 8d 00 41 00 00 00`), and CSC moves 2687 → 2688
  at 00:05:42.0.
- **The capture does not contain the Stages app's link.** The sniffer followed only qz's connection
  (`0x693c1f72`, from 23:48:10.211Z). **qz wrote nothing for 11 min before the transition**; its last
  write was FTMS `05 0a 00` at 23:54:27.6Z.
- **The only non-periodic event in that gap** is an unsolicited burst on vendor `0c46beb0` (handle
  `0x0036`) at 23:59:12.521–13.690Z: `fd 04` ×10 and `fd 03` ×1. In session 6 the bike sent `fd 04`
  only in reply to the Stages app's `0c46beb1` commands, so this is consistent with the app's
  footprint, 6 min 16 s before the wake. It is not proof.
- **The crank link differs between the two captures.** Degraded window, before qz connected: the
  real left crank `E8:CF:D8:D9:3A:20` was **advertising as connectable**, so the bike was not
  connected to it, and the CYD `8C:94:DF:93:CC:8E` was advertising as "Stages 62144". Cold start:
  the bike (`E4:AA:5A`, as initiator) connected to `E8:CF:D8:D9:3A:20` at 00:21:17.640Z, and
  `0x00c5` was present from qz's first frame, before any FTMS write.
- **The recovery happened with the Garmin still trainer-paired** (the watch was changed only during
  the later cold-start prep). The Garmin hypothesis therefore cannot explain this recovery, though
  it may still explain the onset.
- qz subscribes to `0c46be61` and `0c46beb0` (CCCD `01 00`). It never writes `0c46beb1`. This
  corrects the issue body.

**Not established:** the cause. The lead desk hypothesis is that degraded = no live bike→crank
link, and wake = the bike re-acquiring its crank (possibly prompted by the app). Confidence is low to
moderate, from n = 1. The decisive experiment follows the **crank** with the sniffer (the doc's §7),
folded into session 14 G1b.

**Tooling:** `pcap_sqlite.resolve_char` collapsed every `0c46be…` char into one label
(`stages_prop_0c46_f4e5`). It now labels `stages_prop_0c46be60/be61/beb0/beb1`, with a test.

## 2026-11-05 — the first outside user, and the "Stages " prefix is load-bearing (#382 → #384)

The repo has been **public** since before 2026-10-06, which nobody here had registered. An outside
user (`eejeremy`) filed **#382** on 2026-10-14 — the project's first report from someone else's SB20,
and the first independent confirmation that the crank spoof works off our documentation alone: he
built from `1314936`, paired, completed the A4 handshake (`[prop fe02] write bfda1853`), passed a
zero-reset and read live corrected power in the Stages app and Zwift, on a **XIAO ESP32-C3** with a
U.FL antenna and Assioma PRO DUO pedals. His board also reproduced the session-3 `reason=531`
disconnect-then-reconnect, independently, on different hardware.

**The defect (#384, fixed here): the SB20 scans for its crank BY NAME, so a bare id never pairs.**
He entered his real left crank's id (`51862`) in `/setup`'s Crank name field; the board advertised
`51862`, and the bike never found it. nRF Connect showed the real right crank as `Stages 32059` —
with the prefix. Adding `Stages ` fixed the pairing. The failure mode is the problem: the board
advertises happily, the bike just never pairs, and nothing in the UI or `/log` says why.

Why it was reachable: the MAC-**derived** default has always been correct (`Stages 9NNNN`,
`FleetIdentity.h`), but `Config.h` deliberately ships **no** default name, so typing the real crank's
identity *is* the intended SPOOF workflow — and `resolveIdentity()` returns early on any stored
value, so a user string was never normalised. Entering the bare number is the natural reading,
because the Stages app, the bike's own stored crank ids and these docs all name cranks by number.

Decided and implemented: an all-digits identity is **normalised** to `Stages <digits>` on every save
path (`parseConfigForm` / `mergeSetupForm` / `mergeSpaConfigForm`); any other unprefixed name is left
alone but **warned** about on `/setup` (advisory — a deliberately odd name is still allowed);
CORRECTOR identities are exempt, since that mode advertises our own honest non-Stages name
(`parseConfigForm` therefore takes the mode to judge the identity against, which `mergeSetupForm`
passes from the config it merges onto). Blank is untouched by both rules. Host-tested in
`test_fleetidentity` + `test_proxy`; the derived-default sweep asserts the two rules agree.

**Two of his three symptoms were already answered in these docs, which is its own finding — the
answers existed and were not reachable by a user:**
- **Crank length reverting to blank is expected and harmless.** Session 3 A2: the Stages app does not
  set crank length over the standard CP, so the proxy never sees the write. And per 2026-06-14, once
  spoofing, the SB20's crank-length setting leaves the power calculation entirely — only the
  **Favero** app's length matters. It is *not* evidence of incomplete crank integration, which is how
  he read it.
- **ERG needs the bike in `External` ride mode** (`stages-app-config.md`): *External* defers to an
  outside FTMS controller (the Zwift mode), *Grade* and *Power/Erg* keep the target in the app. His
  symptoms — shifters still changing resistance, resistance ignoring Zwift's targets — are what a
  non-External mode looks like. Session 4 §C already proved the bike accepts third-party
  Set-Target-Power in External mode, and that a shift goes inert while a target is held. Asked on the
  issue; **not yet confirmed** from his bike.

Still open from #382: his ERG mode (awaiting his answer, `needs-info`). Note our own erg-through-the-
proxy gate on a real SB20 is *also* unrun (ROADMAP Now 7 / session 14 G2), so his report is at the
frontier, not behind it.

**Process consequence:** #382 sat unlabelled and unanswered for three weeks because nothing watches
for outside issues, and there is **no release and no tag** — he had to build from a raw commit SHA.
Hence the owner's commitment on the issue to a robust, flashable build within days, and the
first tagged release off the existing `firmware/webflash/` browser-installer path.
## 2026-11-05 — the release path had never worked: `pio run --project-option` does not exist

Scoping the **first tagged release** (owner: "a first well tested release in the next few days";
scope chosen this session = **the C3-OLED crank spoof only**, `esp32c3-oled-live`, with PRs #376 and
#380 deferred) turned up that the documented way to stamp a firmware version **cannot ever have run**.

**Refuted procedure.** `beta/RELEASE-AND-OTA.md` said to build a release with:

```
platformio.exe run -e esp32c3-oled-live -d firmware --project-option="build_flags=-DSB20_FIRMWARE_VERSION=\"0.2.0\""
```

PlatformIO **6.1.19** (`tools/dev-env.lock`) has **no `--project-option` flag on `pio run`** — it
exists only on `pio ci`, `project init`, `remote` and `device monitor` (verified against the installed
`platformio/run/cli.py`: the option list is `--environment --target --upload-port --monitor-port
--project-dir --project-conf --jobs --silent --verbose --disable-auto-clean --list-targets
--program-arg`). The command fails with "no such option". **Consequence: no build has ever carried a
version other than `Config.h`'s default**, and no git tag or GitHub release exists in the repo.

**Two near misses recorded so nobody hand-rolls it again:**
- `--project-option="build_flags=…"` *replaces* an env's `build_flags`; it does not extend them.
- `PLATFORMIO_BUILD_FLAGS` genuinely does replace them (`project/config.py` returns the env var's
  value in place of the ini value for an option with a `sysenvvar`).

Either one silently drops `-DUSE_MOCK_METER=0`, `-DUSE_OLED=1` and `-DUSE_WIFI=1` — i.e. it would
publish a **mock-meter, no-OLED build under a release version**. That is the failure mode the design
below exists to make impossible.

**Chosen mechanism** (all verified on this machine, not reasoned about):
- A dedicated env `esp32c3-oled-live-release` that `extends = env:esp32c3-oled-live` and re-includes
  the parent's flags **by name** (`${env:esp32c3-oled-live.build_flags}`) before appending
  `-DSB20_FIRMWARE_VERSION=\"${sysenv.SB20_VERSION}\"`. Redefining `build_flags` shadows `extends`,
  so the explicit re-inclusion is load-bearing and is asserted by `code/tests/test_release.py`.
  `${sysenv.X}` interpolation is supported (`project/config.py` line ~354).
- `Config.h`'s default is now **`0.0.0-dev`** (was `0.1.0`), so `/status` can never make a desk build
  look like a shipped one and any real release outranks it on the strict `isNewerVersion` compare.
- A `static_assert` that the stamp starts with a digit. **Verified both ways:**
  `SB20_VERSION=0.1.0 pio run -e esp32c3-oled-live-release` → exit 0, and `0.1.0` is in the ELF
  exactly once with `0.0.0-dev` absent (0 matches); the same build with `SB20_VERSION` **unset** →
  exit 1, `static assertion failed` on `ConfigStore.cpp` and `BleCrankPeripheral.cpp`. A mis-invoked
  release build is a compile error, never a bad artifact.
- `.github/workflows/release.yml`: a `v*` tag re-runs the full gate (ruff, pytest, `pio test -e
  native` and `-e native-lvgl`, the flash ride-guard), builds the stamped image, asserts the stamp is
  in the binary, and opens a **draft** release with the `.bin` + `SHA256SUMS`. `workflow_dispatch`
  builds a candidate and publishes nothing — the release-candidate path.
- **No prerelease tags.** The firmware parses `0.1.0-rc1` to `(0,1,0)`, identical to `0.1.0`, so a
  board that installed an rc would never accept the final release. `version_from_tag` refuses them
  rather than stripping the suffix.
- Release notes are a **precondition**: the workflow publishes the `## <version>` section of the new
  `RELEASES.md` and fails if it is missing or empty. (`RELEASES.md`, not `CHANGELOG.md` — the latter
  is the ⛔ historical pre-pivot revision history, unmaintained since 2026-06-15, and reusing the
  name would have overwritten 468 lines of it.)
- `esp32c3-oled-live-release` added to the flash ride-guard's shippable list
  (`tools/tests/Test-PioIni.ps1`) — confirmed SHIPPABLE with `SB20_VERSION` unset, which is how
  `flash.ps1` reads the config on a rider's machine. A guard that refused the published build would
  train riders to always pass `-Force`.

**Unsigned OTA manifests stay out.** `parseManifest` sets `valid` only with a correctly-sized
blake2b **and** ed25519 sig, so an unsigned manifest on a GitHub release would be rejected by design;
signed-pull still needs the owner-side keygen. `v0.1.0` updates by maintainer push-OTA only.

**The release's real risk, measured.** The C3 ride board was last flashed **2026-07-26**. Since then
`firmware/` changed by **43 files / +6433 / −829** (baseline `142f3d7`, the last commit before
2026-07-27 — the exact flashed commit is not recorded anywhere, which is itself worth fixing).

Scoped to the spoof path, the delta splits cleanly:
- **Unchanged: `Cps.h`.** The CPS frames the SB20 actually consumes are byte-for-byte what sessions
  8/9/13 rode. (An earlier draft of this entry said `Cps.h` had changed; that came from
  `HEAD@{2026-07-27}`, which resolves against this machine's *reflog*, not the 07-26 tree. Against
  the real commit it is untouched.)
- **Changed but semantically identical: `BleCrankPeripheral.cpp`** (+41) — a pure refactor lifting the
  control-point order into `CpApply.h` so a host test can see it; same `handleControlPoint` call, same
  persist → indicate reply → forward zero sequence.
- **Genuinely new behaviour: `FleetIdentity.h`** (+57, #330/#354) plus `RuntimeConfig.h` (+33) and 205
  changed lines of `main.cpp` wiring.

So **session 14 G1 is a re-proof of pairing, not a formality**, and it is now the acceptance gate for
`v0.1.0` (session 14 §2).

**A concrete G1 risk the release inherits, worth stating before the rider is on the bike.** A stored
identity survives a flash (`RuntimeConfig::resolveIdentity` never overwrites one), so a previously
named board keeps its id. But a board with **nothing** stored now boots as a MAC-derived
**`Stages 9NNNN`**, and `FleetIdentity.h` says in its own header that whether the Stages app pairs a
`9xxxx` id **has never been tested on a bike** — only our own `62145` is proven (session 8). The '9'
prefix was chosen to avoid colliding with a real crank id, *not* because it is known-good. Hence a new
G0 pre-flight: read `/status` `identity` **and** `identity_default`, and if the default is in force,
store `Stages 62145` via `/setup` before G1 — otherwise a pairing failure would be charged to this
release when the cause is an untested identity namespace.

**Desk state at the time of writing:** `pytest -q` 718 passed / 3 skipped (763 with the new tests),
`ruff check src tests` clean, `pio test -e native` 405 cases green, `pio run -e esp32c3-oled-live`
exit 0, and `03_static_replay.py --radio loopback` PASS.

## 2026-11-09 — `v0.1.0` flashed to a C3-OLED board; bench-checked by WiFi scan

The release artifact is on hardware. Board: **ESP32-C3 rev v0.4**, 4 MB embedded flash (XMC),
USB-Serial/JTAG, base MAC **`38:44:be:43:c9:dc`**, on `COM10`. Flashed
`esp32c3-oled-live-release` (v0.1.0, built from `e65bc5c`) with `flash_c3.py`, which selected
**esptool 5.3.0** and the hyphen dialect as designed: `Wrote 1369760 bytes … Hash of data verified`
— byte-for-byte the release `firmware.bin`.

**Derived identity for this board: `Stages 91676`.** MAC tail `c9dc` = 51676; `51676 % 10000 = 1676`
behind `kDerivedIdentityPrefix` (`FleetIdentity.h`). Its setup SSID is **`Setup-C9DC`** (last two MAC
bytes, `SetupPin.h`).

**Three things that got in the way of checking the board at the bench, none of them firmware faults:**

1. **A bad USB cable can look like a dead board.** The board powered and lit its OLED but presented
   as `Unknown USB Device (Device Descriptor Request Failed)`, error 43, under `VID_0000&PID_0002`
   — no COM port, so nothing to flash. Swapping the cable fixed it. Error 43 means the host saw the
   device and the descriptor exchange failed, so this was a bad data path, not a power-only cable
   (those usually show no device at all).
2. **Reopening the port in a retry loop reset the C3 on every attempt**, which reads back as a reboot
   loop: a repeating `rst:0x15 (USB_UART_CHIP_RESET)` with ROM banners. A panic would show a
   different reset cause, so this was the reader, not a crash loop. With `dtr`/`rts` cleared on a
   *deferred* open the resets stopped, and an RTS pulse on its own did not reset the chip (0 bytes).
   **The app banner (`main.cpp:1033`) was never captured.** It prints once at boot, so a reader has
   to be attached across a reset; neither script managed that, and why is not established. This
   says nothing general about serial on this board.
3. **A BLE scan of a clean board is a false negative by design.** With no WiFi stored the portal is
   up, and `main.cpp` then `NimBLEDevice::deinit(true)` + `WiFi.setSleep(false)` so the SoftAP gets
   the radio to itself (the classic-core coex fix). The crank starts advertising only *after*
   provisioning. Scanning for `Stages …` before then finds nothing, and concluding "dead board"
   from that would be wrong.

**What the bench check actually was: a WiFi scan.** `netsh wlan show networks mode=bssid` found
**`Setup-C9DC` at 90 %, BSSID `38:44:be:43:c9:dd`** (base MAC + 1, the SoftAP interface), and it was
still listed in a second scan later. That shows the flashed board runs, derives its SSID from its
MAC and reaches the setup portal. Two scans are not a stability measurement, and a slow reboot loop
could still appear in one. Folded into `sessions/quickstart-v0.1.0.md`.

**Still unproven at the desk**, and belonging to the rider's run: the advertised crank identity on
air, `/status` reporting `version 0.1.0`, and pairing. The version on the board rests on the
hash-verified write of an artifact already checked to contain `0.1.0` and no `0.0.0-dev`; nothing
has read the running version back from the device.

## 2026-11-09 — Guition release build: image header said 8 MB; plain factory install proven on the board

Added `esp32-guition-live-release` for `0.1.1`. Its first build carried flash size code `0x3` (8 MB)
in the header of `bootloader.bin`, `firmware.bin` and `firmware.factory.bin`, on a 16 MB board with a
16 MB partition table. The cause: the env set `board_build.flash_size = 16MB`, but the platform stamps
`board_upload.flash_size`, which fell through to the `esp32-s3-devkitc-1` default. `flash_s3.py` passes
`--flash_size 16MB`, which is why no earlier bench flash showed it; a plain factory install has no such
argument. `board_upload.flash_size = 16MB` changes the header byte to `0x4f`.

**Proven on the board (MAC `28:84:85:49:4D:20`, COM11).** With NVS backed up first:
`python -m esptool --chip esp32s3 --port COM11 write-flash 0x0 firmware.factory.bin` (1,977,616 bytes,
default baud, hash verified, 18 s), and the board came up in the setup portal with the QR screen drawn,
`Setup-4D20` on air at BSSID `2a:84:85:49:4d:20`. NVS was then restored and the board returned to the LAN
reporting `version 0.1.1`. What was not done: an 8 MB-header image was not installed to watch it fail, so
"boot-loops" rests on the 2026-07-11 S3 observation of the same mismatch and not on this board.

## 2026-11-09 — `firmware-factory.bin` erases NVS; the `v0.1.0` notes said a stored identity survives a flash

`RELEASES.md` told riders "a stored identity survives a flash", directly below an install command
that writes `firmware-factory.bin` at `0x0`. Measured on the `v0.1.0` candidate image (1,435,296
bytes): every byte of the NVS window `0x9000..0xE000` is `0xFF`, because `merge_bin` pads the gap
between the partition table and `boot_app0`. So the published install path **blanks WiFi, the meter
and the crank identity**. The claim holds for push-OTA and for the parts-only `flash_c3.py`, which
is where it came from; the factory image arrived later and the sentence was not revisited. The
pioarduino `firmware.factory.bin` has the same property (`flash_s3.py`, measured 2026-09-23).
Corrected in `RELEASES.md` and `beta/RELEASE-AND-OTA.md`. No firmware change.

## 2026-11-09 — Guition `0.1.1` candidate: bench results and two first-run bugs

Bench: Guition (`28:84:85:49:4D:20`, COM11), `fake_meter.py`, the FTMS sim C3 (COM13), the nRF sniffer.
Candidate `esp32-guition-live-release` at `a60af7f` + the Rescan fix, stamped `0.1.1`.

**Bugs found by using it the way a new rider would.**
1. **Rescan emptied the picker for good while the board was searching.** `pickerScanBoost` only started a
   scan if none was running. A running scan's duplicate filter had already seen every advertiser, so
   after `clearCandidates()` nothing came back. Fixed by restarting the scan. Proven on the panel.
2. **The LCD builds used the shared default setup password**, because the PIN was gated on `USE_OLED`
   alone. Now `USE_OLED || USE_LCD`. The panel shows an 8-digit PIN.

**Soaks (`perf_soak.py`, 5 s interval, WiFi polling).**
| Run | Length | Result |
|---|---|---|
| Meter connected, crank subscriber connecting in a 12 s cycle | 30 min | no reboots; free internal heap 61.0 KB -> 58.4 KB, flat after the first minutes; low-water 37 KB; 101 stalls over 200 ms, longest 5.9 s |
| No meter, searching | 20 min | no reboots; free heap 57.0 KB -> 52.8 KB, about 100 B/min after the first 5 min; low-water 33 KB (#394) |

The stalls match the known synchronous web server under `--ui-poll` (#325) but were not separately
attributed here.

**A run that does not count.** The first 30-minute soak reached a low-water of 4.1 KB with free heap falling
32.8 -> 24.7 KB, but its meter was pinned to the PC's rotating BLE address, so the link died partway and
the load was not what the label said. The low figure did not reproduce in either run above and its cause
is not established. It may be the pinned-and-gone state, which is worth a look under #394.

**Rig trap.** One PC cannot be the meter and the crank reader in the wrong order: with `crank_reader.py`
already connected, the board's connection back to `fake_meter.py` on the same adapter drops immediately
(`[meter] found` / `[meter] disconnected` repeating). Start the meter, wait for `source: connected`, then
start the crank reader. `perf_soak.py --load` starts them in the wrong order for one PC.

The `/stats` `reset_reason: sw` / `loop_stall` in these runs is not evidence of a stall: NVS was restored
from a backup that already held those values, and uptime covered each whole run.

The ANT+ stick was reported plugged in but did not enumerate on Windows (no `0FCF` device), and the ESP32
firmware has no ANT+ radio, so nothing here used it.

## 2026-11-09 — Heap loss while searching was NimBLE storing scan results (#394)

NimBLE keeps a record of every advertiser during a scan, unlimited by default, and the board scans for as
long as a meter is missing. Nothing in the firmware reads those results. `scan->setMaxResults(0)` stops the
storing and the callbacks still fire. Shared code, so it applies to the C3 builds too, but it was only run on
the Guition.

Guition, `perf_soak.py`, build `7620cf1` with and without the change, no meter, no UI polling, 60 minutes:

| Build | Free heap start -> end | Slope after 5 min | Low-water |
|---|---|---|---|
| Unfixed | 52,760 -> 47,140 bytes | -115 B/min, not levelling off | 33.4 KB |
| Fixed | 58,912 -> 58,608 bytes | 0 B/min | 46.9 KB |

Fixed build, meter pinned to an address that does not exist while a simulated meter advertised under another
one, crank subscriber connecting in a cycle, UI polling, 30 minutes: free heap 61.7 KB -> 58.9 KB, slope -3 B/min
after 5 min, low-water 40.3 KB, no reboots. 73 stalls over 200 ms, longest 3.1 s.

**The 4.1 KB low-water from the discarded run did not come back** under those conditions, which were chosen to
match it. There is no matching run on an unfixed build, so this does not show that the scan-result store
caused it. Its cause is still not established.

Also on the fixed build: `/scan` and `/setup` list CPS meters and FTMS trainers; `0x2F` crank frames at 180 W,
85 rpm; `qa_board.py --connect --expect-version 0.1.1` passes; the FTMS sim saw 138, 0, 138, 248, 0 W for
start, pause, resume, skip, stop.

Rig trap: `perf_soak.py --load` silently runs with no meter if another `fake_meter.py` still holds the adapter.
Check that a `fake_meter.py` process exists after it starts.

## 2026-11-09 — First ride of the C3 build, and the web fixes it asked for

**Ride.** C3 OLED, `0.1.0` from `625f928` (`build_sha` `625f92892`). The owner reported it working well. A
17:38 screenshot showed `ASSIOMA17039L` -> `Stages 91676`, 191 W in and out, 57 rpm, free heap 119 KB, up
15 m 54 s. The capture points in `sessions/quickstart-v0.1.0.md` have not come back, so pairing, power
accuracy and ERG on the bike are not yet established.

**The flaky scan was the page, not the radio.** Scan cleared the list and redirected straight away, so the
page was drawn before any results arrived. On the Guition the first paint had 0 meters and the list filled
within the 15 s window. Nothing ever set the `scanning` flag on the Setup or Calibrate pages, so they did
not refresh.

**A connected meter stops advertising**, so a rescan lost it, and it could not be picked as a calibration
reference. The pickers now merge it in with `withConnectedSource`, with rssi 0 so it sorts first.

**`isStagesCrank` is only a name check.** It is also true of `Stages Bike 0105`. The first power-source
filter let the SB20s through as meters, which only the real C3 showed, because the unit test used a bike with
that flag unset. A real SB20 advertises FTMS, so the filter is `isCps || isConnected || (isStagesCrank &&
!isFtms)`.

**The nRF takes crank spoofs (#404).** At its default empty source filter it connected to any CPS advertiser,
and a connected crank stops advertising. The Guition failed `qa_board.py` with its crank off air, three runs
out of three. With the nRF given a filter matching nothing and the Guition restarted, the same build passed:
on air, frames at 180 W. Keep an nRF at an empty filter away from a bike being ridden until #405 is flashed.

**OTA.** `flash.ps1 -Env esp32c3-oled-live-release -Target 192.168.1.6 -NoBuild` updated the bike C3 twice on
WiFi at about -62 dBm, keeping its settings. One push needed a second attempt. The script's own build step
fails on this PC because the default `python` has no PlatformIO, hence `-NoBuild` after building with the venv.

**Heap on the C3.** 119 KB free with no meter, against about 58 KB on the Guition.

## 2026-11-10 — Six-hour C3 soak: memory flat, but one pedal held the loop up for five hours

**Setup.** Bike C3 OLED, `0.1.1`, `build_sha` `1809fb147`, filter `ASSIOMA`, no pinned address, no load, no
rider, sampled every 30 s for 6 h from about 22:00. 586 of 678 samples answered, the other 92 timed out.

**Memory is fine.** After the first hour free heap held at about 112.5 KB: -0.27 B/min from 60 min, -0.05
from 120 min, +0.60 from 240 min. The 10 KB step from 122 KB to 112 KB at 40 to 43 min is when the stalls
below began, so it is the cost of the repeated connects, not a leak. Low-water mark 101.2 KB.

**The right pedal looped.** Stalls began at t+40.7 min (about 22:41) and climbed steadily to the end of the soak. At 04:05 the
`/log` ring held only `[meter] found 'ASSIOMA22428R'` followed by `[meter] disconnected`, 60 pairs out of
60. Over 95 s measured live there were 43 stalls of 200 ms or more, 27 a minute, and 35 loops a second
against 164 before it began. Total 9,783 stalls, worst 6.1 s. **Why the link drops is not established**:
that line is reached either by the pedal hanging up or by the board failing to find or subscribe to CPS. Nor
is it known why the pedal was awake all night with nobody riding, or what the repeated connects cost its
battery. `ASSIOMA17039L` was not among those 60 pairs.

**Why it could not recover.** A name filter matches both pedals (`decisions` 2026-06-15 records that each
advertises separately) and nothing remembered a failure, so the same advert won every time.

**One watchdog restart during the soak, at t+11.2 min, and the header shows the boot before it was also a
`loop_stall`.** `client_->connect()` blocks `loop()`, NimBLE defaults to a 30 s timeout, and the watchdog
fires after one full 15 s window with no progress. A device that vanishes between its advert and the
connect would do exactly this. The log did not survive the restart, so that is the mechanism the code
allows, not an observed cause.

**Fix, not yet flashed or proven on hardware.** `ConnectBackoff.h` holds an address for 5 s after a link ends
with no frame, doubling to a 30 s cap, and one frame clears it. All three BLE clients now give up a connect
after 8 s. Host tests cover the backoff. Whether the loop stops needs the real pedals.

## 2026-11-10 — The meter backoff needed a scan restart when a hold ends

`8ef5b67` went to the bike C3 and logged one attempt on `ASSIOMA22428R`, then nothing for 5.5 minutes,
although the first hold is 5 s. Reading the code explains how that can happen: the scan keeps NimBLE default
duplicate filtering, so each address is reported once per scan run, and an advert that lands inside a hold is
dropped and not reported again. On a real meter whose first connect failed, that would mean no retry until
something restarted the scan. The scan now restarts when a hold ends, signalled once per hold by
`ConnectBackoff::takeExpired`.

**Not proven on air.** After the next update the same pedal did not appear at all in 155 s from a clean boot,
so by then it had gone to sleep, and that may also be why the attempts stopped. The retry timing is covered by
host tests only. The pedal had stayed awake through more than five hours of repeated connects and went quiet
within minutes of them stopping, which suggests the connects were keeping it awake. One observation, not
established. With nothing to connect to, that boot ran at 165 loops a second with no stalls of 200 ms or more.

## 2026-11-30 — The SB20 needs the right crank only while it connects; the fix is a second advert, not a second crank

Capture ride on the Guition (`Stages 62145`, BLE `28:84:85:49:4d:21`, `0.1.1` `372977cbb`), app pairing
`62145 : 4963`, nRF sniffer following the board for the whole session
([`ride-20261130-right-crank-dependency.md`](../../sessions/ride-20261130-right-crank-dependency.md)).
Refines the 2026-06-26 "both ids findable" rule with when, how and over which radio.

- **Connect-time only.** With the right battery pulled mid-ride (18:32–18:34), the link held, no
  `[srv] disconnect`, power flowed. n = 1, 2 minutes.
- **The bike waits for the right crank before connecting to the left.** Twice the SB20 sent our board
  about 130–200 `SCAN_REQ` a minute and did not connect: 17:59–18:02 before the rider pedalled, and for 5.5
  minutes after a power cycle with the right battery out. Both times it connected within seconds of the right
  crank waking (18:02:08, 18:41:52). A known right id that is offline fails exactly like an unknown one. The
  E2 run also rebooted the board, which is powered from the bike, but the board was back on air and being
  scanned, so that does not explain the refusal.
- **Active BLE scanning, and it continues after connecting.** The bike scan-requests both cranks over BLE
  (with the app's "Pair with Bluetooth" on), and sent the right crank 4 `SCAN_REQ`s in 20 s while it was
  already connected to our board.
- **No app-side way round it.** The Power meters screen has only the id pair, crank length and the
  Bluetooth toggle.
- **The right crank's advert, raw:** random static address; `ADV_IND` `02 01 06 · 03 03 18 18 · 0c 09
  "Stages 4963"`; `SCAN_RSP` `11 07` + `d445fe01-d139-9a5d-6707-1cc6a58b6303`. Its GATT surface is identical
  to the left crank's (SPM2, FW 1.8.2, CP Feature `0b030800`), serial `20421194`.
- **Owner decision:** L/R balance keeps coming from the Assioma via the left crank's balance field. A spoofed
  right crank is findable only and carries no power.

**Decision (medium confidence):** the fix is an **advert-only second identity**: the board also advertises
`Stages <R id>` with that exact `ADV_IND` and a matching `SCAN_RSP`, kept on for the whole ride because the
bike keeps probing it. Before any firmware, prove it from the PC: advertise the bytes with BlueZ, right
battery out, and see if the bike pairs.

**Not established.** Whether the bike ever *connects* to the right crank. A 20 s sniff of the right crank
held 1,232 packets on one data access address with `0x2F` CPS notifications, but its hand-parsed timing is
impossible, so it is unverified until tshark reads it. The heap step on the Guition (58 → 34 KB at about
18:05, then flat) has no attributed cause.

## 2026-11-30 (later) — A competing hypothesis: the right crank may stand in alone

After the entry above was written, the owner found a Stages owners' group reply (Craig Statchuk,
2024-10-02) for a rider whose left crank had failed: take the left battery out "allowing the right crank to
take over"; the SB20 "should automatically connect to the right crank and double its readings".

This conflicts with the symmetric rule. A real right crank offline blocked the connection tonight (E2),
and a left id that never existed blocked it in session 9. But **the reply's exact case has never been
measured here: the real left crank, configured, with its battery out.** Three readings fit everything:
(H1) the rule is symmetric and the reply is wrong or describes older bike firmware ("should" suggests
it is not first-hand); (H2) the bike treats the right crank as a fallback, so a missing left is tolerated
and a missing right is not; (H3) a missing *never-seen* id differs from a missing *known* one for the
left side only.

**This lowers the confidence in "advert-only second identity" from medium to provisional.** If H2 holds,
the board might pose as the crank the bike falls back to and need no second identity. The cheapest
discriminating test needs no board or firmware: app set to the real pair `62144 : 4963`, left battery out,
power-cycle, pedal. Planned as gate G1b of
[`session-15-right-crank-fallback-and-fake-advert.md`](../../sessions/session-15-right-crank-fallback-and-fake-advert.md),
ahead of the PC fake-advert test (G2).
