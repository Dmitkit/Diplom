"""Deterministic tests. No input files or build tools needed for pure Python."""
from pathlib import Path
import random
import unittest
from unittest.mock import patch

import stride as st

ROOT = Path(__file__).resolve().parent


def samples():
    rng = random.Random(2026)
    yield bytes(4096)
    yield b"\xff" * 4096
    yield rng.randbytes(4096)
    for d in range(2, 65):
        row = rng.randbytes(d-1)
        yield b"".join(row + bytes([i % 251]) for i in range(4096//d+1))[:4096]
    for _ in range(65):
        yield bytes(rng.choices(b" \x00\x01ABC012,\t\n\x80\x7f", k=4096))


class Tests(unittest.TestCase):
    def test_histogram_and_evidence(self):
        for page in samples():
            probe = st.Probe(page, st.sample(page))
            h = probe.histogram()
            for d in range(1, 33):
                actual = sum(page[j]==page[j+d] for o in st.OFFSETS for j in range(o,o+32))
                self.assertEqual(h[d], actual)
            for d in (2, 11, 24, 32, 63, 64):
                runs = edges = windows = 0
                for off in st.OFFSETS:
                    n = 0
                    for j in range(off, off+32):
                        if page[j-d] == page[j] == page[j+d] == page[j+2*d]:
                            runs += 1
                            n += 1
                            edges += not (page[j-1] == page[j] == page[j+1])
                    windows += n >= 3
                self.assertEqual(probe.evidence(d), (runs, edges, windows))

    def test_one_call_and_reversibility(self):
        compress = st.lz4.block.compress
        for data in list(samples()) + [b"a", b"tail", b"b"*4095]:
            with patch.object(st.lz4.block, "compress", wraps=compress) as spy:
                packet = st.encode_page(data)
                self.assertEqual(spy.call_count, 1)
            self.assertEqual(st.decode_page(packet), data)
            if len(data) < 4096:
                self.assertEqual(st.choose_stride(data), 0)
        for n in (1, 27, 4095, 4096):
            page = random.Random(n).randbytes(n)
            for d in range(2, 33):
                self.assertEqual(st.unshuffle(st.shuffle(page, d), d), page)

    def test_invalid_headers(self):
        for raw in (b"", b"\x00", b"\x01\x80\x01x", b"\x01\x80\x21x", b"\x05\x00a"):
            with self.assertRaises(ValueError):
                st.decode_page(raw)
        for page in (b"", bytes(4097)):
            with self.assertRaises(ValueError):
                st.encode_page(page)

    @unittest.skipUnless((ROOT/"selector.dll").exists(), "no native selector")
    def test_native_matches_python(self):
        from evaluate import dll
        import ctypes as C
        choose = dll()
        pages = list(samples())
        raw = C.create_string_buffer(b"".join(pages))
        out = (C.c_ubyte * len(pages))()
        for mode in range(3):
            choose(raw, len(pages), out, mode)
            self.assertEqual(list(out), [st.choose_stride(p, mode) for p in pages])

    @unittest.skipUnless((ROOT/"codec.dll").exists(), "no native encoder")
    def test_batch(self):
        from fast_codec import pack, unpack
        data = b"".join(samples()) + b"tail"
        for raw in (b"", b"z", data):
            for flag in (True, False):
                for acc in (1, 4, 16):
                    self.assertEqual(unpack(pack(raw, shuffle=flag, acceleration=acc)), raw)
        with self.assertRaises(ValueError):
            unpack(pack(data)[:-1])


if __name__ == "__main__":
    unittest.main()
