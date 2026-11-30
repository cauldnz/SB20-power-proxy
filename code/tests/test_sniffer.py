"""Headless nRF-Sniffer address helpers (the pure half of scripts/sniff_ble.py).

The SnifferAPI serial I/O is the hardware seam; here we pin the address parsing +
the device-match predicate that decides which advertiser the sniffer follows.
"""

from __future__ import annotations

import os

import pytest

from sb20proxy.ble.sniffer import (
    address_matches,
    check_duration,
    extcap_candidates,
    format_mac,
    parse_mac,
)

SB20 = "E4:AA:5A:D6:0E:D4"  # the real bike, per findings/nrf-sniffer.md


def test_parse_mac_accepts_separators_and_case():
    want = [0xE4, 0xAA, 0x5A, 0xD6, 0x0E, 0xD4]
    assert parse_mac(SB20) == want
    assert parse_mac("e4:aa:5a:d6:0e:d4") == want
    assert parse_mac("E4-AA-5A-D6-0E-D4") == want
    assert parse_mac(" E4.AA.5A.D6.0E.D4 ") == want


@pytest.mark.parametrize("bad", [
    "E4:AA:5A:D6:0E",            # only 5 octets
    "E4:AA:5A:D6:0E:D4:99",      # 7 octets
    "E4:AA:5A:D6:0E:GG",         # non-hex
    "E4:AA:5A:D6:0E:1FF",        # out of range
    "",
])
def test_parse_mac_rejects_bad(bad):
    with pytest.raises(ValueError):
        parse_mac(bad)


def test_format_mac_ignores_type_byte():
    # the sniffer's 7-int list (6 MAC bytes display-order + address-type) -> MAC string
    assert format_mac([0xE4, 0xAA, 0x5A, 0xD6, 0x0E, 0xD4, 0]) == "e4:aa:5a:d6:0e:d4"
    assert format_mac([0xE4, 0xAA, 0x5A, 0xD6, 0x0E, 0xD4, 1]) == "e4:aa:5a:d6:0e:d4"


def test_format_mac_rejects_short():
    with pytest.raises(ValueError):
        format_mac([0xE4, 0xAA, 0x5A])


def test_address_matches_is_case_insensitive_and_type_agnostic():
    addr_public = [0xE4, 0xAA, 0x5A, 0xD6, 0x0E, 0xD4, 0]
    addr_random = [0xE4, 0xAA, 0x5A, 0xD6, 0x0E, 0xD4, 1]
    assert address_matches(addr_public, SB20)
    assert address_matches(addr_random, "e4:aa:5a:d6:0e:d4")
    # a different device must not match
    assert not address_matches([0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0], SB20)
    # malformed inputs are a clean False, never a raise
    assert not address_matches([0xE4, 0xAA], SB20)
    assert not address_matches(addr_public, "not-a-mac")


def test_check_duration_refuses_more_than_the_ceiling():
    # 2026-11-30: a 5400 s request was silently clamped to the 3600 s default and would have
    # stopped mid-ride. It must now be refused, naming the flag that fixes it.
    assert check_duration(5400, 5400) == 5400
    assert check_duration(12, 3600) == 12
    with pytest.raises(ValueError, match="--max-duration 5400"):
        check_duration(5400, 3600)
    with pytest.raises(ValueError):
        check_duration(0, 3600)


def test_extcap_candidates_explicit_first_then_windows_then_linux_then_makerdiary():
    home = os.path.join(os.sep, "home", "rider")
    got = extcap_candidates("/x/extcap", r"C:\Users\r\AppData\Roaming", r"C:\Program Files", home)
    assert got[0] == "/x/extcap"
    assert got[1] == os.path.join(r"C:\Users\r\AppData\Roaming", "Wireshark", "extcap")
    assert os.path.join(home, ".config", "wireshark", "extcap") in got
    assert "/usr/lib/x86_64-linux-gnu/wireshark/extcap" in got
    # the durable copy, found without --extcap-dir on the Linux bike PC
    linux_mdk = os.path.join(
        home, "repos", "nrf52840-mdk-usb-dongle", "tools", "ble_sniffer", "extcap"
    )
    assert linux_mdk in got
    assert got.index(linux_mdk) > got.index("/usr/lib/wireshark/extcap")


def test_extcap_candidates_skips_missing_env():
    got = extcap_candidates(None, None, None, None)
    assert got[0] == "/usr/lib/x86_64-linux-gnu/wireshark/extcap"
    assert all(c for c in got)
