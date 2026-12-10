#!/usr/bin/env python3
"""Package build/eboot.bin + assets/ into build/modernflow.vpk."""
import os
import zipfile

BASE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BUILD_DIR = os.path.join(BASE, "build")
ASSETS_DIR = os.path.join(BASE, "assets")
EBOOT = os.path.join(BUILD_DIR, "eboot.bin")
OUT_VPK = os.path.join(BUILD_DIR, "modernflow.vpk")


def main():
    if not os.path.exists(EBOOT):
        raise FileNotFoundError(f"Missing {EBOOT}")

    count = 0
    with zipfile.ZipFile(OUT_VPK, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=6) as zf:
        zf.write(EBOOT, "eboot.bin")
        count += 1
        for root, _, files in os.walk(ASSETS_DIR):
            for fn in sorted(files):
                full = os.path.join(root, fn)
                rel = os.path.relpath(full, ASSETS_DIR).replace("\\", "/")
                # Keep precompressed media stored or deflated cleanly
                ext = os.path.splitext(fn)[1].lower()
                comp = zipfile.ZIP_STORED if ext in (".png", ".jpg", ".ogg", ".vpk") else zipfile.ZIP_DEFLATED
                zf.write(full, rel, compress_type=comp)
                count += 1

    size_mb = os.path.getsize(OUT_VPK) / (1024 * 1024)
    print(f"Packaged {OUT_VPK} ({count} entries, {size_mb:.2f} MB)")


if __name__ == "__main__":
    main()
