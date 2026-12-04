"""Base64 text helpers for the Base64 converter on the Utilities page."""

from __future__ import annotations

import base64
import binascii
import re
from dataclasses import dataclass

_WHITESPACE = re.compile(r"\s+")
_CONTROL = re.compile(r"[\x00-\x08\x0b\x0c\x0e-\x1f\x7f]")
FALLBACK_ENCODING = "cp1252"  # Windows-1252, for older exports that are not UTF-8


class NotBase64Error(ValueError):
    """The input is not valid Base64."""


class NotTextError(ValueError):
    """The input is valid Base64, but the decoded bytes are not text (e.g. a ZIP file)."""

    def __init__(self, size: int) -> None:
        super().__init__(f"{size:,} bytes of binary data")
        self.size = size


@dataclass(frozen=True, slots=True)
class DecodedText:
    text: str
    encoding: str  # "UTF-8" or "Windows-1252"


def encode_base64(text: str) -> str:
    """``text`` as UTF-8, Base64-encoded (standard alphabet, with padding)."""
    return base64.b64encode(text.encode("utf-8")).decode("ascii")


def decode_base64(value: str) -> DecodedText:
    """Decode Base64 to text.

    Spaces and line breaks are ignored, the URL-safe alphabet (``-`` and ``_``) is
    accepted and missing ``=`` padding is added. The bytes are read as UTF-8 (a BOM is
    dropped), else as Windows-1252 if that gives readable text.
    Raises :class:`NotBase64Error` or :class:`NotTextError`.
    """
    compact = _WHITESPACE.sub("", value).replace("-", "+").replace("_", "/")
    if len(compact) % 4 == 1:
        raise NotBase64Error("the length does not fit Base64")
    compact += "=" * (-len(compact) % 4)
    try:
        data = base64.b64decode(compact, validate=True)
    except (binascii.Error, ValueError) as exc:
        raise NotBase64Error(str(exc)) from exc
    for codec, label in (("utf-8-sig", "UTF-8"), (FALLBACK_ENCODING, "Windows-1252")):
        try:
            text = data.decode(codec)
        except UnicodeDecodeError:
            continue
        # Control characters other than tab and line breaks mean binary data, also when
        # the bytes happen to be valid UTF-8 (e.g. the header of a ZIP file).
        if _CONTROL.search(text):
            break
        return DecodedText(text, label)
    raise NotTextError(len(data))
