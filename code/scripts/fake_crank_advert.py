#!/usr/bin/env python3
"""Advertise a byte-faithful Stages crank (advert + scan response) from a Linux PC. No GATT.

Answers session 15 gate G2 without firmware: is *advertising* the configured right-crank id enough
for the SB20 to connect to our board? The bytes are the real right crank's, sniffed 2026-11-30
(see ``sb20proxy.ble.crank_advert``).

Drives the controller with raw HCI commands through ``hcitool cmd``, so it needs root and a legacy-
advertising controller (the bike PC's Intel adapter is BT 4.2). Advertising is always switched off on
exit, including Ctrl-C.

    sudo .venv/bin/python scripts/fake_crank_advert.py --id 4963 --duration 300
    .venv/bin/python scripts/fake_crank_advert.py --id 4963 --dry-run   # print the commands only

⚠️ This puts a second "Stages <id>" on air. Never leave it running near a bike someone is riding.
"""

from __future__ import annotations

import argparse
import os
import subprocess
import sys
import time

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "src"))
from sb20proxy.ble.crank_advert import (  # noqa: E402
    OCF_SET_ADV_ENABLE,
    OGF_LE,
    crank_adv_data,
    crank_scan_rsp_data,
    default_address,
    hci_command_sequence,
    hcitool_status,
)


def hcitool_args(dev: str, ocf: int, params: bytes) -> list[str]:
    return ["hcitool", "-i", dev, "cmd", f"0x{OGF_LE:02x}", f"0x{ocf:04x}", *(f"{b:02x}" for b in params)]


def send(dev: str, label: str, ocf: int, params: bytes) -> None:
    out = subprocess.run(hcitool_args(dev, ocf, params), capture_output=True, text=True, timeout=10)
    status = hcitool_status(out.stdout)
    if status != 0:
        raise RuntimeError(f"{label}: HCI status {status!r}\n{out.stdout}{out.stderr}")
    print(f"  {label}: ok", file=sys.stderr)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--id", type=int, required=True, help="crank id to advertise, e.g. 4963")
    ap.add_argument("--address", help="random static address (default: stable per id, C5:B2:0F:AC:..)")
    ap.add_argument("--interval-ms", type=float, default=250.0,
                    help="advertising interval (default 250; the real crank's is estimated, not measured)")
    ap.add_argument("--duration", type=float, default=120.0, help="seconds to advertise (default 120)")
    ap.add_argument("--hci", default="hci0", help="controller (default hci0)")
    ap.add_argument("--dry-run", action="store_true", help="print the hcitool commands and exit")
    args = ap.parse_args()

    address = args.address or default_address(args.id)
    try:
        seq = hci_command_sequence(args.id, address, args.interval_ms)
    except ValueError as exc:
        ap.error(str(exc))

    print(f"advert   {crank_adv_data(args.id).hex()}", file=sys.stderr)
    print(f"scan rsp {crank_scan_rsp_data().hex()}", file=sys.stderr)
    print(f"address  {address} (random static), interval {args.interval_ms:g} ms", file=sys.stderr)
    if args.dry_run:
        for label, ocf, params in seq:
            print(f"# {label}\n{' '.join(hcitool_args(args.hci, ocf, params))}")
        return 0
    if os.geteuid() != 0:
        print("ERROR: raw HCI needs root; run with sudo (or --dry-run).", file=sys.stderr)
        return 2

    try:
        for label, ocf, params in seq:
            send(args.hci, label, ocf, params)
        print(f"advertising 'Stages {args.id}' for {args.duration:g} s (Ctrl-C stops)", file=sys.stderr)
        time.sleep(args.duration)
    except KeyboardInterrupt:
        pass
    finally:
        try:
            send(args.hci, "advertising off", OCF_SET_ADV_ENABLE, b"\x00")
        except Exception as exc:  # noqa: BLE001 - report, but never mask the original error
            print(f"WARNING: could not switch advertising off: {exc}", file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
