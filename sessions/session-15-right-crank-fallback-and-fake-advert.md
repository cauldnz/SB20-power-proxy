# Session 15 — does the right crank stand in alone, and can a fake right advert satisfy the bike?

**Status: PLANNED (2026-11-30). Not READY until the desk prerequisites in §1 are ✅.**
**Outcome:** _(fill in after the ride)_

> Follows [`ride-20261130-right-crank-dependency.md`](ride-20261130-right-crank-dependency.md). That ride
> showed the SB20 needs the configured right crank **findable while it connects**, and found by **active
> BLE scanning**. Two designs are still in play, and this session decides between them with about
> 10–15 minutes of rider time. Rules: [`PLAYBOOK.md`](PLAYBOOK.md).

## 0. The question, and the competing hypotheses

| # | Hypothesis | Evidence for | Evidence against | Test |
|---|---|---|---|---|
| H1 | **The rule is symmetric:** if either configured crank is missing, the bike connects to nothing | Session 9: L = `42146` (never existed) + real R → "pairing failed"; 2026-11-30 E2: real R offline → no connect for 5.5 min | — | G1b fails |
| H2 | **The cranks work independently:** with the left battery out, the bike connects to the right crank alone and doubles it | A Stages owners' group reply (Craig Statchuk, 2024-10-02): "take the battery out of the left crank allowing the right crank to take over … it should automatically connect to the right crank and double its readings" | Worded as "should", may not be first-hand; session 9's left-missing case failed (but with an id that never existed, not a real crank with its battery out) | G1b passes |
| H3 | **The bike connects to the right crank as well as the left in normal use** | A 20 s sniff of the right crank showed data-channel `0x2F` CPS frames (unverified: impossible hand-parsed timing) | Session 8 saw the right crank keep advertising; the board side never needed it once connected | G1a sniff |

If H2 holds, the product may not need a second identity at all (the board could pose as the crank the
bike falls back to). If H1 holds, the advert-only second identity ([`decisions.md`](../code/findings/decisions.md) 2026-11-30) is the fix,
and G2 proves it without firmware.

## 1. Desk prerequisites (must be ✅ before the rider is involved)

- [ ] **tshark on the bike PC** (owner installs: `sudo apt install tshark`). Every sniff below is read with
      tshark / `pcap_sqlite.py`, never by hand.
- [ ] **`sniff_ble.py` fixes merged:** warns or fails when `--duration` > `--max-duration`, and finds the
      makerdiary extcap on Linux without `--extcap-dir`.
- [ ] **PC fake-advert tool merged and sniffer-proven:** it advertises the right crank's captured
      `ADV_IND` and `SCAN_RSP` byte for byte (from `SNIFF-crank4963R-adv-20261130.pcap`), shown by a sniff
      of the tool itself.
- [ ] **The H3 lead read with tshark:** `SNIFF-crank4963R-adv-20261130.pcap` — is `3de5b592` a real
      connection, and to whom? Could settle H3 before the ride.
- [ ] Board on `main`-current firmware, `/status` reachable at `sb20proxy-guition.local`. **The Guition is
      powered from the bike** — every bike power cycle reboots it.

**Restore values (as of 2026-11-30):** app `Stages 62145 : 4963`, "Pair with Bluetooth" on, crank length
`-- mm`; both real crank batteries in; board BLE on (`ble_off: false`), identity `Stages 62145`.

## 2. Gates (in order; about 3–4 minutes each; stop at any point)

Each gate: power-cycle the bike so the sniffer sees the connection set up. Start every sniff **before**
the bike powers on, with `--max-duration` set.

| Gate | Setup | Do | Pass / fail | Sniff (follow) |
|---|---|---|---|---|
| **G1a** control | Board parked: `POST /ble/off` (agent, from the PC). App → `62144 : 4963` (the real pair). Both crank batteries in. | Power-cycle the bike, pedal. | Expect `Connected`, power shown. Records whether the bike *connects* to the right crank in normal use (H3). | right crank `E3:25:39:38:92:71` |
| **G1b** ⭐ | As G1a, then **pull the real left battery**. | Power-cycle the bike, pedal. | **H2 passes** if the app shows `Connected` and power ≈ 2× the right crank's. **H1 holds** if it sits at `Searching…`. | right crank |
| **G2** (only if G1b fails) | Board back on: `POST /ble/on`, wait ~25 s for `/status`. App → `62145 : 4963`. **Right battery out.** PC fake-advert tool running as `Stages 4963`. | Power-cycle the bike, pedal. | **Pass:** `/log` `[srv] connect from e4:aa:5a:d6:0e:d4` and the bike shows power — the advert-only design works. **Fail:** `Searching…` → the bike needs more than an advert (read the sniff for a `CONNECT_IND` to the fake). | our board `28:84:85:49:4d:21` |
| **R** restore | Batteries in, app → `62145 : 4963`, `POST /ble/on` if still parked, fake-advert tool stopped. | Pedal. | Bike shows power. | — |

**Fallbacks.** If G1a does not pair, the bike or app has changed since 2026-11-30 — stop, capture `/log` and
the app message, restore. If G2's tool is not seen by the sniffer, stop the gate: never debug the tool on
the rider's clock.

## 3. Actual

_(fill in during / after: times, app messages, `/log` lines, capture files)_

## 4. Retro

- Went well:
- Went wrong / slow / confusing (+ root cause):
- Planned vs actual (per section, from the timestamps; + the delta & why):
- Changes to make before next session (process / run-sheet / tooling):
- Next gate + desk work that must precede it:
