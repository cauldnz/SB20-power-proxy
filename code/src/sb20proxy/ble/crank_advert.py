"""Byte-faithful Stages crank advert + the raw HCI commands that put it on air.

Grounded in the real right crank (`Stages 4963`), sniffed 2026-11-30
(``findings/captures/SNIFF-crank4963R-adv-20261130.pcap``):

- ``ADV_IND`` (connectable, random static address):
  ``02 01 06`` flags · ``03 03 18 18`` CPS · ``0c 09 "Stages 4963"`` complete name
- ``SCAN_RSP``: ``11 07`` + the 128-bit Stages service ``d445fe01-d139-9a5d-6707-1cc6a58b6303``

The SB20 finds cranks by **active** scanning, so the scan response matters as much as the advert.
Used by ``scripts/fake_crank_advert.py`` to test, without firmware, whether advertising a crank id
is enough for the bike (session 15, gate G2).
"""

from __future__ import annotations

import struct

STAGES_SERVICE_UUID = "d445fe01-d139-9a5d-6707-1cc6a58b6303"
CPS_UUID16 = 0x1818
LEGACY_ADV_MAX = 31

# HCI LE controller commands (OGF 0x08), Core spec Vol 4 Part E §7.8
OGF_LE = 0x08
OCF_SET_RANDOM_ADDRESS = 0x0005
OCF_SET_ADV_PARAMS = 0x0006
OCF_SET_ADV_DATA = 0x0008
OCF_SET_SCAN_RSP_DATA = 0x0009
OCF_SET_ADV_ENABLE = 0x000A


def _ad(ad_type: int, value: bytes) -> bytes:
    return bytes([len(value) + 1, ad_type]) + value


def crank_name(crank_id: int) -> str:
    if not 1 <= crank_id <= 65535:
        raise ValueError(f"crank id must be 1..65535, got {crank_id}")
    return f"Stages {crank_id}"


def crank_adv_data(crank_id: int) -> bytes:
    """The ``ADV_IND`` payload a real Stages crank sends: flags, CPS UUID, complete name."""
    data = (
        _ad(0x01, b"\x06")
        + _ad(0x03, struct.pack("<H", CPS_UUID16))
        + _ad(0x09, crank_name(crank_id).encode("ascii"))
    )
    if len(data) > LEGACY_ADV_MAX:
        raise ValueError(f"advert is {len(data)} bytes, legacy max is {LEGACY_ADV_MAX}")
    return data


def crank_scan_rsp_data() -> bytes:
    """The ``SCAN_RSP`` payload: the complete list of 128-bit UUIDs (the Stages service)."""
    uuid_le = bytes.fromhex(STAGES_SERVICE_UUID.replace("-", ""))[::-1]
    return _ad(0x07, uuid_le)


def parse_random_static(mac: str) -> bytes:
    """``"C3:25:39:38:92:71"`` → 6 bytes little-endian (HCI order); must be random *static*."""
    parts = mac.replace("-", ":").split(":")
    if len(parts) != 6:
        raise ValueError(f"expected 6 octets, got {mac!r}")
    octets = bytes(int(p, 16) for p in parts)
    if octets[0] & 0xC0 != 0xC0:
        raise ValueError(f"{mac} is not a random static address (top two bits must be 11)")
    random_bits = int.from_bytes(octets, "big") & ((1 << 46) - 1)
    if random_bits in (0, (1 << 46) - 1):
        raise ValueError(f"{mac} is all zeros or all ones in its random part")
    return octets[::-1]


def default_address(crank_id: int) -> str:
    """A stable random static address per id, so repeated runs look like one device."""
    crank_name(crank_id)
    return f"C5:B2:0F:AC:{crank_id >> 8:02X}:{crank_id & 0xFF:02X}"


def interval_units(interval_ms: float) -> int:
    units = round(interval_ms / 0.625)
    if not 0x20 <= units <= 0x4000:
        raise ValueError(f"advertising interval {interval_ms} ms is outside 20 ms .. 10.24 s")
    return units


def hci_adv_params(interval_ms: float) -> bytes:
    """LE Set Advertising Parameters: connectable ``ADV_IND``, random own address, 3 channels."""
    u = interval_units(interval_ms)
    return struct.pack("<HHBBB6sBB", u, u, 0x00, 0x01, 0x00, b"\x00" * 6, 0x07, 0x00)


def hci_data_param(payload: bytes) -> bytes:
    """LE Set Advertising / Scan Response Data parameter: length byte + payload padded to 31."""
    if len(payload) > LEGACY_ADV_MAX:
        raise ValueError(f"payload is {len(payload)} bytes, max {LEGACY_ADV_MAX}")
    return bytes([len(payload)]) + payload.ljust(LEGACY_ADV_MAX, b"\x00")


def hci_command_sequence(
    crank_id: int, address: str, interval_ms: float
) -> list[tuple[str, int, bytes]]:
    """(label, OCF, params) for: stop, set address, set params, set data, set scan rsp, start."""
    return [
        ("advertising off", OCF_SET_ADV_ENABLE, b"\x00"),
        ("random address", OCF_SET_RANDOM_ADDRESS, parse_random_static(address)),
        ("advertising parameters", OCF_SET_ADV_PARAMS, hci_adv_params(interval_ms)),
        ("advertising data", OCF_SET_ADV_DATA, hci_data_param(crank_adv_data(crank_id))),
        ("scan response data", OCF_SET_SCAN_RSP_DATA, hci_data_param(crank_scan_rsp_data())),
        ("advertising on", OCF_SET_ADV_ENABLE, b"\x01"),
    ]


def hcitool_status(output: str) -> int | None:
    """The status byte of the Command Complete event in ``hcitool cmd`` output, or None if absent.

    hcitool prints the event parameters as hex after a ``> HCI Event: 0x0e`` line:
    ``01 06 20 00`` = 1 packet allowed, opcode 0x2006, status 0x00.
    """
    lines = output.strip().splitlines()
    for i, line in enumerate(lines):
        if line.startswith("> HCI Event: 0x0e") and i + 1 < len(lines):
            fields = lines[i + 1].split()
            if len(fields) >= 4:
                return int(fields[3], 16)
    return None
