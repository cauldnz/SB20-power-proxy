# Ride 2026-11-30 — why the SB20 still needs the real right crank (capture ride)

**Status: ✅ DONE (2026-11-30).**
**Outcome:** The right crank matters **only while the bike connects**. With its battery pulled mid-ride the
bike stayed connected and kept taking power (E1). After a power cycle with it still out, the bike scanned
our board for 5.5 minutes and never connected (E2), then connected **within seconds** of the right crank
waking (E4). The app has **no single-crank setting** (E3). The sniffer shows the bike finds cranks by
**active BLE scanning** and keeps scan-requesting the right crank after it has connected. The right crank's
raw advert and scan response are captured. Per §4 this points to an **advert-only second identity**
(`Stages 4963`, byte-faithful advert + scan response, no power — the owner wants L/R balance to keep coming
from the Assioma). Open: whether the bike ever *connects* to the right crank (§5 bonus, needs tshark).

> **Opportunistic, low-impact.** The owner is riding a normal workout tonight. The ride is the
> capture. Everything before the workout is about 3 minutes of setup; everything after it is an
> optional block of 5 to 10 minutes that can be stopped at any point. Format follows
> [`ride-20260927-peloton-qz.md`](ride-20260927-peloton-qz.md); rules from [`PLAYBOOK.md`](PLAYBOOK.md).

## 0. The problem, and what we already know

**Symptom (owner, 2026-11-30):** with the real **left** Stages crank's battery out, the board reads both
Assioma pedals fine and the SB20 takes its power, but the bike **still needs the real right Stages
crank awake**.

**This is a known rule, not a new bug.** Sessions 8 and 9 established it
([`decisions.md`](../code/findings/decisions.md) 2026-06-25 and 2026-06-26;
[`forward-plan.md`](../code/findings/forward-plan.md) §12):

- In the Stages app's **two-id (L/R) configuration**, the SB20 needs **both** configured crank ids
  findable on air. An absent L or an absent R gives "pairing failed", and the bike drops our board
  (`[srv] disconnect reason=531`) and does not retry.
- With both findable, the bike **connects only to our board** and **never connects to the real right
  crank**. The right crank kept advertising the whole time (session 8, 07:10 scan). Its id only has to be
  *findable*, and its power is not double-counted.

**What has never been measured**, and what this ride is for:

| # | Open question | Why it decides the fix |
|---|---|---|
| Q1 | Is the right crank needed **only at pairing/connect time**, or **for the whole ride**? | If only at connect, the fix only has to cover a short window, and a dying right crank mid-ride is harmless. |
| Q2 | Does the bike only **scan** for the right crank (advert, maybe a scan request), or does it **connect** to it at any point? | If advert-only, our board can satisfy it by **also advertising the right id** with no GATT behind it. If it connects, we need a second working peripheral. |
| Q3 | **What exactly does the right crank advertise** (name, service UUIDs, manufacturer data, scan response)? | A second advert must be byte-faithful. We have the **left** crank's advert on file but **never the right's** (`captures/README.md` has no `4963` BLE recon). |
| Q4 | Does a **known** right id that is **offline** (battery out) fail the same way as an **unknown** id? | Forward-plan §12's queued "battery-out variant". Separates "id unknown" from "id not on air". |
| Q5 | Does the app have a **single-crank / "Stages Bike as source"** setup that drops the both-findable rule? | PedalSmart's native dead-crank path (decisions 2026-06-27). Session 8 found no single-sided option on the *pairing* screen, but nobody has looked for a power-source setting. If it exists it may need **no firmware change**. |
| Q6 | **Who refuses** — the app or the bike? | Still open since session 9. Decides whether the workaround lives in firmware or in the setup steps. |

## 1. Pre-flight (at the desk, before going to the bike — about 3 minutes)

1. **Clear the bench of Stages advertisers** (PLAYBOOK pre-flight): no other head unit or `fake_meter.py` /
   `fake_crank.py` advertising a `Stages …` name, no nRF at an empty source filter (#404/#405), and **no
   board with a bound FTMS trainer or a loaded workout** going near the bike. A stray `Stages` advert is
   exactly the variable we are measuring.
2. **Write down the current app crank ids** (L should be the board's id, e.g. `Stages 91676`; R `4963`) and
   the board's `/status` identity. These are tonight's restore values.
3. **Start the WiFi recorder on the desk PC** (zero rider effort; it only does HTTP GETs every 10 s, which the
   6-hour soak showed the board tolerates). Use the board's IP if `sb20proxy.local` doesn't resolve on Windows
   (the OTA notes used `192.168.1.6`).

   ```powershell
   $h="http://sb20proxy.local"; $d="$HOME\sb20cap\ride-$(Get-Date -f yyyyMMdd-HHmm)"; mkdir $d -Force | Out-Null
   while($true){ $t=Get-Date -f o
     try{ "$t $((Invoke-WebRequest "$h/status" -TimeoutSec 4 -UseBasicParsing).Content)" | Add-Content "$d\status.jsonl" }catch{ "$t ERR $($_.Exception.Message)" | Add-Content "$d\status.jsonl" }
     try{ "=== $t`n$((Invoke-WebRequest "$h/log" -TimeoutSec 4 -UseBasicParsing).Content)" | Add-Content "$d\log.txt" }catch{}
     Start-Sleep 10 }
   ```
   `/log` is a 120-line ring with no timestamps, so a 10 s poll with the PC's clock is what dates each
   `[srv] connect` / `[srv] disconnect reason=` line. Duplicates are removed afterwards.
4. **Optional, only if the nRF dongle reaches the bike** (sniff **before** the bike powers up — the session-6
   lesson): follow **our board's** MAC, not the SB20's, because the bike is the central that connects to it.
   The sniffer also records the advertising channels before the connection, which is where any scan request
   from the bike to the right crank's address would appear (Q2).
   ```powershell
   cd code; .venv\Scripts\python scripts\sniff_ble.py --device <BOARD-MAC> --output findings\captures\SNIFF-rightcrank-20261130.pcap --duration 5400
   ```
   Skip this if it means carrying a laptop downstairs. The WiFi recorder alone answers Q1 and Q4.

## 2. The ride — do nothing different

Power the bike up and pair **exactly as you normally do** (right crank awake). Ride the workout. The only
thing to note: **the time you first pedalled and roughly when the bike showed power.** That gives the
pairing window in the recorder's timeline (Q1).

## 3. After the workout — optional experiments, in order, stop whenever you like

Each step is independent and has its own way back. Say the **time** out loud or in chat at each step so it
lines up with the recorder.

| # | Do | Watch | Answers | Cost |
|---|---|---|---|---|
| E1 | Still paired, **pull the right crank's battery**, then pedal easy for 2 minutes | Does SB20 power keep coming? Does `/log` show `[srv] disconnect`? | **Q1**: pairing-only vs needed throughout | ~2 min, one coin-cell cover |
| E2 | Battery still out: **power-cycle the bike** (or re-pair from the app), pedal to wake the Assiomas | App message; does `/log` show any `[srv] connect from …`? | **Q4**: offline known id vs unknown id. Expected to fail like session 9 | ~2 min |
| E3 | Battery still out: in the Stages app look for **any single-crank / power-source / "Stages Bike" setting** (not the L/R pairing screen). Screenshot what exists. If there is one, select it and retry the pairing | Does the bike pair to the board alone? | **Q5** | ~3 min, menus only |
| E4 | **Put the battery back**, pedal the right crank to wake it, leave it **unconnected** | Run the right-crank advert capture below for 30 s | **Q3** | ~1 min |
| R | **Restore**: battery in, app ids back to the values written down in pre-flight step 2, confirm the bike shows power | — | — | — |

**E4 capture (desk PC, advert only, no connection, so it cannot disturb a pairing):**
```powershell
cd code; .venv\Scripts\python scripts\06_capture_ble.py --name "Stages 4963" --adv-only --duration 30 --output findings\captures\G-crank4963R-ble-adv-20261130.jsonl
```
If the desk PC can't hear the bike, nRF Connect on the phone can show the same advert: screenshot the raw
advertising data and the scan response for `Stages 4963`.

Then **stop the recorder** (Ctrl-C) and leave the folder where it is. I'll pick it up and commit the
captures.

## 4. What each result means — the fix decision tree

| If… | Then the fix is… |
|---|---|
| **E3 finds a single-crank mode that pairs the board alone** | **No firmware.** Document the setup steps, make them the default path in onboarding, ship. |
| E1: power **keeps flowing** with the right battery out (needed only at connect) **and** the sniff shows no connect to the right crank | **Advert-only second identity:** the board also advertises a byte-faithful `Stages <R id>` (from E4's capture), with no GATT, at least during the bike's connect window. Smallest firmware change; NimBLE on the C3 can run a second legacy advertising set or alternate the two adverts. |
| E1: power **stops** when the right crank goes | The bike checks the right crank throughout, so the second identity has to be **always on** — same change, held for the whole ride. Check that it doesn't cost the meter link (coex). |
| The sniff shows the bike **connecting to** the right crank | We need a **second real peripheral** (the original "2nd phantom-right" plan): a minimal CPS server under the right id. Bigger change; design from that capture. |
| E2 **pairs** with the battery out (offline known id is fine) | The rule is about *unknown* ids only. The practical fix is just "configure it once with the right crank awake". Cheapest outcome after E3. |

Whatever wins gets a ROADMAP item and its own desk slice per [`DEV-PLAYBOOK.md`](../DEV-PLAYBOOK.md):
codec/advert bytes from the committed capture, host tests, then a short pairing-only bike check.

## 5. Actual

**Rig.** Run from a **Linux PC** next to the bike, not the Windows desk PC, so §1's PowerShell became
bash. Times are local (AEDT, +11:00). Recorder times are the PC clock. Sniffer times are anchored to the
board's first `[srv] connect` (18:02:08 sniffer, seen in the 18:02:12 `/log` poll), so they carry a
few seconds of slack. Captures are indexed in
[`code/findings/captures/README.md`](../code/findings/captures/README.md) under this ride.

**Pre-flight** ✅
- `code/.venv` present. The nRF dongle was at `/dev/ttyACM0`, already running sniffer firmware, and the
  user is in `dialout`, so no sudo was needed. Nothing was installed under any Linux Wireshark extcap path,
  but the makerdiary checkout had it: `--extcap-dir ~/repos/nrf52840-mdk-usb-dongle/tools/ble_sniffer/extcap`.
  `sniff_ble.py --scan-only` worked first time. No Wireshark is needed for `sniff_ble.py`.
- No `fake_crank.py` / `fake_meter.py` running, and no `Stages …` advertiser on air before the board came up.
- **Board: the Guition** (owner: ridden on the bike for several rides). The 0.96″ C3 `10:B4:1D:BA:C9:0C`
  stayed off; it is the degrading-flash unit (`decisions.md` 2026-07-29).
- `/status` at 17:58:01: `version 0.1.1`, `build_sha 372977cbb`, `identity "Stages 62145"`
  (`identity_default false`), `mode spoof`, source pinned to `e6:20:90:8c:f3:fe` (`ASSIOMA17039L`),
  filter `CAULDT9H`. IP `192.168.1.222`; it answers to **`sb20proxy-guition.local`**, not
  `sb20proxy.local` (§1 assumed the C3). BLE advertising address **`28:84:85:49:4d:21`** (base MAC + 1).
- **Restore values** (app, [screenshot](../code/findings/captures/ride-20261130-rightcrank/app-1802-paired-62145-4963.png)):
  `Stages 62145 : 4963`, Pair with Bluetooth **on**, crank length `-- mm`.

**Captures** ✅
- Recorder (bash `curl` loop, 10 s) from 17:58:26 to 18:43:24: 261 polls, 4 `ERR` (all during E2's
  reboot).
- Sniffer following `28:84:85:49:4d:21`. ⚠️ The first start was silently capped at 3600 s by
  `sniff_ble.py`'s `--max-duration` default, so it would have stopped mid-session. Caught a minute in,
  before the bike was on. Restarted at 17:59:11 with `--max-duration 5400`. The 1-minute, adverts-only
  partial was set aside and not committed. Stopped at 18:43:33: 47,482 records, clean end of file.

**Pairing and workout (§2)** ✅
- About 17:59: bike powered on. From 17:59 to 18:01 the **SB20 sent the board about 130 `SCAN_REQ` a
  minute without connecting**.
- About 18:02: rider started pedalling, which wakes the Assioma and the right crank.
  18:02:00 board → Assioma `CONNECT_IND`. **18:02:08 SB20 → board `CONNECT_IND`**.
  `/log`: `[srv] connect from e4:aa:5a:d6:0e:d4`, then `[prop fe02] write bfda1853`.
- 18:02 to 18:30: one connection the whole workout, no `[srv] disconnect`. In equals out on all 164
  polls; max 356 W, mean of non-zero polls 152 W. Board RSSI −36 to −44 dBm.
- Free heap stepped **58 KB → 34 KB at about 18:05**, then held flat (low 32.2 KB). The cause is not
  established; a one-off allocation is likely given the flat line, not shown.

**E1: right battery out, still paired, 2 minutes** ✅ (Q1)
- 18:32:22 battery out; easy pedalling to 18:34:35. Still connected, no disconnect, 90–235 W forwarded.
  App at 18:33: 153 W, 60 rpm, LR 42:58
  ([screenshot](../code/findings/captures/ride-20261130-rightcrank/app-1833-E1-ride-battery-out.png)).
  The sniffer saw the board's link carry data every minute of the window.
- ⇒ **Needed at connect only, not for the ride.** n = 1, 2 minutes.

**E2: right battery out, power-cycle the bike** ❌ as expected (Q4)
- About 18:35:20: bike power-cycled, and the rider also restarted the Stages app.
- ⚠️ **The board is powered from the bike, so it rebooted too.** `/status` was silent 18:35:27–18:36:19,
  and uptime was 12.8 s at 18:36:33. 18:36:27 board → Assioma reconnected.
- 18:36 to 18:41: **SB20 → board `SCAN_REQ` at 84–197 a minute, no `CONNECT_IND` for about 5.5 minutes.**
  The reboot does not explain this, because the board was back and advertising, and the bike was plainly
  hearing it.
- App at 18:37: `Stages 62145 : 4963 — Searching…`. The ⓘ said, in short, that Stages meters sleep after
  5 minutes of inactivity, and "searching" means they are asleep, out of battery or programmed wrongly;
  check the ANT IDs and batteries
  ([1](../code/findings/captures/ride-20261130-rightcrank/app-1837-E2-searching.png),
  [2](../code/findings/captures/ride-20261130-rightcrank/app-1838-E2-info.png)).
- ⇒ **A known right id that is offline fails exactly like an unknown id.**

**E3: look for a single-crank or power-source setting** ❌ (Q5)
- 18:40: the Power meters screen has only the L:R id pair, crank length and the **"Pair with Bluetooth"**
  toggle ([screenshot](../code/findings/captures/ride-20261130-rightcrank/app-1840-E3-power-meters-screen.png)).
  The rider found nothing anywhere else.
- Owner: turning the toggle off makes the bike pair over ANT+. Not tried: the board has no ANT+ radio, so
  the bike would lose our left crank as well.
- ⇒ **No fix that needs only app settings.**

**E4: right battery back in, capture its advert** ✅ (Q3)
- About 18:41:45 battery in, cranks turned. **18:41:52 SB20 → board `CONNECT_IND`**; the app showed
  `Connected` at 18:42 ([screenshot](../code/findings/captures/ride-20261130-rightcrank/app-1842-E4-connected.png)).
  That is the second time tonight the bike connected to the board within seconds of the right crank waking.
- 18:41:28: an unknown central `04:e4:b6:4c:7c:67` sent our board a `CONNECT_IND`. It never appeared in
  `/log`. It sent `SCAN_REQ`s to our board and to many other devices all evening. Unexplained, possibly
  the phone.
- 18:42:03–33, `06_capture_ble.py --adv-only`: the right crank is **`Stages 4963` at
  `E3:25:39:38:92:71`**, with services `0x1818` and `d445fe01-d139-9a5d-6707-1cc6a58b6303`, and no
  manufacturer data. Also on air:
  - the real left crank `Stages 62144` at `E8:CF:D8:D9:3A:20`, woken by the crank turn; its battery is still in;
  - a second bike, `Stages Bike 0061` at `F5:61:A3:4F:CB:47`.

**R: restore** ✅ 18:43. Battery in, ids unchanged all night (`62145 : 4963`), app 127 W, 55 rpm, LR 49:51
([screenshot](../code/findings/captures/ride-20261130-rightcrank/app-1843-R-restore-power.png)).
No firmware was flashed and no board setting was changed.

**Bonus: raw right-crank advert** ✅ (Q3, Q2 partial)
- 18:45:10, 20 s, passive `sniff_ble.py --device E3:25:39:38:92:71`
  (`SNIFF-crank4963R-adv-20261130.pcap`). The bytes, with a random static address:
  - `ADV_IND`: `02 01 06` · `03 03 18 18` · `0c 09 53 74 61 67 65 73 20 34 39 36 33` — flags, CPS `0x1818`,
    complete name `Stages 4963`.
  - `SCAN_RSP`: `11 07 03 63 8b a5 c6 1c 07 67 5d 9a 39 d1 01 fe 45 d4` — the complete 128-bit list, i.e.
    the Stages `d445fe01…` service.
- **The SB20 sent the right crank 4 `SCAN_REQ`s in those 20 s while it was connected to our board.**
- ⚠️ **Unverified lead, not a finding.** The same file has 1,232 packets on one data-channel access
  address `3de5b592`, including ATT notifications on handle `0x0010` carrying a Stages `0x2F` CPS frame
  (`2f 00 00 00 64 2f 35 7b 00 13 76`, 0 W). That suggests the right crank was in a connection with
  *something*. But the hand-parsed timing is impossible: 873 connection events inside 0.1 s of air time.
  Stopped there, per the playbook's "never hand-parse Nordic pcaps". It needs `tshark` at the desk before
  anyone leans on it. If real, it also weakens session 8's "kept advertising, so not connected".

**Post-ride: right-crank GATT recon, bike off** ✅ (owner's idea)
- 18:49–18:51, bike powered off, rider spinning. The sniffer followed `E3:25:39:38:92:71` from about
  18:49:55 (`SNIFF-crank4963R-recon-20261130.pcap`). Then a read-only `06_capture_ble.py --address
  E3:25:39:38:92:71 --duration 60`, with no control-point writes. Connected 18:50:21, disconnected 18:51:04.
- ⚠️ That sniff holds **adverts only**: no `CONNECT_IND` and no data, although the laptop really did
  connect. So the sniffer can miss a connection to a followed device. That also makes the bonus sniff's
  `3de5b592` packets (data with no `CONNECT_IND` seen) more doubtful.
- **The right crank's GATT surface is identical to the left crank's**
  (`G-crankL-ble-recon-20260617.jsonl`): the same services and characteristics with the same properties.
  - GAP and GATT services;
  - DIS: `Stages Cycling` / `SPM2` / FW `1.8.2`;
  - battery;
  - CPS: `2A63` notify, `2A65` = `0b030800`, `2A5D` = `00`, `2A66` indicate+write;
  - Nordic DFU `fe59`/`8ec90003`;
  - `d445fe01` with `fe02` notify+write and `fe03` notify.
- It differs only in serial `20421194` (left: `11821518`) and battery **68 %** (left read 12 % in June).
- 107 CPS notifications, all `2f 00 00 00 ca 16 3c 32 00 02 9e` (0 W): the same `0x2F` 11-byte frame the
  board sends.
- ⇒ If the bike ever needs a *connectable* right crank, the board's existing left-crank emulation
  (`BleCrankPeripheral`) already matches this surface apart from the name and serial.

**Owner decisions made during the session**
- **L/R balance keeps coming from the Assioma** via the left crank's balance field. It already shows in
  the app: 42:58 at 18:33, 49:51 at 18:43. So a spoofed right crank only needs to be **findable** and
  carries no power. That also removes any risk of the bike adding L and R.

### §4 applied: which fix the data points to

| §4 row | Result | Verdict |
|---|---|---|
| E3 single-crank mode | none exists | ✗ not available |
| E1 power keeps flowing, no connect to the right crank | power kept flowing ✅. Board-side: the SB20 never needed the right crank once connected. Air-side: unresolved, see the bonus lead | **← points here** |
| E1 power stops | did not happen | ✗ |
| Sniff shows the bike connecting to the right crank | not shown; the bonus lead may say otherwise and needs tshark | open |
| E2 pairs with battery out | it did not | ✗ |

**Leading fix: the advert-only second identity.** The board also advertises `Stages <R id>` with the
**exact** right-crank `ADV_IND` and **`SCAN_RSP`** above. A scan response is required because the bike scans
actively. No GATT power is needed. Two refinements from tonight's data:
- **Keep it on for the whole ride, not just the connect window.** The bike keeps scan-requesting the right
  crank after it has connected. Its behaviour if that advert disappears mid-ride was only seen with the real
  crank (E1: fine), so an always-on advert is the safe default. Check its coex cost on the Guition and the C3.
- **This is BLE, not ANT+,** with the toggle on: the bike's `SCAN_REQ`s to both cranks are BLE.

Confidence: **medium**. E1 is n = 1. E2 carries an extra variable (the board rebooted). Whether the bike
connects to the right crank is not settled.

**Cheapest next test, no firmware:** with the right battery out, advertise those exact bytes from the
Linux PC (BlueZ) under a random static address and see whether the bike pairs to the board. If it does,
the advert-only design is proven before any firmware is written. If it does not, run tshark on the bonus
pcap and sniff the right crank's connection (start the sniffer on `E3:25:39:38:92:71` *before* the bike
powers up).

## 6. Retro

- **Went well.**
  - A Linux PC stood in for the Windows bike machine with no installs: the venv was there, the dongle was in
    `dialout`, and the makerdiary extcap worked via `--extcap-dir`.
  - Rider attention was about 3 minutes before the workout plus 11 minutes after (18:32–18:43). Every
    physical step had one instruction and a timestamp.
  - The sniffer caught **both** bike → board `CONNECT_IND`s and the bike's `SCAN_REQ` pattern. That is the
    evidence the §1 plan called optional, and it is what turned Q2 from a guess into "active scanning".
- **Went wrong, slow or confusing (with root cause).**
  - `sniff_ble.py` silently clamps `--duration` to `--max-duration` (3600 s). A 5400 s request printed
    "3589s left" and nothing else. Caught only because the progress line was read.
  - `sniff_ble.py` looks for SnifferAPI in Windows paths only, so every Linux run needs `--extcap-dir`.
  - There is no `tshark` on the Linux PC. I tried to install it mid-session (`sudo apt install`) and the
    permission was refused. That led to hand-parsing the pcaps: fine for advert bytes, wrong for connection
    timing (the bonus lead).
  - The plan assumed `sb20proxy.local` (the C3's hostname). The Guition is `sb20proxy-guition.local`.
    `BOARDS.md` on `main` did list the Guition, its hostname and its IP. The agent read a stale branch's copy
    during pre-flight, which is one reason picking the board took several minutes. Corrected in the
    follow-up PR.
  - The board is powered from the bike, so E2's power cycle also rebooted the board. One more variable in E2.
  - Pre-flight spent several minutes on *which board*, because the docs disagreed with the owner's
    practice: the decisions log records the C3 as the ride board, while the owner has ridden the Guition
    for several rides.
- **Planned vs actual.**
  - Pre-flight: planned about 3 minutes plus a 10-minute budget. Actual: in budget, from starting the
    checks to the board up at 17:58.
  - Workout: 18:02–18:30, as planned.
  - Optional block: planned 5–10 minutes. Actual 11 (18:32–18:43), plus a 20 s bonus sniff that needed no
    rider action.
  - Write-up: from 18:45.
- **Changes before the next session.**
  1. `sniff_ble.py`: fail or warn loudly when `--duration` > `--max-duration`, and look for the extcap in
     the makerdiary checkout and the Linux extcap paths by default.
  2. Pre-stage `tshark` on the Linux bike PC. This needs the owner's OK to install.
  3. In `BOARDS.md`, mark the Guition as the ride board, record its BLE address (base + 1) and that it is
     powered from the bike, and fix its setup SSID to `Setup-4D20`. Pre-flight reads docs from
     `origin/main`, not from whatever branch is checked out.
  4. Session plans name the board's hostname and note whether the board is powered from the bike.
  5. Folded into `PLAYBOOK.md`: a long sniff needs `--max-duration`, and `sniff_ble.py` works on Linux
     with `--extcap-dir`.
- **Next gate and the desk work before it.** The firmware-free advert test above: a small BlueZ
  advertiser for the captured bytes, desk-proven against `sniff_ble.py` (the sniffer must show the same
  `ADV_IND`/`SCAN_RSP` bytes as the real crank) before the rider is involved. Then tshark on the bonus
  pcap. Firmware only after both.
