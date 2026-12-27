"""Batch API and full-file timing via codec.dll. No dataset is written."""
import argparse
import csv
import ctypes as C
from functools import lru_cache
import os
from pathlib import Path
import statistics
import struct
import sys
import time

from stride import PAGE, decode_page

ROOT = Path(__file__).resolve().parent
LIMIT = PAGE + PAGE // 255 + 16 + 3


@lru_cache(maxsize=1)
def _load():
    folders = [Path(p.strip('"')) for p in os.get_exec_path() if p]
    folders.append(Path("C:/msys64/ucrt64/bin"))
    path = next((p for p in folders if (p / "liblz4.dll").is_file()), None)
    if not path:
        raise RuntimeError("Добавьте каталог с liblz4.dll в PATH")
    with os.add_dll_directory(str(path.resolve())):
        encode = C.CDLL(str(ROOT / "codec.dll")).encode_pages
    encode.argtypes = C.c_char_p, C.c_size_t, C.c_void_p, C.c_size_t, C.c_int, C.c_int
    encode.restype = C.c_size_t
    return encode


def pack(data: bytes, *, shuffle=True, acceleration=1) -> bytes:
    """Independent 4 KiB packets. Prefer batches of 1–8 MiB for throughput."""
    if not data:
        return b""
    if not 1 <= acceleration <= 65537:
        raise ValueError("acceleration must be in 1..65537")
    capacity = ((len(data)+PAGE-1)//PAGE)*LIMIT
    out = C.create_string_buffer(capacity)
    size = _load()(data, len(data), out, capacity, int(shuffle), acceleration)
    if not size:
        raise RuntimeError("encode_pages failed")
    return out[:size]


def unpack(data: bytes) -> bytes:
    """Decode via lz4.block. No native selector is needed for decoding."""
    out = bytearray()
    pos = 0
    while pos < len(data):
        if len(data)-pos < 2:
            raise ValueError("Truncated header")
        h, = struct.unpack_from("<H", data, pos)
        end = pos+2+(h >> 15)+(h & 0x7fff)
        out.extend(decode_page(data[pos:end]))
        pos = end
    return bytes(out)


def measure(path, repeat, verify):
    totals = [[0]*repeat, [0]*repeat]
    lengths = [0, 0]
    with path.open("rb") as f:
        chunk = 0
        while raw := f.read(4 << 20):
            if chunk == 0:
                for flag in (0, 1):
                    pack(raw[:65536], shuffle=flag)
            for i in range(repeat):
                for flag in ((0, 1) if (chunk+i)%2 == 0 else (1, 0)):
                    start = time.perf_counter_ns()
                    packet = pack(raw, shuffle=flag)
                    totals[flag][i] += time.perf_counter_ns()-start
                    if i == 0:
                        lengths[flag] += len(packet)
                        if verify and unpack(packet) != raw:
                            raise RuntimeError(f"Mismatch in {path}, chunk {chunk}")
            chunk += 1
    n = path.stat().st_size
    for flag in (0,1):
        times = totals[flag]
        speed = n * 1e9 / 2**20 / max(1, statistics.median(times))
        yield [path.name, ("fast1", "full")[flag], n, lengths[flag], round(speed, 3), *times]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("files", nargs="+", type=Path)
    parser.add_argument("--repeat", type=int, default=3)
    parser.add_argument("--verify", action="store_true")
    args = parser.parse_args()
    if args.repeat <= 0:
        parser.error("--repeat must be positive")
    writer = csv.writer(sys.stdout, lineterminator="\n")
    writer.writerow(["file","method","input","packet_bytes","mib_s",
                     *(f"ns_{i+1}" for i in range(args.repeat))])
    for path in args.files:
        writer.writerows(measure(path, args.repeat, args.verify))
        sys.stdout.flush()


if __name__ == "__main__":
    main()
