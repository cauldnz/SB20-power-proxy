# Captures index

The committed, lossless record of every Phase-0 capture. JSONL is canonical (never edit a
capture; produce a new analysis). Conclusions drawn from these live in
`../phase-0-report.md` (synthesis) and `../decisions.md` (chronology).

> Naming drifted across sessions; these tables are the authoritative inventory, and CI
> (`code/tests/test_captures_index.py`) fails on a file that is not listed here or a row naming a file
> that is not there. One Phase-0 file is **misnamed** (flagged below). Add the row in the same change as
> the capture. Session captures from session 2 onward are grouped by session below the Phase-0 tables.

## ANT+ captures (`01_capture_stages.py` / `07_capture_multi.py`, run in WSL)

| File | Device(s) | What it is |
|---|---|---|
| `A-stagesL-steady-20260610-1740.jsonl` | Stages L crank 62144 | First **smoke** capture (~56 s, old script, no ext-messages). Verdict REVIEW. First sighting of `manufacturer_id=69`. |
| `A-stagesL-steady-20260614-165737.jsonl` | Stages L crank 62144 | **The real Session A** (898 s, hardened script). Validator **PASS**; 2,575 broadcasts; power 0→569 W. |
| `C0-ack-dryrun-20260614-1636.jsonl` | Stages L crank 62144 | First C-0 zero-reset attempt — **missed** the calibration page (timing). Kept as history. |
| `C0-ack-dryrun-20260614-164426.jsonl` | Stages L crank 62144 | **The C-0 that worked** — 8× page-0x01, `0xAC` + offsets **903 / −950**. The keystone Phase-0 result. |
| `QUICK-multi-20260615-064037.jsonl` | Stages 62144 + Assioma 17039 + **bike FE-C 105** | Multi-source, one clock. Source of the **#7 pass-through** result (FEC/crank=0.997) + calibration spot-check (~1.13). |

## BLE captures (`06_capture_ble.py`, run on native Windows)

| File | Device | What it is |
|---|---|---|
| `ble-adv-survey-20260614-1607.jsonl` | (passive scan) | Advertisement survey — who's on the air (Stages/CPS advertisers). |
| `G-stagesL-ble-recon-20260615-064641.jsonl` | **the BIKE** (not the crank!) | ⚠ **Misnamed.** Connected by name "Stages" → grabbed the bike's FTMS device `Stages Bike 0105`. Useful: bike FTMS GATT + Nordic DFU. |
| `G-crank62144-ble-20260615-065556.jsonl` | Stages L crank 62144 | Crank BLE recon by address — model SPM2, CPS, crank-length 172.5 read off hardware. |
| `G-assioma17039-ble-20260615-065730.jsonl` | Assioma L 17039 | Assioma BLE recon by address — model Assioma, CPS, battery 73%. |
| `G-crank62144-ble-zero-20260615-070353.jsonl` | Stages L crank 62144 | BLE zero-reset — offset 0, no bonding needed. |
| `G-assioma17039-ble-zero-20260615-070458.jsonl` | Assioma L 17039 | BLE zero-reset — offset −1, no bonding needed. |

## Passive qdomyos Peloton ride (2026-07-06, `sessions/CAPTURE-qdomyos-sb20-passive.md`)

| File | Device | What it is |
|---|---|---|
| `QDZ-sb20-ftms-gatt-20260706-0739.jsonl` | the bike (`E4:AA:5A:D6:0E:D4`) | Pre-ride **uncontended FTMS GATT dump** (149 events; reads + subscriptions, no writes). |
| `QDZ-sniff-qdomyos-sb20-20260706-0742.pcap` | (nRF sniffer, followed `E4:AA:5A`) | 30-min ride sniff — **negative result**: E4 advertised all ride ⇒ qdomyos drives resistance WITHOUT connecting to the bike's FTMS surface. Advert timelines + the "SB20 Bridge"/spoof/crank went-silent evidence. See decisions 2026-07-06. |
| `QDZ-ant-20260706-0742.jsonl` | (ANT+ discovery scan) | Device inventory during the ride: Stages `#62144`, `#17039`/`#29064` power (one = stray Assiomas, daughter's bike, much lower power), type-35 `#7092`, FE-C `#105` (the bike). |

## Other

| File | What it is |
|---|---|
| `A-assioma-watch-20260614.fit` | Assioma side recorded on the **watch** during Session A (dual-meter calibration reference, coast-notch sync). The watch method was later **dropped** in favour of multi-channel ANT+. |

## Sessions 2–3 (2026-06-17 → 06-19, `BIKE-SESSION-2.md` / `BIKE-SESSION-3.md`)

| File | Device | What it is |
|---|---|---|
| `G-crankL-ble-recon-20260617.jsonl` | Stages L crank 62144 | The crank's full BLE surface (services, characteristics, reads) captured before session 2 — what the ESP32 spoof replicates byte for byte (decisions 2026-06-17). |
| `session2-log-20260618-0713.txt` | ESP32 `/log` | Session 2 firmware log: the SB20 pairing to the spoof, the calibration write and the disconnect that PR #5 fixed. |
| `session2-confirm-assioma-20260618-0742.txt` | ESP32 `/log` | Session 2, the clean Assioma-only confirm (the SB20 reading spoofed power + cadence, crank-free). |
| `SHIFTER-probe-20260618.jsonl` | the bike (`0c46be60`) | First shifter probe (session 2) — the vendor characteristic that carries the handlebar buttons (`shifter-ble-protocol.md`). |
| `SHIFTER-probe-3-20260619-0838.jsonl` | the bike | Session 3's full six-button map: one-hot bitmap, stateless button events (BIKE-SESSION-3 §B). |

## Session 4 (2026-06-21, `sessions/session-04-enhanced-offset-and-brake-levers.md`)

| File | Device | What it is |
|---|---|---|
| `SHIFTER-probe-4-20260621-1000.jsonl` | the bike | 420 s probe with the app off: brakes produce no BLE signal (session 4 §B). |
| `SHIFTER-probe-4-buttons45-20260621-101727.jsonl` | the bike | The hidden buttons 4/5: each press a `0c46be60` frame `<u16 A><u16 btn-bitmap>`; 1≡4 / 2≡5 over BLE. |
| `SHIFTER-probe-4-gestures-20260621-102429.jsonl` | the bike | Chords, double-taps and the third/control buttons (L3 `0x04` …). |
| `SHIFTER-probe-4-holdtaps-20260621-103001.jsonl` | the bike | Hold vs tap: a hold is one continuous `01000400` stream, a tap a single frame. |
| `G-sb20-ftms-erg-20260621-0949.jsonl` | the bike (FTMS `0x1826`) | The first FTMS erg-acceptance capture (§C): Set Target Power accepted by the SB20. |
| `G-sb20-ftms-erg200-20260621-104341.jsonl` | the bike (FTMS) | The 200 W erg hold — the capture behind the flat-scale-vs-curve desk job. |
| `G-sb20-ftms-erg3way-20260621-110555.jsonl` | the bike (FTMS) | The three-way erg run (SB20 FTMS + Assioma + the ESP poll) that surfaced the power-topology question. |
| `CAL-assioma-ant-3way-20260621-110654.jsonl` | Assioma 17039 (ANT+) | The Assioma's ANT+ stream during the same three-way run (device 17039, period 8182, RF 57), from the file header; no document cites it directly. |
| `ESP-assioma-poll-erg3way-20260621-1106.txt` | ESP32 `/log` | The ESP32's Assioma poll during the three-way run (decisions 2026-06-21). |
| `G-garmin-assioma-session4-20260621.fit` | Garmin head unit | The Assioma side of session 4 as the Garmin recorded it (FIT UTC +10 h) — power-topology Phase 1. |

## Session 6 (2026-06-21, nRF sniffer, `sessions/session-06-sniff-and-power-topology.md`)

| File | Device | What it is |
|---|---|---|
| `SNIFF-sb20-app-20260621-1713.pcap` | app ↔ bike | Block S: the Stages app's erg conversation, captured from before the app connects — cleartext, the proprietary `0c46be` channel, not FTMS. |
| `SNIFF-sb20-zero-20260621-1717.pcap` | app ↔ bike | The zero-reset attempt (adverts only: the sniffer was started after the connection, the "sniff before connect" lesson). |
| `SNIFF-sb20-bleZero-20260621-1721.pcap` | app ↔ crank | The BLE zero-reset (~520 kB): offsets ≈ the ANT+ zero (902/951), so the offset is stable across radios. |
| `SNIFF-sb20-sweep-20260621-1726.pcap` | bike | Sweep #1 (short, aborted): 100/200/300 W. |
| `SNIFF-sb20-sweep2-20260621-1728.pcap` | bike | Sweep #2, the longer power sweep for topology Phase 2 (adverts only). |
| `G-garmin-assioma-earlier-20260621.fit` | Garmin | The earlier block (erg + zeros), Garmin activity 23325047298. |
| `G-garmin-assioma-sweepShort-20260621.fit` | Garmin | The clean sweep (UTC 07:59–08:02), activity 23325151488 — the Phase-2 reference. |

## Session 7 (2026-06-22, the comprehensive ride monitor, `sessions/session-07-comprehensive-monitor.md`)

| File | Device(s) | What it is |
|---|---|---|
| `RIDE-ant-ride-20260622.jsonl` | Stages 62144 + 4963, Assioma 17039, FE-C 105, HR 54880 (ANT+, one clock) | The whole qdomyos training ride on one clock (16.8 MB): the capture that **resolved the power topology** — SB20 = Stages crank 1:1, both ~11 % high vs the Assioma. |
| `RIDE-ble-sb20-ride-20260622.pcap` | bike (nRF sniffer) | The BLE sniff of the same ride following `E4:AA:5A:D6:0E:D4`, started before connect so the `CONNECT_IND` was caught (44 k ATT records). |
| `MANIFEST-ride-20260622.json` | `15_monitor_ride.py` | The ride manifest the monitor wrote: tag `ride-20260622`, start 07:12:52, 5,400 s, the device list and the two output files above (from its content; no document cites it). |
| `G-garmin-assioma-session7-20260622.fit` | Garmin | The Assioma side of the ride as recorded by the Garmin — folded in by PR #78 to confirm SB20 ≈ 1.11× Assioma. |
| `ASSIOMA-ble-cps-20260622.jsonl` | Assioma 17039 (BLE CPS) | The Assioma's BLE Cycling Power frames with the L/R balance field — grounds the balance forwarding; golden vectors in `test_ble_cps.py` (`supported-meters.md`). |

## Desk (2026-06-21)

| File | Device | What it is |
|---|---|---|
| `F-ftms-hwloop-server-20260621-0116.jsonl` | ESP32 FTMS server env ↔ laptop | The on-air FTMS hardware loop (F6): the Python codec talking to the ESP32 trainer-server seam — PASS (`ftms-protocol.md`). |

## Session 8 (2026-06-25, `sessions/session-08-sb20-spoof-calibration.md`)

| File | Device | What it is |
|---|---|---|
| `G-crank62144-ble-enhanced-0x10-20260625-0712.jsonl` | Stages L crank 62144 | G1 attempt 1: the real left crank had fallen asleep — the scan saw only `Stages 4963` and the bike. |
| `G-crank62144-ble-enhanced-0x10-20260625-0716.jsonl` | Stages L crank 62144 | G1: the real crank's `0x10` enhanced-offset reply — company id **442** + the manufacturer data encoding L 901 / R 951 (the fix for the app's spinning calibrate). |
| `G2-calibrate-pass-log-20260625-0758.txt` | ESP32 `/log` | G2 PASS: the Stages app's calibrate completing against the spoof with the real 442 + mfg-data reply. |

## Session 9 (2026-06-26, `sessions/session-09-zero-reset-onair-confirm.md`)

| File | Device | What it is |
|---|---|---|
| `G-zero-reset-onair-pass-20260626-0651.txt` | ESP32 `/log` | The zero-reset forwarded to the real Assioma on air: the app's calibrate → firmware `0x0C` → Assioma `200c01ffff` SUCCESS (a real zero, not cosmetic). |

## Session 13 (2026-07-26, `sessions/session-13-qz-obc-consumer-and-sb20-buttons.md`)

| File | Device | What it is |
|---|---|---|
| `SNIFF-session13-coldstart-qz-only.pcap` | bike (nRF sniffer) | Cold start with qz as the sole consumer — the *healthy*-telemetry half of the #288 A/B pair. |
| `SNIFF-session13-sb20-app-wake-20260726.pcap` | bike | Degraded telemetry, then the Stages app connecting and "waking" it (29,339 packets) — the other half of the #288 pair. |
| `SNIFF-session13-buttons.pcap` | bike (`0c46be60`) | The handlebar-button frames: the `0x01` held-stream, the rare `0x03` commit and the `0x04`/`0x08` terminators behind qz PR #4850. |
| `SNIFF-session13-phaseD.pcap` | bike | Phase D of the session (see the session doc §Captures). |
| `session13-qz-g1-buttons.log.gz` | qz (`--log`) | The authoritative button-behaviour record for G1: which press produced which qz action, including the dropped LEFT-down. |

## Ride 2026-09-27 — Peloton class with qz driving (`sessions/ride-20260927-peloton-qz.md`)

| File | Source | What it is |
|---|---|---|
| `QZ-osc-peloton-20260927.jsonl.gz` | qz OSC feed (`scripts/qz_osc_capture.py`) | **A whole Peloton class as qz saw it**: 2609 packets over 43.5 min at exactly 1.00 Hz, 41 fields (`/QZ/Watts`, `/QZ/Cadence`, `/QZ/Resistance`, `/QZ/PowerZone`, `/QZ/TargetPowerZone`, …). Avg 256 W, max 621 W, 944 kcal. Recorded with **zero BLE contention** — qz kept every link to the bike. **Two known limits:** it carries the *rider*, not the *prescription* (qz's Peloton class fields never reach OSC), and 1 Hz misses transients (621 W logged vs 746 W on qz's own tile). **gzipped** (3.5 MB raw → 159 KB) per the "small enough and worth committing" rule in `.gitignore`. |

> The head unit's 44-minute soak from the same ride is a soak, so per the rule at the bottom of this file it lives in `../perf/ride-soak-cyd-20260927.jsonl.gz`: 2644 samples, 2521 ok, **123 dropouts recorded as rows** (WiFi −78 dBm at the bike), **0 reboots**, heap 110 KB → flat 84.6 KB after settling. Answers "does a head unit survive a session" for the **WiFi/LVGL path only** — BLE was off by design.

## Ride 2026-11-30 — why the SB20 needs the real right crank (`sessions/ride-20261130-right-crank-dependency.md`)

Linux bike PC; board = the Guition (`Stages 62145`, BLE `28:84:85:49:4d:21`); app pairing `62145 : 4963`.
Times AEDT. Sniffer pcaps are `LINKTYPE_NORDIC_BLE`; parse with tshark (`pcap_sqlite.py`).

| File | Source | What it is |
|---|---|---|
| `SNIFF-rightcrank-20261130.pcap` | nRF sniffer, following **our board** `28:84:85:49:4d:21` | The whole session, 17:59:11–18:43:33 (47,482 records). Catches both **SB20 → board `CONNECT_IND`s** (18:02:08 and, after E2, 18:41:52), the board → Assioma connects, and the SB20 sending the board about 130–200 `SCAN_REQ` a minute **without connecting** while the right crank was asleep or out (17:59–18:02, 18:36–18:41). Only packets involving the board's address are kept, so the bike's probes of the right crank are not here. |
| `ride-20261130-rightcrank/status.jsonl` | board `/status`, 10 s poll (PC clock prefix) | 261 polls 17:58:26–18:43:24; 4 `ERR` rows = the board rebooting with the bike in E2. In = out on every workout poll. |
| `ride-20261130-rightcrank/log.txt` | board `/log`, 10 s poll (`=== <time>` blocks) | Raw ring-buffer dumps, duplicates kept (never edited). `[srv] connect from e4:aa:5a:d6:0e:d4`, `[prop fe02] write bfda1853`; no `[srv] disconnect` all session. |
| `ride-20261130-rightcrank/app-*.png` | Stages app screenshots | Paired (18:02), E1 riding with the right battery out (18:33), E2 `Searching…` + its ⓘ text (18:37–38), E3 Power meters screen (18:40), E4 reconnected (18:42), R restore (18:43). |
| `G-crank4963R-ble-adv-20261130.jsonl` | `06_capture_ble.py --adv-only` | E4: the right crank **`Stages 4963` at `E3:25:39:38:92:71`**, services `0x1818` + `d445fe01…`, no manufacturer data. Also the real left `Stages 62144` (`E8:CF:D8:D9:3A:20`) and a second bike `Stages Bike 0061`. |
| `SNIFF-crank4963R-adv-20261130.pcap` | nRF sniffer, following the right crank, 20 s at 18:45 | The right crank's **raw** `ADV_IND` (`020106 03031818 0c09"Stages 4963"`) and `SCAN_RSP` (`1107` + the 128-bit `d445fe01…`); the SB20 `SCAN_REQ`s it 4× while connected to our board. ⚠️ Also 1,232 packets on data access address `3de5b592` with `0x2F` CPS notifications whose hand-parsed timing is impossible — **unverified, run tshark before using**. |
| `SNIFF-crank4963R-recon-20261130.pcap` | nRF sniffer, following the right crank, from about 18:49:55 | Meant to wrap the GATT recon below (bike off), but **adverts only** (3,408 records): it caught **no** `CONNECT_IND` and no data although the laptop did connect at 18:50:21. Kept as the right crank's advert timeline before and after the connect. |
| `G-crank4963R-ble-recon-20261130.jsonl` | `06_capture_ble.py --address E3:25:39:38:92:71` (read-only) | The right crank's full GATT surface — **identical to the left crank's** (`G-crankL-ble-recon-20260617.jsonl`): SPM2, FW 1.8.2, CP Feature `0b030800`, location `00`, `d445fe01` service. Serial `20421194`, battery 68 %. 107 × `0x2F` CPS frames at 0 W. |
| `SNIFF-fakecrank4963-proof-20261130.pcap` | nRF sniffer, following the **PC's fake crank** `C5:B2:0F:AC:13:63` (19:05, bike off) | Desk proof for `scripts/fake_crank_advert.py --id 4963`: 420 `ADV_IND` and 123 `SCAN_RSP`, random static address, **byte-identical** to the real right crank's (`SNIFF-crank4963R-adv-20261130.pcap`); the controller answers other scanners' `SCAN_REQ`s with the scan response by itself. Not yet shown to the SB20 (session 15 G2). |

## Perf soaks

The soak-run JSONL files behind [`perf-results.md`](../perf-results.md) live in `../perf/`, not here.
