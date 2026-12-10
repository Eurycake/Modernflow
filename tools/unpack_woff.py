#!/usr/bin/env python3
"""Unpack WOFF1 font-SawarabiGothic-Regular.woff to a standard TrueType SFNT (.ttf)."""
import os
import struct
import zlib
import math

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "reference", "vpk_extracted", "DATA", "font-SawarabiGothic-Regular.woff")
DST = os.path.join(ROOT, "assets", "DATA", "font-SawarabiGothic-Regular.ttf")


def unpack_woff(src_path: str, dst_path: str) -> None:
    with open(src_path, "rb") as f:
        data = f.read()

    if len(data) < 44:
        raise ValueError("WOFF file too small")

    (sig, flavor, length, num_tables, reserved, total_sfnt_size,
     maj, minv, meta_off, meta_len, meta_orig, priv_off, priv_len) = struct.unpack(">4sIIHHIIHHIIII" if False else ">4sIIHHIHHIIIII", data[:44])

    if sig != b"wOFF":
        raise ValueError(f"Unexpected signature: {sig!r}")

    tables = []
    pos = 44
    for _ in range(num_tables):
        tag, offset, comp_len, orig_len, orig_csum = struct.unpack(">4sIIII", data[pos:pos + 20])
        pos += 20
        comp_bytes = data[offset:offset + comp_len]
        if comp_len < orig_len:
            raw = zlib.decompress(comp_bytes)
        elif comp_len == orig_len:
            raw = comp_bytes
        else:
            raise ValueError(f"Invalid table lengths for {tag!r}: {comp_len} > {orig_len}")
        if len(raw) != orig_len:
            raise ValueError(f"Decompressed size mismatch for {tag!r}: {len(raw)} != {orig_len}")
        tables.append((tag, orig_csum, raw))

    # Build SFNT offset table (12 bytes) + table records (16 bytes each)
    max_pow2 = 1
    entry_selector = 0
    while max_pow2 * 2 <= num_tables:
        max_pow2 *= 2
        entry_selector += 1
    search_range = max_pow2 * 16
    range_shift = num_tables * 16 - search_range

    header = struct.pack(">IHHHH", flavor, num_tables, search_range, entry_selector, range_shift)
    out = bytearray(header)
    out.extend(b"\x00" * (16 * num_tables))

    cur_offset = len(out)
    for idx, (tag, orig_csum, raw) in enumerate(tables):
        pad = (4 - (len(raw) % 4)) % 4
        rec_pos = 12 + idx * 16
        struct.pack_into(">4sIII", out, rec_pos, tag, orig_csum, cur_offset, len(raw))
        out.extend(raw)
        if pad:
            out.extend(b"\x00" * pad)
        cur_offset = len(out)

    os.makedirs(os.path.dirname(dst_path), exist_ok=True)
    with open(dst_path, "wb") as f:
        f.write(out)

    print(f"Unpacked {src_path} -> {dst_path}: {len(out)} bytes (expected totalSfntSize={total_sfnt_size})")
    if len(out) != total_sfnt_size:
        raise RuntimeError(f"Size mismatch: {len(out)} != {total_sfnt_size}")
    if out[:4] != b"\x00\x01\x00\x00":
        raise RuntimeError(f"Unexpected SFNT flavor: {bytes(out[:4])!r}")


if __name__ == "__main__":
    unpack_woff(SRC, DST)
