#include "core/cores.h"
#include "core/types.h"
#include "core/systems.h"
#include "core/lang.h"
#include "platform/vita_sys.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
static const CoreDef s_core_defs[] = {
    { "atari800_libretro",          "atari800",              EMU_RETROARCH, "atari800_libretro",          {"ATARI_5200", NULL} },
    { "bluemsx_libretro",           "blueMSX",               EMU_RETROARCH, "bluemsx_libretro",           {"COLECOVISION", "MSX1", "MSX2", NULL} },
    { "dosbox_pure_libretro",       "DOSBox-Pure",           EMU_RETROARCH, "dosbox_pure_libretro",       {"DOS", NULL} },
    { "fbalpha2012_cps1_libretro",  "FB Alpha 2012 CPS-1",   EMU_RETROARCH, "fbalpha2012_cps1_libretro",  {"FBA", NULL} },
    { "fbalpha2012_cps2_libretro",  "FB Alpha 2012 CPS-2",   EMU_RETROARCH, "fbalpha2012_cps2_libretro",  {"FBA", NULL} },
    { "fbalpha2012_libretro",       "FB Alpha 2012",         EMU_RETROARCH, "fbalpha2012_libretro",       {"FBA", NULL} },
    { "fbalpha2012_neogeo_libretro","FB Alpha 2012 Neo Geo", EMU_RETROARCH, "fbalpha2012_neogeo_libretro",{"NEOGEO", "FBA", NULL} },
    { "fbneo_libretro",             "FinalBurn Neo",         EMU_RETROARCH, "fbneo_libretro",             {"NEOGEO", NULL} },
    { "fceumm_libretro",            "FCEUmm",                EMU_RETROARCH, "fceumm_libretro",            {"NES", NULL} },
    { "fmsx_libretro",              "fMSX",                  EMU_RETROARCH, "fmsx_libretro",              {"MSX1", "MSX2", NULL} },
    { "frodo_libretro",             "Frodo",                 EMU_RETROARCH, "frodo_libretro",             {"C64", NULL} },
    { "fuse_libretro",              "Fuse",                  EMU_RETROARCH, "fuse_libretro",              {"ZXS", NULL} },
    { "gambatte_libretro",          "Gambatte",              EMU_RETROARCH, "gambatte_libretro",          {"GB", "GBC", NULL} },
    { "gearboy_libretro",           "Gearboy",               EMU_RETROARCH, "gearboy_libretro",           {"GB", "GBC", NULL} },
    { "genesis_plus_gx_libretro",   "Genesis Plus GX",       EMU_RETROARCH, "genesis_plus_gx_libretro",   {"GG", "MD", "s32X", "SEGA_CD", "SMS", NULL} },
    { "gpsp_libretro",              "gpSP",                  EMU_RETROARCH, "gpsp_libretro",              {"GBA", NULL} },
    { "handy_libretro",             "Handy",                 EMU_RETROARCH, "handy_libretro",             {"ATARI_LYNX", NULL} },
    { "hatari_libretro",            "Hatari",                EMU_RETROARCH, "hatari_libretro",            {"ATARI_ST", NULL} },
    { "mame2000_libretro",          "MAME 2000",             EMU_RETROARCH, "mame2000_libretro",          {"MAME_2000", NULL} },
    { "mame2003_plus_libretro",     "MAME 2003-Plus",        EMU_RETROARCH, "mame2003_plus_libretro",     {"MAME_2003_PLUS", NULL} },
    { "mednafen_ngp_libretro",      "Beetle NeoPop",         EMU_RETROARCH, "mednafen_ngp_libretro",      {"NGPC", NULL} },
    { "mednafen_pce_fast_libretro", "Beetle PCE FAST",       EMU_RETROARCH, "mednafen_pce_fast_libretro", {"TG16", "TGCD", "PCE", "PCECD", NULL} },
    { "mednafen_supergrafx_libretro","Beetle SuperGrafx",    EMU_RETROARCH, "mednafen_supergrafx_libretro",{"TG16", "TGCD", "PCE", "PCECD", NULL} },
    { "mednafen_wswan_libretro",    "Beetle Cygne",          EMU_RETROARCH, "mednafen_wswan_libretro",    {"WSWAN_COL", "WSWAN", NULL} },
    { "mgba_libretro",              "mGBA",                  EMU_RETROARCH, "mgba_libretro",              {"GBA", "GB", "GBC", NULL} },
    { "nestopia_libretro",          "Nestopia",              EMU_RETROARCH, "nestopia_libretro",          {"NES", NULL} },
    { "pcsx_rearmed_libretro",      "PCSX ReARMed",          EMU_RETROARCH, "pcsx_rearmed_libretro",      {"PS1", NULL} },
    { "picodrive_libretro",         "PicoDrive",             EMU_RETROARCH, "picodrive_libretro",         {"s32X", "MD", "SEGA_CD", NULL} },
    { "prosystem_libretro",         "ProSystem",             EMU_RETROARCH, "prosystem_libretro",         {"ATARI_7800", NULL} },
    { "puae_libretro",              "PUAE",                  EMU_RETROARCH, "puae_libretro",              {"AMIGA", NULL} },
    { "quicknes_libretro",          "QuickNES",              EMU_RETROARCH, "quicknes_libretro",          {"NES", NULL} },
    { "race_libretro",              "RACE",                  EMU_RETROARCH, "race_libretro",              {"NGPC", NULL} },
    { "smsplus_libretro",           "SMS Plus GX",           EMU_RETROARCH, "smsplus_libretro",           {"GG", "SMS", NULL} },
    { "snes9x2002_libretro",        "Snes9x 2002",           EMU_RETROARCH, "snes9x2002_libretro",        {"SNES", NULL} },
    { "snes9x2005_libretro",        "Snes9x 2005",           EMU_RETROARCH, "snes9x2005_libretro",        {"SNES", NULL} },
    { "snes9x2005_plus_libretro",   "Snes9x 2005 Plus",      EMU_RETROARCH, "snes9x2005_plus_libretro",   {"SNES", NULL} },
    { "snes9x2010_libretro",        "Snes9x 2010",           EMU_RETROARCH, "snes9x2010_libretro",        {"SNES", NULL} },
    { "stella_libretro",            "Stella",                EMU_RETROARCH, "stella_libretro",            {"ATARI_2600", NULL} },
    { "stella2014_libretro",        "Stella 2014",           EMU_RETROARCH, "stella2014_libretro",        {"ATARI_2600", NULL} },
    { "tgbdual_libretro",           "TGB Dual",              EMU_RETROARCH, "tgbdual_libretro",           {"GB", "GBC", NULL} },
    { "uae4arm_libretro",           "UAE4ARM",               EMU_RETROARCH, "uae4arm_libretro",           {"AMIGA", NULL} },
    { "vba_next_libretro",          "VBA Next",              EMU_RETROARCH, "vba_next_libretro",          {"GBA", NULL} },
    { "vecx_libretro",              "vecx",                  EMU_RETROARCH, "vecx_libretro",              {"VECTREX", NULL} },
    { "vice_x64_libretro",          "VICE x64, fast",        EMU_RETROARCH, "vice_x64_libretro",          {"C64", NULL} },
    { "atari800",                   "Atari800",              EMU_EMU4VITA,  "eboot_atari800",             {"ATARI_5200", NULL} },
    { "bluemsx",                    "blueMSX",               EMU_EMU4VITA,  "eboot_bluemsx",              {"COLECOVISION", "MSX1", "MSX2", NULL} },
    { "chimerasnes",                "Chimera SNES",          EMU_EMU4VITA,  "eboot_chimerasnes",          {"SNES", NULL} },
    { "dosbox_pure",                "DOS BOX Pure",          EMU_EMU4VITA,  "eboot_dosbox_pure",          {"DOS", NULL} },
    { "fba_lite",                   "FBA Lite",              EMU_EMU4VITA,  "eboot_fba_lite",             {"FBA", NULL} },
    { "fbalpha2012",                "FBA 2012",              EMU_EMU4VITA,  "eboot_fbalpha2012",          {"FBA", NULL} },
    { "fbneo",                      "FinalBurn Neo",         EMU_EMU4VITA,  "eboot_fbneo",                {"NEOGEO", NULL} },
    { "fceumm",                     "FCEUmm",                EMU_EMU4VITA,  "eboot_fceumm",               {"NES", NULL} },
    { "fmsx",                       "Marat Fayzullin's fMSX",EMU_EMU4VITA,  "eboot_fmsx",                 {"MSX1", "MSX2", NULL} },
    { "fuse",                       "fuse",                  EMU_EMU4VITA,  "eboot_fuse",                 {"ZXS", NULL} },
    { "gambatte",                   "Gambatte",              EMU_EMU4VITA,  "eboot_gambatte",             {"GB", "GBC", NULL} },
    { "genesis_plus_gx",            "Genesis Plus GX",       EMU_EMU4VITA,  "eboot_genesis_plus_gx",      {"GG", "MD", "s32X", "SEGA_CD", "SMS", NULL} },
    { "genesis_plus_gx_wide",       "Genesis Plus GX Wide",  EMU_EMU4VITA,  "eboot_genesis_plus_gx_wide", {"GG", "MD", "s32X", "SEGA_CD", "SMS", NULL} },
    { "gpsp",                       "gpSP",                  EMU_EMU4VITA,  "eboot_gpsp",                 {"GBA", NULL} },
    { "handy",                      "Handy",                 EMU_EMU4VITA,  "eboot_handy",                {"ATARI_LYNX", NULL} },
    { "km_fbneo_xtreme_amped",      "FinalBurn Neo Xtreme",  EMU_EMU4VITA,  "eboot_km_fbneo_xtreme_amped",{"NEOGEO", NULL} },
    { "km_mame2003_xtreme_amped",   "MAME 2003 Xtreme",      EMU_EMU4VITA,  "eboot_km_mame2003_xtreme_amped",{"MAME_2003_PLUS", NULL} },
    { "mame2000",                   "MAME 2000",             EMU_EMU4VITA,  "eboot_mame2000",             {"MAME_2000", NULL} },
    { "mame2003",                   "MAME 2003",             EMU_EMU4VITA,  "eboot_mame2003",             {"MAME_2003_PLUS", NULL} },
    { "mame2003_plus",              "MAME 2003 Plus",        EMU_EMU4VITA,  "eboot_mame2003_plus",        {"MAME_2003_PLUS", NULL} },
    { "rebox",                      "ReBOX (Arcade)",        EMU_REBOX,     "rebox",                      {"FBA", "MAME_2003_PLUS", "MAME_2000", "NEOGEO", NULL} },
    { "mednafen_lynx",              "Beetle Lynx",           EMU_EMU4VITA,  "eboot_mednafen_lynx",        {"ATARI_LYNX", NULL} },
    { "mednafen_ngp",               "Mednafen NeoPop",       EMU_EMU4VITA,  "eboot_mednafen_ngp",         {"NGPC", NULL} },
    { "mednafen_pce_fast",          "Mednafen PCE Fast",     EMU_EMU4VITA,  "eboot_mednafen_pce_fast",    {"TG16", "TGCD", "PCE", "PCECD", NULL} },
    { "mednafen_supafaust",         "Mednafen Supafaust",    EMU_EMU4VITA,  "eboot_mednafen_supafaust",   {"SNES", NULL} },
    { "mednafen_supergrafx",        "Mednafen SuperGrafx",   EMU_EMU4VITA,  "eboot_mednafen_supergrafx",  {"TG16", "TGCD", "PCE", "PCECD", NULL} },
    { "mednafen_wswan",             "Mednafen Wswan",        EMU_EMU4VITA,  "eboot_mednafen_wswan",       {"WSWAN", "WSWAN_COL", NULL} },
    { "mgba",                       "mGBA",                  EMU_EMU4VITA,  "eboot_mgba",                 {"GBA", "GB", "GBC", NULL} },
    { "nestopia",                   "Nestopia",              EMU_EMU4VITA,  "eboot_nestopia",             {"NES", NULL} },
    { "pcsx_rearmed",               "PCSX ReARMed",          EMU_EMU4VITA,  "eboot_pcsx_rearmed",         {"PS1", NULL} },
    { "picodrive",                  "PicoDrive",             EMU_EMU4VITA,  "eboot_picodrive",            {"s32X", "MD", "SEGA_CD", NULL} },
    { "prosystem",                  "ProSystem",             EMU_EMU4VITA,  "eboot_prosystem",            {"ATARI_7800", NULL} },
    { "snes9x",                     "Snes9x",                EMU_EMU4VITA,  "eboot_snes9x",               {"SNES", NULL} },
    { "snes9x2005_plus",            "Snes9x 2005",           EMU_EMU4VITA,  "eboot_snes9x2005_plus",      {"SNES", NULL} },
    { "stella2014",                 "Stella 2014",           EMU_EMU4VITA,  "eboot_stella2014",           {"ATARI_2600", NULL} },
    { "tgbdual",                    "TGB Dual",              EMU_EMU4VITA,  "eboot_tgbdual",              {"GB", "GBC", NULL} },
    { "uae4arm",                    "uae4arm",               EMU_EMU4VITA,  "eboot_uae4arm",              {"AMIGA", NULL} },
    { "vba_next",                   "VBA Next",              EMU_EMU4VITA,  "eboot_vba_next",             {"GBA", NULL} },
    { "vecx",                       "vecx",                  EMU_EMU4VITA,  "eboot_vecx",                 {"VECTREX", NULL} },
    { "vice",                       "VICE",                  EMU_EMU4VITA,  "eboot_vice",                 {"C64", NULL} },
};
#define NUM_CORE_DEFS (int)(sizeof(s_core_defs) / sizeof(s_core_defs[0]))
typedef struct {
    int app_type;
    const char *system_id;
    const char *rec_ra;
    const char *rec_e4;
} SysCoreMap;
static const SysCoreMap s_sys_core_map[] = {
    {  3, "PS1",            "pcsx_rearmed_libretro",      "pcsx_rearmed" },
    {  6, "SNES",           "snes9x2005_libretro",        "snes9x2005_plus" },
    {  7, "NES",            "quicknes_libretro",          "fceumm" },
    {  8, "GBA",            "gpsp_libretro",              "gpsp" },
    {  9, "GBC",            "gambatte_libretro",          "gambatte" },
    { 10, "GB",             "gambatte_libretro",          "gambatte" },
    { 12, "SEGA_CD",        "genesis_plus_gx_libretro",   "genesis_plus_gx" },
    { 13, "s32X",           "picodrive_libretro",         "picodrive" },
    { 14, "MD",             "genesis_plus_gx_libretro",   "genesis_plus_gx" },
    { 15, "SMS",            "smsplus_libretro",           "genesis_plus_gx" },
    { 16, "GG",             "smsplus_libretro",           "genesis_plus_gx" },
    { 17, "TG16",           "mednafen_pce_fast_libretro", "mednafen_pce_fast" },
    { 18, "TGCD",           "mednafen_pce_fast_libretro", "mednafen_pce_fast" },
    { 19, "PCE",            "mednafen_pce_fast_libretro", "mednafen_pce_fast" },
    { 20, "PCECD",          "mednafen_pce_fast_libretro", "mednafen_pce_fast" },
    { 21, "AMIGA",          "puae_libretro",              "uae4arm" },
    { 22, "C64",            "vice_x64_libretro",          "vice" },
    { 23, "WSWAN_COL",      "mednafen_wswan_libretro",    "mednafen_wswan" },
    { 24, "WSWAN",          "mednafen_wswan_libretro",    "mednafen_wswan" },
    { 25, "MSX2",           "fmsx_libretro",              "fmsx" },
    { 26, "MSX1",           "fmsx_libretro",              "fmsx" },
    { 27, "ZXS",            "fuse_libretro",              "fuse" },
    { 28, "ATARI_7800",     "prosystem_libretro",         "prosystem" },
    { 29, "ATARI_5200",     "atari800_libretro",          "atari800" },
    { 30, "ATARI_2600",     "stella2014_libretro",        "stella2014" },
    { 31, "ATARI_LYNX",     "handy_libretro",             "handy" },
    { 32, "COLECOVISION",   "bluemsx_libretro",           "bluemsx" },
    { 33, "VECTREX",        "vecx_libretro",              "vecx" },
    { 34, "FBA",            "fbalpha2012_libretro",       "fbalpha2012" },
    { 35, "MAME_2003_PLUS", "mame2003_plus_libretro",     "mame2003_plus" },
    { 36, "MAME_2000",      "mame2000_libretro",          "mame2000" },
    { 37, "NEOGEO",         "fbalpha2012_neogeo_libretro","fbneo" },
    { 38, "NGPC",           "mednafen_ngp_libretro",      "mednafen_ngp" },
    { 44, "ATARI_ST",       "hatari_libretro",            NULL },
    { 45, "DOS",            "dosbox_pure_libretro",       "dosbox_pure" },
};
#define NUM_SYS_CORE_MAP (int)(sizeof(s_sys_core_map) / sizeof(s_sys_core_map[0]))
typedef struct {
    char key[512];
    char val[128];
} KvPair;
static KvPair s_global_overrides[NUM_SYS_CORE_MAP];
static KvPair *s_game_overrides = NULL;
static int s_game_ov_count = 0;
static int s_game_ov_cap = 0;
static const char *GLOBAL_CORE_FILE = MF_DATA_DIR "/Emulator cores global.lua";
static const char *GAME_CORE_FILE   = MF_DATA_DIR "/Emulator cores override.lua";
static void load_kv_lua(const char *path, void (*on_kv)(const char *k, const char *v)) {
    size_t sz = 0;
    char *txt = (char *)sys_read_file_all(path, &sz);
    if (!txt) return;
    char *p = txt;
    while (*p) {
        char *eol = strchr(p, '\n');
        if (eol) *eol = '\0';
        char *ks = strstr(p, "[\"");
        if (ks) {
            ks += 2;
            char *ke = strstr(ks, "\"]");
            if (ke) {
                *ke = '\0';
                char *eq = strchr(ke + 2, '=');
                if (eq) {
                    char *vs = strchr(eq, '"');
                    if (vs) {
                        vs++;
                        char *ve = strrchr(vs, '"');
                        if (ve) {
                            *ve = '\0';
                            on_kv(ks, vs);
                        }
                    }
                }
            }
        }
        if (!eol) break;
        p = eol + 1;
    }
    free(txt);
}
static bool s_reading = false; /* no saving while the lists are being read */
static void save_global_cb(void) {
    if (s_reading) return;
    FILE *fp = fopen(GLOBAL_CORE_FILE, "w");
    if (!fp) return;
    fprintf(fp, "return\n{\n");
    for (int i = 0; i < NUM_SYS_CORE_MAP; i++) {
        fprintf(fp, "\t[\"%s\"] = \"%s\",\n", s_global_overrides[i].key, s_global_overrides[i].val);
    }
    fprintf(fp, "}\n");
    fclose(fp);
}
static void save_game_cb(void) {
    if (s_reading) return;
    FILE *fp = fopen(GAME_CORE_FILE, "w");
    if (!fp) return;
    fprintf(fp, "return\n{\n");
    for (int i = 0; i < s_game_ov_count; i++) {
        fprintf(fp, "\t[\"%s\"] = \"%s\",\n", s_game_overrides[i].key, s_game_overrides[i].val);
    }
    fprintf(fp, "}\n");
    fclose(fp);
}
static void on_global_kv(const char *k, const char *v) {
    if (core_find_by_id(v)) cores_set_global_core(k, v);
}
static void on_game_kv(const char *k, const char *v) {
    if (core_find_by_id(v)) cores_set_game_override(k, v);
}
void cores_init(void) {
    for (int i = 0; i < NUM_SYS_CORE_MAP; i++) {
        snprintf(s_global_overrides[i].key, sizeof(s_global_overrides[i].key), "%s", s_sys_core_map[i].system_id);
        snprintf(s_global_overrides[i].val, sizeof(s_global_overrides[i].val), "%s", s_sys_core_map[i].rec_ra);
    }
    if (sys_does_file_exist(GLOBAL_CORE_FILE)) {
        s_reading = true;
        load_kv_lua(GLOBAL_CORE_FILE, on_global_kv);
        s_reading = false;
    } else {
        save_global_cb();
    }
    if (sys_does_file_exist(GAME_CORE_FILE)) {
        s_reading = true;
        load_kv_lua(GAME_CORE_FILE, on_game_kv);
        s_reading = false;
    } else {
        save_game_cb();
    }
}
const CoreDef *core_find_by_id(const char *core_id) {
    if (!core_id) return NULL;
    for (int i = 0; i < NUM_CORE_DEFS; i++) {
        if (strcmp(s_core_defs[i].core_id, core_id) == 0) return &s_core_defs[i];
    }
    return NULL;
}
void core_id_to_path(const char *core_id, char *out, int max_len) {
    if (!out || max_len <= 0) return;
    out[0] = '\0';
    const CoreDef *c = core_find_by_id(core_id);
    if (!c) return;
    snprintf(out, (size_t)max_len, "app0:/%s.self", c->core_file);
}
const char *cores_get_system_id_for_apptype(int app_type) {
    for (int i = 0; i < NUM_SYS_CORE_MAP; i++) {
        if (s_sys_core_map[i].app_type == app_type) return s_sys_core_map[i].system_id;
    }
    return NULL;
}
const char *cores_get_recommended(const char *system_id, bool emu4vita) {
    if (!system_id) return NULL;
    for (int i = 0; i < NUM_SYS_CORE_MAP; i++) {
        if (strcmp(s_sys_core_map[i].system_id, system_id) == 0) {
            return emu4vita ? s_sys_core_map[i].rec_e4 : s_sys_core_map[i].rec_ra;
        }
    }
    return NULL;
}
const char *cores_get_global_core(const char *system_id) {
    if (!system_id) return NULL;
    for (int i = 0; i < NUM_SYS_CORE_MAP; i++) {
        if (strcmp(s_global_overrides[i].key, system_id) == 0) return s_global_overrides[i].val;
    }
    return NULL;
}
void cores_set_global_core(const char *system_id, const char *core_id) {
    if (!system_id || !core_id) return;
    for (int i = 0; i < NUM_SYS_CORE_MAP; i++) {
        if (strcmp(s_global_overrides[i].key, system_id) == 0) {
            snprintf(s_global_overrides[i].val, sizeof(s_global_overrides[i].val), "%s", core_id);
            save_global_cb();
            return;
        }
    }
}
void cores_reset_global_cores(void) {
    for (int i = 0; i < NUM_SYS_CORE_MAP; i++) {
        snprintf(s_global_overrides[i].val, sizeof(s_global_overrides[i].val), "%s", s_sys_core_map[i].rec_ra);
    }
    save_global_cb();
}
const char *cores_get_game_override(const char *rom_path) {
    if (!rom_path) return NULL;
    for (int i = 0; i < s_game_ov_count; i++) {
        if (strcmp(s_game_overrides[i].key, rom_path) == 0) return s_game_overrides[i].val;
    }
    return NULL;
}
void cores_set_game_override(const char *rom_path, const char *core_id) {
    if (!rom_path || !rom_path[0]) return;
    if (!core_id || !core_id[0]) {
        for (int i = 0; i < s_game_ov_count; i++) {
            if (strcmp(s_game_overrides[i].key, rom_path) == 0) {
                memmove(&s_game_overrides[i], &s_game_overrides[i + 1],
                        (size_t)(s_game_ov_count - 1 - i) * sizeof(KvPair));
                s_game_ov_count--;
                save_game_cb();
                return;
            }
        }
        return;
    }
    for (int i = 0; i < s_game_ov_count; i++) {
        if (strcmp(s_game_overrides[i].key, rom_path) == 0) {
            snprintf(s_game_overrides[i].val, sizeof(s_game_overrides[i].val), "%s", core_id);
            save_game_cb();
            return;
        }
    }
    if (s_game_ov_count >= s_game_ov_cap) {
        s_game_ov_cap = s_game_ov_cap == 0 ? 32 : s_game_ov_cap * 2;
        s_game_overrides = (KvPair *)realloc(s_game_overrides, (size_t)s_game_ov_cap * sizeof(KvPair));
    }
    snprintf(s_game_overrides[s_game_ov_count].key, 512, "%s", rom_path);
    snprintf(s_game_overrides[s_game_ov_count].val, 128, "%s", core_id);
    s_game_ov_count++;
    save_game_cb();
}
void cores_reset_game_overrides(void) {
    s_game_ov_count = 0;
    save_game_cb();
}
static int get_core_sort_rank(const char *sys_id, const char *core_id) {
    const CoreDef *c = core_find_by_id(core_id);
    const char *ra = cores_get_recommended(sys_id, false);
    const char *e4 = cores_get_recommended(sys_id, true);
    if (ra && strcmp(core_id, ra) == 0) return 1;
    if (c && c->emulator == EMU_RETROARCH) return 2;
    if (e4 && strcmp(core_id, e4) == 0) return 3;
    if (c && c->emulator == EMU_EMU4VITA) return 4;
    return 5;
}
static const char *s_sort_sys = NULL;
static int cmp_core_ids(const void *a, const void *b) {
    const char *ca = *(const char *const *)a;
    const char *cb = *(const char *const *)b;
    int ra = get_core_sort_rank(s_sort_sys, ca);
    int rb = get_core_sort_rank(s_sort_sys, cb);
    if (ra != rb) return ra - rb;
    const CoreDef *da = core_find_by_id(ca);
    const CoreDef *db = core_find_by_id(cb);
    return strcasecmp(da ? da->display_name : ca, db ? db->display_name : cb);
}
int cores_get_available(const char *system_id, const char **out_ids, int max_out) {
    if (!system_id || !out_ids || max_out <= 0) return 0;
    int n = 0;
    for (int i = 0; i < NUM_CORE_DEFS && n < max_out; i++) {
        for (int s = 0; s_core_defs[i].systems[s]; s++) {
            if (strcmp(s_core_defs[i].systems[s], system_id) == 0) {
                out_ids[n++] = s_core_defs[i].core_id;
                break;
            }
        }
    }
    s_sort_sys = system_id;
    qsort(out_ids, (size_t)n, sizeof(const char *), cmp_core_ids);
    return n;
}
const char *cores_resolve_launch_core_id(int app_type, const char *rom_path) {
    const char *gov = cores_get_game_override(rom_path);
    if (gov && core_find_by_id(gov)) return gov;
    const char *sys_id = cores_get_system_id_for_apptype(app_type);
    const char *glob = cores_get_global_core(sys_id);
    if (glob && core_find_by_id(glob)) return glob;
    return cores_get_recommended(sys_id, false);
}
void cores_format_display_name(const char *system_id, const char *core_id, char *out, int max_len) {
    const CoreDef *c = core_find_by_id(core_id);
    if (!c) { snprintf(out, (size_t)max_len, "Unknown"); return; }
    const char *src = (c->emulator == EMU_EMU4VITA) ? lang_get(LK_Core_source_emu4vita)
                    : (c->emulator == EMU_REBOX)    ? ""
                                                    : lang_get(LK_Core_source_retroarch);
    if (c->emulator != EMU_REBOX && (!src || !src[0])) {
        src = (c->emulator == EMU_EMU4VITA) ? " (Emu4Vita++)" : " (RetroArch)";
    }
    const char *ra = cores_get_recommended(system_id, false);
    const char *e4 = cores_get_recommended(system_id, true);
    bool is_rec = (ra && strcmp(core_id, ra) == 0) || (e4 && strcmp(core_id, e4) == 0);
    snprintf(out, (size_t)max_len, "%s%s%s", is_rec ? "* " : "", c->display_name, src);
}
static int cmp_platform_apptypes(const void *a, const void *b) {
    int ta = *(const int *)a;
    int tb = *(const int *)b;
    const char *la = cat_get_label(apptype_to_showcat(ta));
    const char *lb = cat_get_label(apptype_to_showcat(tb));
    return strcasecmp(la, lb);
}
int cores_get_platform_list(int *out_app_types, int max_out) {
    int n = 0;
    for (int i = 0; i < NUM_SYS_CORE_MAP && n < max_out; i++) {
        out_app_types[n++] = s_sys_core_map[i].app_type;
    }
    qsort(out_app_types, (size_t)n, sizeof(int), cmp_platform_apptypes);
    return n;
}
