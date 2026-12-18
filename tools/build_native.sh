#!/bin/bash
# Build eboot.bin for ModernFlow C with the local VitaSDK.
# Use this when `make` is not available (Git Bash on Windows).
set -e

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
VSDK="${VITASDK:-C:/vitasdk}"
if [ -x "$VSDK/bin/arm-vita-eabi-gcc" ]; then
  GCC="$VSDK/bin/arm-vita-eabi-gcc"
elif [ -x "$VSDK/bin/arm-vita-eabi-gcc.exe" ]; then
  GCC="$VSDK/bin/arm-vita-eabi-gcc.exe"
else
  GCC="$VSDK/bin/arm-vita-eabi-gcc-15.2.0.exe"
fi

HARDFP_BASE="${SYSROOT_HARDFP:-$ROOT/third_party/sysroot-hardfp}"
if [ -d "$HARDFP_BASE/arm-vita-eabi" ]; then
  SYS="$HARDFP_BASE/arm-vita-eabi"
  GL="$(ls -d "$HARDFP_BASE"/lib/gcc/arm-vita-eabi/* 2>/dev/null | head -n 1)"
else
  SYS="$VSDK/arm-vita-eabi"
  GL="$(ls -d "$VSDK"/lib/gcc/arm-vita-eabi/* 2>/dev/null | head -n 1)"
fi
B="$ROOT/build"

CFLAGS="-O2 -Wall -Wno-unused-function -Wno-format-truncation -std=gnu11 \
 -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard \
 --sysroot=$SYS -I$ROOT/src -I$ROOT/third_party -I$ROOT/third_party/bearssl/inc \
 -I$SYS/include -I$SYS/include/freetype2 -D__vita__"

LDFLAGS="--sysroot=$SYS -B$SYS/lib -B$GL -L$SYS/lib -L$GL -Wl,-z,nocopyreloc -Wl,-q -Wl,--wrap=setjmp -Wl,--wrap=longjmp"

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
"$VSDK/bin/vita-elf-create" "$B/modernflow.elf" "$B/modernflow.velf"
"$VSDK/bin/vita-make-fself" -a 0x2800000000000001 "$B/modernflow.velf" "$B/eboot.bin"
echo "OK: $B/eboot.bin"
