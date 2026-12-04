from __future__ import annotations

import base64

import pytest

from xmluvation.domain.base64_text import (
    NotBase64Error,
    NotTextError,
    decode_base64,
    encode_base64,
)


@pytest.mark.parametrize(
    ("text", "encoded"),
    [
        ("", ""),
        ("Hello", "SGVsbG8="),
        ("Prüfung & Test", "UHLDvGZ1bmcgJiBUZXN0"),
        ("<a id='1'/>\r\n", "PGEgaWQ9JzEnLz4NCg=="),
    ],
)
def test_round_trip(text: str, encoded: str) -> None:
    assert encode_base64(text) == encoded
    assert decode_base64(encoded).text == text


def test_decode_ignores_line_breaks_and_missing_padding() -> None:
    assert decode_base64("SGVs\r\n bG8").text == "Hello"


def test_decode_accepts_url_safe_alphabet() -> None:
    raw = "ü?>"  # encodes to characters that differ between the two alphabets
    url_safe = base64.urlsafe_b64encode(raw.encode()).decode().rstrip("=")
    assert "-" in url_safe or "_" in url_safe
    assert decode_base64(url_safe).text == raw


def test_decode_drops_utf8_bom() -> None:
    assert decode_base64(base64.b64encode(b"\xef\xbb\xbfAbc").decode()) == decode_base64("QWJj")


def test_decode_falls_back_to_windows_1252() -> None:
    decoded = decode_base64(base64.b64encode("Grüße".encode("cp1252")).decode())
    assert decoded.text == "Grüße"
    assert decoded.encoding == "Windows-1252"


@pytest.mark.parametrize("value", ["SGVsbG8*", "A", "SGV=sbG8"])
def test_decode_rejects_invalid_base64(value: str) -> None:
    with pytest.raises(NotBase64Error):
        decode_base64(value)


def test_decode_reports_binary_data() -> None:
    with pytest.raises(NotTextError) as info:
        decode_base64(base64.b64encode(b"PK\x03\x04\x00\x00binary").decode())
    assert info.value.size == 12
