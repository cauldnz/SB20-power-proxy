"""The fake crank advert must be byte-identical to the real right crank's, as sniffed 2026-11-30."""

from __future__ import annotations

from pathlib import Path

import pytest

from sb20proxy.ble.crank_advert import (
    OCF_SET_ADV_DATA,
    OCF_SET_ADV_ENABLE,
    OCF_SET_RANDOM_ADDRESS,
    OCF_SET_SCAN_RSP_DATA,
    crank_adv_data,
    crank_scan_rsp_data,
    default_address,
    hci_adv_params,
    hci_command_sequence,
    hci_data_param,
    hcitool_status,
    interval_units,
    parse_random_static,
)

CAPTURE = (
    Path(__file__).resolve().parents[1]
    / "findings" / "captures" / "SNIFF-crank4963R-adv-20261130.pcap"
)
REAL_ADV_4963 = "020106030318180c095374616765732034393633"
REAL_SCAN_RSP = "110703638ba5c61c07675d9a39d101fe45d4"


def test_golden_bytes_come_from_the_committed_capture():
    raw = CAPTURE.read_bytes()
    assert bytes.fromhex(REAL_ADV_4963) in raw
    assert bytes.fromhex(REAL_SCAN_RSP) in raw


def test_adv_and_scan_rsp_match_the_real_right_crank():
    assert crank_adv_data(4963).hex() == REAL_ADV_4963
    assert crank_scan_rsp_data().hex() == REAL_SCAN_RSP


def test_other_ids_keep_the_layout():
    data = crank_adv_data(62145)
    assert data[:7] == bytes.fromhex("02010603031818")
    assert data[7:].hex() == "0d09" + b"Stages 62145".hex()


@pytest.mark.parametrize("bad", [0, 65536, -1])
def test_crank_id_range(bad):
    with pytest.raises(ValueError):
        crank_adv_data(bad)


def test_data_param_is_length_plus_31_padded_bytes():
    p = hci_data_param(crank_scan_rsp_data())
    assert len(p) == 32
    assert p[0] == 18
    assert p[1:19].hex() == REAL_SCAN_RSP
    assert p[19:] == b"\x00" * 13
    with pytest.raises(ValueError):
        hci_data_param(b"\x00" * 32)


def test_adv_params_connectable_random_all_channels():
    p = hci_adv_params(250)
    assert len(p) == 15
    assert p[:4] == bytes.fromhex("90019001")  # 250 ms / 0.625 = 400 = 0x0190, min = max
    assert p[4] == 0x00  # ADV_IND
    assert p[5] == 0x01  # own address: random
    assert p[13] == 0x07  # channels 37, 38, 39
    assert p[14] == 0x00  # no filter
    with pytest.raises(ValueError):
        interval_units(10)


def test_random_static_address():
    assert parse_random_static("E3:25:39:38:92:71") == bytes.fromhex("7192383925e3")
    with pytest.raises(ValueError):
        parse_random_static("28:84:85:49:4D:21")  # a public-style address
    with pytest.raises(ValueError):
        parse_random_static("C0:00:00:00:00:00")
    addr = default_address(4963)
    assert addr == "C5:B2:0F:AC:13:63"
    parse_random_static(addr)


def test_command_sequence_stops_first_and_starts_last():
    seq = hci_command_sequence(4963, default_address(4963), 250)
    ocfs = [ocf for _, ocf, _ in seq]
    assert ocfs[0] == OCF_SET_ADV_ENABLE and seq[0][2] == b"\x00"
    assert ocfs[-1] == OCF_SET_ADV_ENABLE and seq[-1][2] == b"\x01"
    assert OCF_SET_RANDOM_ADDRESS in ocfs
    assert OCF_SET_ADV_DATA in ocfs
    assert OCF_SET_SCAN_RSP_DATA in ocfs


def test_hcitool_status():
    ok = (
        "< HCI Command: ogf 0x08, ocf 0x0006, plen 15\n  90 01\n"
        "> HCI Event: 0x0e plen 4\n  01 06 20 00\n"
    )
    disallowed = (
        "< HCI Command: ogf 0x08, ocf 0x0005, plen 6\n"
        "> HCI Event: 0x0e plen 4\n  01 05 20 0C\n"
    )
    assert hcitool_status(ok) == 0x00
    assert hcitool_status(disallowed) == 0x0C
    assert hcitool_status("Usage: hcitool ...") is None
