#!/bin/bash
# Build eboot.bin for ModernFlow C with the local VitaSDK.
# Use this when `make` is not available (Git Bash on Windows).
set -e

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
GCC="${VITASDK:-C:/vitasdk}/bin/arm-vita-eabi-gcc-15.2.0.exe"
SYS="$ROOT/third_party/sysroot-hardfp/arm-vita-eabi"
GL="$ROOT/third_party/sysroot-hardfp/lib/gcc/arm-vita-eabi/15.2.0"
B="$ROOT/build"

CFLAGS="-O2 -Wall -Wno-unused-function -Wno-format-truncation -std=gnu11 \
 -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard \
 --sysroot=$SYS -I$ROOT/src -I$ROOT/third_party -I$ROOT/third_party/bearssl/inc \
 -I$SYS/include -I$SYS/include/freetype2 -D__vita__"

LDFLAGS="--sysroot=$SYS -B$SYS/lib -B$GL -L$SYS/lib -L$GL -Wl,-z,nocopyreloc -Wl,-q"

LIBS="$B/libbearssl.a \
 $ROOT/third_party/valcover/libValCover_stub_weak.a \
 -lvita2d -lfreetype -lbz2 -lpng16 -ljpeg -lturbojpeg -lmpg123 -lz -lm -lpthread \
 -lSceSqlite_stub -lSceHttp_stub -lSceSsl_stub -lSceNet_stub -lSceNetCtl_stub \
 -lSceIme_stub -lSceCommonDialog_stub -lSceAppMgr_stub -lSceAppUtil_stub -lScePromoterUtil_stub \
 -lScePower_stub -lSceRtc_stub -lSceAudio_stub -lSceCamera_stub \
 -lSceCtrl_stub -lSceTouch_stub -lSceDisplay_stub -lSceGxm_stub -lSceSysmodule_stub -lScePgf_stub \
 -lSceShellSvc_stub -lSceVshBridge_stub"

mkdir -p "$B/obj"
OBJS=""
cd "$ROOT"
for f in $(find src -name '*.c'); do
  o="$B/obj/${f#src/}"
  o="${o%.c}.o"
  mkdir -p "$(dirname "$o")"
  "$GCC" $CFLAGS -c "$f" -o "$o"
  OBJS="$OBJS $o"
done

o="$B/obj/stb_vorbis.o"
"$GCC" $CFLAGS -Wno-unused-variable -Wno-maybe-uninitialized -Wno-parentheses \
  -DSTB_VORBIS_NO_PUSHDATA_API -c third_party/stb_vorbis.c -o "$o"
OBJS="$OBJS $o"

"$GCC" $CFLAGS $OBJS $LDFLAGS $LIBS -o "$B/modernflow.elf"
"${VITASDK:-C:/vitasdk}/bin/vita-elf-create.exe" "$B/modernflow.elf" "$B/modernflow.velf"
"${VITASDK:-C:/vitasdk}/bin/vita-make-fself.exe" -a 0x2800000000000001 "$B/modernflow.velf" "$B/eboot.bin"
echo "OK: $B/eboot.bin"
