"""Builds the ESC/POS bytes for a receipt. The Pico writes them to the printer unchanged."""

from dataclasses import dataclass
from enum import IntEnum

ESC = b"\x1b"
GS = b"\x1d"
FS = b"\x1c"

# The printer's language: code page 0, CP437. Every Swedish letter is one byte:
# å 86, ä 84, ö 94, Å 8F, Ä 8E, Ö 99. Characters CP437 doesn't have print as "?".
ENCODING = "cp437"
CODE_PAGE = 0  # ESC t n
CHARACTER_SET = 0  # ESC R n, USA, so { | } [ ] print as themselves


class Align(IntEnum):
    LEFT = 0
    CENTER = 1
    RIGHT = 2


# GS ! n byte: upper 4 bits = width, lower 4 bits = height. The printer only does 1x and 2x.
class Size(IntEnum):
    SMALL = 0x00
    TALL = 0x01
    WIDE = 0x10
    BIG = 0x11


@dataclass(frozen=True)
class ReceiptConfig:
    title: str = "ORDER #{id}"
    title_size: Size = Size.BIG
    # (label, Order attribute) printed as "label: value", one per line
    fields: tuple[tuple[str, str], ...] = (
        ("Namn", "name"),
        ("Föremål", "item"),
        ("Färg", "color"),
    )
    label_width: int = 11  # pads labels so the values line up
    feed_lines: int = 5  # blank lines at the end, so the receipt clears the tear bar

DEFAULT_CONFIG = ReceiptConfig()


class Receipt:
    
    def __init__(self):
        self._out = bytearray()
        self.reset()

    def reset(self) -> "Receipt":
        self._out += ESC + b"@"  # ESC @  Initialize printer
        self._out += FS + b"."  # FS .  Cancel Chinese character mode
        self._out += ESC + b"R" + bytes([CHARACTER_SET])  # ESC R n  International character set
        self._out += ESC + b"t" + bytes([CODE_PAGE])  # ESC t n  Character code table
        return self

    def align(self, align: Align) -> "Receipt":
        self._out += ESC + b"a" + bytes([align])  # ESC a n, only works at the start of a line
        return self

    def size(self, size: Size) -> "Receipt":
        self._out += GS + b"!" + bytes([size])  # GS ! n  Select character size
        return self

    def text(self, text: str) -> "Receipt":
        # Drop control characters so text from the form can't send printer commands
        clean = "".join(c for c in text if c >= " " and c != "\x7f")
        self._out += clean.encode(ENCODING, errors="replace")
        return self

    def line(self, text: str = "") -> "Receipt":
        self.text(text)
        self._out += b"\n"  # LF  Print and line feed
        return self

    def feed(self, lines: int) -> "Receipt":
        self._out += b"\n" * lines  # ESC d n is ignored by this printer
        return self

    def to_bytes(self) -> bytes:
        return bytes(self._out)


def build_receipt(order, config: ReceiptConfig = DEFAULT_CONFIG) -> bytes:
    receipt = Receipt()

    receipt.align(Align.CENTER).size(config.title_size)
    receipt.line(config.title.format(id=order.id))

    receipt.align(Align.LEFT).size(Size.TALL)
    for label, attribute in config.fields:
        receipt.line(f"{label}:".ljust(config.label_width) + str(getattr(order, attribute)))

    receipt.feed(config.feed_lines)
    return receipt.to_bytes()
