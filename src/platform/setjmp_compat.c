/* Same setjmp/longjmp as the working MF59 build: core registers only (40 bytes).
 * The current SDK also saves d8-d15 (104 bytes), which overflows the 92-byte jmp_buf
 * used by prebuilt libraries. Needs -Wl,--wrap=setjmp -Wl,--wrap=longjmp. */
__asm__(
    ".syntax unified\n.text\n.thumb\n"
    ".global __wrap_setjmp\n.type __wrap_setjmp,%function\n.thumb_func\n"
    "__wrap_setjmp:\n"
    "  mov ip, sp\n"
    "  stmia.w r0!, {r4-r11, ip, lr}\n"
    "  movs r0, #0\n"
    "  bx lr\n"
    ".global __wrap_longjmp\n.type __wrap_longjmp,%function\n.thumb_func\n"
    "__wrap_longjmp:\n"
    "  ldmia.w r0!, {r4-r11, ip, lr}\n"
    "  mov sp, ip\n"
    "  movs r0, r1\n"
    "  it eq\n"
    "  moveq r0, #1\n"
    "  bx lr\n"
);
