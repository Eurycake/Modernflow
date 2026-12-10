#!/usr/bin/env python3
"""Parse all translations/*.lua and generate src/core/lang_keys.h + assets/data/lang/<CODE>.mfl."""
import os
import re
import struct

BASE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TRANS_DIR = os.path.join(BASE, "reference", "vpk_extracted", "translations")
OUT_HDR = os.path.join(BASE, "src", "core", "lang_keys.h")
OUT_LANG_DIR = os.path.join(BASE, "assets", "data", "lang")


def unescape_lua_str(s: str) -> str:
    out = []
    i = 0
    n = len(s)
    while i < n:
        ch = s[i]
        if ch == "\\" and i + 1 < n:
            nxt = s[i + 1]
            if nxt == "n":
                out.append("\n")
                i += 2
            elif nxt == "r":
                out.append("\r")
                i += 2
            elif nxt == "t":
                out.append("\t")
                i += 2
            elif nxt == "\\":
                out.append("\\")
                i += 2
            elif nxt == '"':
                out.append('"')
                i += 2
            elif nxt == "'":
                out.append("'")
                i += 2
            else:
                out.append(nxt)
                i += 2
        else:
            out.append(ch)
            i += 1
    return "".join(out)


def parse_lua_translation(path: str) -> dict:
    with open(path, "r", encoding="utf-8", errors="replace") as f:
        text = f.read()
    # Strip -- line comments outside quotes simply line-by-line where comment starts line or follows value
    entries = {}
    # Match ["KEY"] = "VALUE" (handling escaped quotes inside VALUE)
    pat = re.compile(r'\[\s*"((?:[^"\\]|\\.)*)"\s*\]\s*=\s*"((?:[^"\\]|\\.)*)"', re.DOTALL)
    for m in pat.finditer(text):
        k = unescape_lua_str(m.group(1))
        v = unescape_lua_str(m.group(2))
        entries[k] = v
    return entries


def main():
    os.makedirs(OUT_LANG_DIR, exist_ok=True)
    os.makedirs(os.path.dirname(OUT_HDR), exist_ok=True)

    files = sorted(fn for fn in os.listdir(TRANS_DIR) if fn.endswith(".lua"))
    langs = {}
    all_keys = []
    seen = set()

    # Load EN.lua first for canonical ordering
    en_path = os.path.join(TRANS_DIR, "EN.lua")
    en_map = parse_lua_translation(en_path)
    for k in en_map:
        if k not in seen:
            seen.add(k)
            all_keys.append(k)

    for fn in files:
        code = os.path.splitext(fn)[0]
        m = parse_lua_translation(os.path.join(TRANS_DIR, fn))
        langs[code] = m
        for k in m:
            if k not in seen:
                seen.add(k)
                all_keys.append(k)

    # Generate src/core/lang_keys.h
    lines = [
        "#ifndef MODERNFLOW_LANG_KEYS_H",
        "#define MODERNFLOW_LANG_KEYS_H",
        "",
        f"#define MF_LANG_KEY_COUNT {len(all_keys)}",
        "",
        "typedef enum {",
    ]
    for idx, k in enumerate(all_keys):
        ident = re.sub(r"[^A-Za-z0-9_]", "_", k)
        if ident[0].isdigit():
            ident = "K_" + ident
        lines.append(f"    LK_{ident} = {idx},")
    lines += [
        "    LK_COUNT",
        "} LangKey;",
        "",
        "#endif /* MODERNFLOW_LANG_KEYS_H */",
        "",
    ]
    with open(OUT_HDR, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines))

    # Write binary .mfl packs:
    # Magic "MFL1" (4B), uint32 count, uint32 offsets[count] (into UTF-8 string pool), string pool (null-terminated)
    for code, m in langs.items():
        pool = bytearray()
        offsets = []
        for k in all_keys:
            val = m.get(k, en_map.get(k, k))
            offsets.append(len(pool))
            pool.extend(val.encode("utf-8"))
            pool.append(0)

        out_path = os.path.join(OUT_LANG_DIR, f"{code}.mfl")
        with open(out_path, "wb") as f:
            f.write(b"MFL1")
            f.write(struct.pack("<I", len(all_keys)))
            for off in offsets:
                f.write(struct.pack("<I", off))
            f.write(pool)

    print(f"Generated {OUT_HDR} ({len(all_keys)} keys) and {len(langs)} .mfl files.")


if __name__ == "__main__":
    main()
