"""Выбор byte-shuffle для независимых страниц. Нужен только пакет lz4.

Выбор никогда не вызывает компрессор. Профили peak, runs и full соответствуют
режимам 0, 1 и 2 в selector.hpp. В CLI исходный LZ4 нужен только для сравнения.
"""
from __future__ import annotations

import argparse
from pathlib import Path
import struct
import sys

import lz4
import lz4.block


PAGE = 4096
OFFSETS = (128, 704, 1280, 1856, 2176, 2752, 3328, 3904)
MODES = ("peak", "runs", "full")
LOW_BYTES = bytes(range(128))
ASCII = bytes(int(32 <= x <= 126 or 9 <= x <= 13) for x in range(256))
LO = int.from_bytes(b"\x7f" * 256, "little")
HI = int.from_bytes(b"\x80" * 256, "little")
# В каждом 64-байтном окне опорны первые 32 позиции, вторые дают запас для сдвига.
LOW = int.from_bytes((b"\x7f" * 32 + bytes(32)) * 8, "little")
HIGH = int.from_bytes((b"\x80" * 32 + bytes(32)) * 8, "little")
WINDOW = (1 << 256) - 1
DIVS = [tuple(j for j in range(2, d) if d % j == 0) for d in range(33)]


def sample(page: bytes, delta: int = 0, width: int = 32) -> bytes:
    return b"".join(page[o+delta:o+delta+width] for o in OFFSETS)


def matches(x: int) -> int:
    # Старший бит в каждом нулевом байте XOR. Переносов между байтами нет.
    return ~(((x & LO) + LO) | x) & HI


class Probe:
    def __init__(self, page: bytes, raw: bytes):
        self.page = page
        self.x = int.from_bytes(raw, "little")

    def mask(self, d: int) -> int:
        return matches(self.x ^ int.from_bytes(sample(self.page, d), "little"))

    def hits(self, d: int) -> int:
        return self.mask(d).bit_count()

    def histogram(self) -> list[int]:
        w = int.from_bytes(sample(self.page, width=64), "little")
        h = [0]
        for shift in range(8, 257, 8):
            x = w ^ (w >> shift)
            h.append((~(((x & LOW) + LOW) | x) & HIGH).bit_count())
        return h

    def evidence(self, d: int) -> tuple[int, int, int]:
        same = self.mask(-d) & self.mask(d) & self.mask(2*d)
        flat = self.mask(-1) & self.mask(1)
        support = sum(((same >> i) & WINDOW).bit_count() >= 3 for i in range(0, 2048, 256))
        return same.bit_count(), (same & ~flat).bit_count(), support

    def text(self, raw: bytes) -> int:
        commas, tabs = raw.count(b","), raw.count(b"\t")
        if commas + tabs < 8 and raw.count(b"0") < 40:
            return 0
        # Массивы шестнадцатеричных литералов с разделителями.
        if commas >= 18 and raw.count(b"x") >= 20:
            d = max(range(5, 9), key=self.hits)
            if (80 <= self.hits(d) < 195 and self.hits(1) < (20 if d == 6 else 42)
                    and self.evidence(d)[1] >= 38):
                return d
            return 0
        if commas + tabs > 36 or self.hits(1) > 60:
            return 0
        # Длина строки только предлагает кандидатуру. Подтверждение на всей выборке.
        first = self.page.find(b"\n", 2048, 2112)
        if first < 0:
            return 0
        d = self.page.find(b"\n", first + 1, first + 65) - first
        if d < 16 or (d > 32 and d % 2):
            return 0
        runs, edges, _ = self.evidence(d)
        if edges < 116:
            return 0
        if tabs >= 8 and raw.count(b"x") >= 8:
            return d if d <= 32 else d // 2
        if d > 32:
            if runs < 208 and any(self.hits(j) >= 66 for j in range(4, 33)):
                return d // 2
        elif edges >= 148 and runs >= 206:
            return d
        return 0


def choose_stride(page: bytes, mode: int = 2) -> int:
    """0 означает оставить исходный порядок. Для хвоста всегда возвращает 0."""
    if len(page) != PAGE:
        return 0
    raw = sample(page)
    printable = raw.translate(ASCII).count(1)
    if printable >= 240:
        return Probe(page, raw).text(raw) if mode == 2 and printable == 256 else 0
    if printable >= 150 and 0 not in raw and len(raw.translate(None, LOW_BYTES)) < 20:
        return 0
    probe = Probe(page, raw)
    h = probe.histogram()
    top = max(range(2, 33), key=h.__getitem__)
    peak = h[top]
    if peak < 32 or (printable >= 150 and h[2]+12 < peak):
        return 0
    d = next((j for j in DIVS[top] if h[j] >= peak-12), top)
    total = sum(h)
    if mode == 0:
        return d if peak >= 100 and peak > h[1]+22 and peak*32 >= total+1280 else 0
    runs, edges, windows = probe.evidence(d)
    if windows >= 5 and (
        (d == 2 and h[2] >= 76 and h[2]-h[1] >= 48 and edges >= 50)
        or (edges >= 54 and runs*4 >= h[d]*3 and (d <= 16 or h[d] >= 166 or edges >= 100))
        or (h[d] >= 176 and runs*8 >= h[d]*7 and edges >= 32)
        or (total < 192 and edges >= 18)
    ):
        return d
    if mode == 2 and peak >= 125 and total >= 2048:
        # При периоде 34..64 допустимый шаг равен половине периода.
        best = max(range(34, 65, 2), key=probe.hits)
        if probe.hits(best) > peak+16 and h[best//2] >= 130 and probe.evidence(best)[1] >= 52:
            return best // 2
    return 0


def shuffle(page: bytes, s: int) -> bytes:
    return b"".join(page[j::s] for j in range(s)) if s else page


def unshuffle(page: bytes, s: int) -> bytes:
    if not s:
        return page
    out = bytearray(len(page))
    pos = 0
    for j in range(s):
        n = len(range(j, len(page), s))
        out[j::s] = page[pos:pos+n]
        pos += n
    return bytes(out)


def encode_page(page: bytes, mode: int = 2, acceleration: int = 1) -> bytes:
    if not 0 < len(page) <= PAGE:
        raise ValueError("Ожидается от 1 до 4096 байт")
    s = choose_stride(page, mode)
    block = lz4.block.compress(shuffle(page, s), mode="fast", acceleration=acceleration,
                               store_size=False)
    header = struct.pack("<H", len(block) | (0x8000 if s else 0))
    return header + (bytes([s]) if s else b"") + block


def decode_page(packet: bytes) -> bytes:
    if len(packet) < 3:
        raise ValueError("Обрезан заголовок")
    header, = struct.unpack_from("<H", packet)
    marked = bool(header & 0x8000)
    s = packet[2] if marked else 0
    if (marked and not 2 <= s <= 32) or len(packet) != 2 + marked + (header & 0x7fff):
        raise ValueError("Некорректная длина или шаг")
    block = lz4.block.decompress(packet[2 + marked:], uncompressed_size=PAGE)
    if not block or (marked and len(block) != PAGE):
        raise ValueError("Некорректная страница")
    return unshuffle(block, s)


def main():
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8")
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("files", nargs="+", type=Path)
    ap.add_argument("--mode", choices=MODES, default="full")
    ap.add_argument("--verify", action="store_true")
    args = ap.parse_args()
    print("LZ4", lz4.library_version_string(), "·", args.mode)
    for path in args.files:
        n = base = new = bad = transformed = 0
        with path.open("rb") as f:
            while page := f.read(PAGE):
                packet = encode_page(page, MODES.index(args.mode))
                changed = bool(packet[1] & 128)
                ref = len(lz4.block.compress(page, store_size=False)) if changed else len(packet)-2
                n += len(page)
                base += ref
                new += len(packet)-2
                transformed += changed
                bad += len(packet)-2 > ref
                if args.verify and decode_page(packet) != page:
                    raise RuntimeError(f"{path} · ошибка на смещении {n-len(page)}")
        print(f"{path.name}  LZ4 {base:,} Б  shuffle {new:,} Б  Δ {100*(base-new)/max(1,n):+.4f} п.п."
              f"  замен {transformed}  ухудшений {bad}  (без общих 2 Б/блок)")


if __name__ == "__main__":
    main()
