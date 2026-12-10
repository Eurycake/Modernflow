#!/usr/bin/env python3
"""Extract matching hardfp VitaSDK sysroot & portlibs from local pacman cache."""
import os
import tarfile
import urllib.request

BASE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PKG_CACHE = r"C:\vitasdk\var\cache\pacman\pkg"
SYSROOT_OUT = os.path.join(BASE, "third_party", "sysroot-hardfp")

PKGS = [
    "vitasdk-core-2026.08.1-1-x86_64-w64-mingw32.pkg.tar.xz",
    "zlib-1.3.2-2-vita.pkg.tar.xz",
    "bzip2-1.0.8-1-vita.pkg.tar.xz",
    "libpng-1.6.58-1-vita.pkg.tar.xz",
    "libjpeg-turbo-3.2.0-1-vita.pkg.tar.xz",
    "freetype-2.14.3-1-vita.pkg.tar.xz",
    "libvita2d-0.0.0.r188.ga8f15ab-1-vita.pkg.tar.xz",
    "mpg123-1.33.7-1-vita.pkg.tar.xz",
]


def extract_pkg(pkg_name: str):
    path = os.path.join(PKG_CACHE, pkg_name)
    if not os.path.exists(path):
        raise FileNotFoundError(path)
    is_core = pkg_name.startswith("vitasdk-core")
    extracted = 0
    with tarfile.open(path, "r:xz") as tf:
        for m in tf.getmembers():
            if m.name.startswith("."):
                continue
            if is_core:
                if not (m.name.startswith("arm-vita-eabi/") or m.name.startswith("lib/gcc/arm-vita-eabi/15.2.0/")):
                    continue
            else:
                if not m.name.startswith("arm-vita-eabi/"):
                    continue
            if m.isdir():
                os.makedirs(os.path.join(SYSROOT_OUT, m.name), exist_ok=True)
                continue
            dst = os.path.join(SYSROOT_OUT, m.name)
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            if m.issym() or m.islnk():
                # Resolve symlink or hardlink target inside tar
                continue
            src_f = tf.extractfile(m)
            if src_f is not None:
                with open(dst, "wb") as out_f:
                    out_f.write(src_f.read())
                extracted += 1
    print(f"Extracted {extracted:4d} files from {pkg_name}")


def main():
    os.makedirs(SYSROOT_OUT, exist_ok=True)
    for p in PKGS:
        extract_pkg(p)

    stb_dst = os.path.join(BASE, "third_party", "stb_vorbis.c")
    if not os.path.exists(stb_dst):
        url = "https://raw.githubusercontent.com/nothings/stb/master/stb_vorbis.c"
        try:
            print(f"Downloading {url} ...")
            urllib.request.urlretrieve(url, stb_dst)
            print(f"Saved {stb_dst} ({os.path.getsize(stb_dst)} bytes)")
        except Exception as e:
            print(f"Warning: could not download stb_vorbis.c: {e}")


if __name__ == "__main__":
    main()
