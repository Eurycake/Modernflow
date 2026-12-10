#!/usr/bin/env python3
"""Parse all addons/crc/crc_db_*.lua and compile sorted binary .mfc files."""
import os
import re
import struct

BASE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CRC_DIR = os.path.join(BASE, "reference", "vpk_extracted", "addons", "crc")
OUT_CRC_DIR = os.path.join(BASE, "assets", "data", "crc")

PAT = re.compile(r'\[\s*"([0-9a-fA-F]{1,8})"\s*\]\s*=\s*\{\s*name\s*=\s*"((?:[^"\\]|\\.)*)"\s*\}')


def main():
    os.makedirs(OUT_CRC_DIR, exist_ok=True)
    files = sorted(fn for fn in os.listdir(CRC_DIR) if fn.startswith("crc_db_") and fn.endswith(".lua"))
    total_entries = 0
    for fn in files:
        sys_name = fn[len("crc_db_"):-len(".lua")]
        with open(os.path.join(CRC_DIR, fn), "r", encoding="utf-8", errors="replace") as f:
            text = f.read()

        records = {}
        for m in PAT.finditer(text):
            crc_val = int(m.group(1), 16)
            name = m.group(2).replace('\\"', '"').replace("\\\\", "\\")
            records[crc_val] = name

        sorted_items = sorted(records.items(), key=lambda kv: kv[0])
        pool = bytearray()
        index_buf = bytearray()
        for crc_val, name in sorted_items:
            off = len(pool)
            pool.extend(name.encode("utf-8"))
            pool.append(0)
            index_buf.extend(struct.pack("<II", crc_val, off))

        out_path = os.path.join(OUT_CRC_DIR, f"{sys_name}.mfc")
        with open(out_path, "wb") as f:
            f.write(b"MFC1")
            f.write(struct.pack("<I", len(sorted_items)))
            f.write(index_buf)
            f.write(pool)
        total_entries += len(sorted_items)

    print(f"Compiled {len(files)} .mfc CRC databases ({total_entries} total entries).")


if __name__ == "__main__":
    main()
