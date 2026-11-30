# Ride 2026-11-30 — why the SB20 still needs the real right crank (capture ride)

**Status: PLANNED (written 2026-11-30 while the owner drove home).**
**Outcome:** _(fill in after the ride)_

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

_(fill in during / after the ride: times, `/log` lines, app messages, screenshots, capture files)_

## 6. Retro

_(fill in after)_
