#include <ctype.h>
#include "core/lang.h"
#include "platform/vita_sys.h"
#include "platform/vita_gfx.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static const LangMeta s_langs[MF_LANG_COUNT] = {
    {  0, "EN",     "English (UK)" },
    {  1, "EN_USA", "English (US)" },
    {  2, "DE",     "Deutsch" },
    {  3, "FR",     "Français" },
    {  4, "IT",     "Italiano" },
    {  5, "SP",     "Español" },
    {  6, "PT",     "Português" },
    {  7, "SW",     "Svenska" },
    {  8, "RU",     "Русский" },
    {  9, "JA",     "日本語" },
    { 10, "CN_T",   "繁體中文" },
    { 11, "PL",     "Polski" },
    { 12, "NL",     "Nederlands" },
    { 13, "DA",     "Dansk" },
    { 14, "NO",     "Norsk" },
    { 15, "FI",     "Suomi" },
    { 16, "TR",     "Türkçe" },
    { 17, "KO",     "한국어" },
    { 18, "CN_S",   "简体中文" },
    { 19, "JA_ryu", "日本語 (琉球)" },
    { 20, "HU",     "Magyar" },
    { 21, "PT_BR",  "Português (Brasil)" }
};
static uint8_t *s_pack_buf = NULL;
static uint32_t s_pack_count = 0;
static const uint32_t *s_offsets = NULL;
static const char *s_pool = NULL;
static size_t s_pool_size = 0;
static int s_cur_lang = 0;
void lang_shutdown(void) {
    free(s_pack_buf);
    s_pack_buf = NULL;
    s_pack_count = 0;
    s_offsets = NULL;
    s_pool = NULL;
    s_pool_size = 0;
}
bool lang_is_available(int lang_id) {
    if (lang_id < 0 || lang_id >= MF_LANG_COUNT) return false;
    return true;
}
bool lang_load(int lang_id) {
    if (!lang_is_available(lang_id)) lang_id = 0;
    s_cur_lang = lang_id;
    const char *code = s_langs[lang_id].code;
    gfx_set_font_by_lang(code);
    char path[128];
    snprintf(path, sizeof(path), "app0:/data/lang/%s.mfl", code);
    size_t sz = 0;
    uint8_t *buf = (uint8_t *)sys_read_file_all(path, &sz);
    if (!buf && lang_id != 0) {
        buf = (uint8_t *)sys_read_file_all("app0:/data/lang/EN.mfl", &sz);
    }
    if (!buf || sz < 8 || memcmp(buf, "MFL1", 4) != 0) {
        free(buf);
        return false;
    }
    uint32_t count = 0;
    memcpy(&count, buf + 4, 4);
    size_t hdr_sz = 8 + (size_t)count * 4;
    if (sz <= hdr_sz) {
        free(buf);
        return false;
    }
    free(s_pack_buf);
    s_pack_buf = buf;
    s_pack_count = count;
    s_offsets = (const uint32_t *)(buf + 8);
    s_pool = (const char *)(buf + hdr_sz);
    s_pool_size = sz - hdr_sz;
    return true;
}
static bool s_swap_xo = false;
void lang_set_swap_xo(bool on) { s_swap_xo = on; }
static bool wordch(char c) { return isalnum((unsigned char)c) || c == '-' || c == '_' || c == '.'; }
const char *lang_xo(const char *s) {
    static char buf[4][2048];
    static int n = 0;
    if (!s_swap_xo || !s) return s;
    char *d = buf[n = (n + 1) & 3];
    size_t i = 0;
    for (; s[i] && i < sizeof(buf[0]) - 1; i++) {
        char c = s[i];
        bool lone = (c == 'X' || c == 'O') && (i == 0 || !wordch(s[i - 1]) || (i >= 2 && s[i - 2] == '\\'))
                    && (!wordch(s[i + 1]) || (s[i + 1] == '.' && !isalnum((unsigned char)s[i + 2])));
        d[i] = lone ? (c == 'X' ? 'O' : 'X') : c;
    }
    d[i] = '\0';
    return d;
}
const char *lang_get(LangKey key) {
    uint32_t idx = (uint32_t)key;
    if (s_pack_buf && idx < s_pack_count) {
        uint32_t off = s_offsets[idx];
        if (off < s_pool_size) {
            return key == LK_Swap_X_and_O_buttons_colon ? s_pool + off : lang_xo(s_pool + off);
        }
    }
    return "";
}
const char *lang_get_display_name(int lang_id) {
    if (lang_id < 0 || lang_id >= MF_LANG_COUNT) return "English (UK)";
    return s_langs[lang_id].display_name;
}
int lang_default_from_vita_system(int v) {
    switch (v) {
        case 0:  return 9;
        case 1:  return 1;
        case 2:  return 3;
        case 3:  return 5;
        case 4:  return 2;
        case 5:  return 4;
        case 6:  return 12;
        case 7:  return 6;
        case 8:  return 8;
        case 9:  return 17;
        case 10: return 10;
        case 11: return 18;
        case 12: return 15;
        case 13: return 7;
        case 14: return 13;
        case 15: return 14;
        case 16: return 11;
        case 17: return 21;
        case 18: return 0;
        case 19: return 16;
        case 20: return 5;
        default: return 0;
    }
}
bool lang_is_wide_info_screen(int lang_id) {
    return lang_id == 3 || lang_id == 20;
}
int lang_setting_x_offset(int lang_id) {
    switch (lang_id) {
        case 2: case 3: case 5: case 6: case 8: case 9:
        case 12: case 16: case 19: case 20: case 21:
            return 460;
        default:
            return 400;
    }
}
const char *lang_guide_heading(int idx) {
    static const char *headings[7] = {
        "Adding games",
        "",
        "Custom game covers & backgrounds",
        "Custom wallpaper & music",
        "Control shortcuts",
        "About",
        "Where is my data?"
    };
    if (idx < 1 || idx > 7) return "";
    return headings[idx - 1];
}
const char *lang_guide_content(int idx) {
    static const char *contents[7] = {
        "Game folders:\nPut your games in 'ux0:/data/ModernFlow/ROMS/', or set your own folders in 'Settings' > 'Scanning & Emulators' > 'Edit game directories'.\n\nThen use 'Rescan' on the same page. Vita games, cartridges, PSP, PS1 and homebrew apps are found automatically.\n\nFilenames:\nName ROMs with the no-intro convention, e.g. 'Sonic (USA)', so covers can be found and downloaded.",
        "",
        "Covers:\nSave custom covers in 'ux0:/data/ModernFlow/COVERS/' and backgrounds in 'BACKGROUNDS/' (matching the App ID or game name as .png).\n\nYou can also pick, download, or crop custom artwork directly from Game Details > Artwork.",
        "Wallpaper:\nSave wallpapers in 'ux0:/data/ModernFlow/WALLPAPER/'. Use .jpg or .png at 960 x 544 px (the screen size).\n\nMusic:\nSave songs in 'ux0:/data/ModernFlow/MUSIC/'. They must be .ogg or .mp3.\n\nYou can turn music on or off in 'Settings' > 'Audio'.",
        "Left / Right: move through games. Hold to scroll faster.\n\nUp: recent games and the category bar.\n\nX: launch the game.  Triangle: game details.\n\nO: go back, and switch between the row and the grid.\n\nSquare: collections menu.  Select: search.\n\nStart: settings menu.\n\nL / R: change category.  Down + L / R: jump to the next letter.",
        "ModernFlow is a native C launcher for the PS Vita with six themes: PSish, DECKish, XISH, NSWish, Flixish and Cartridge.\n\n"
        "Artwork can be downloaded from Libretro, HexFlow Covers, LaunchBox GamesDB and SteamGridDB, or reused from RetroArch and RetroFlow.\n\n"
        "Credits:\n"
        "- HexFlow: VitaHex | RetroFlow & RETROLNCR: jimbob4000\n"
        "- AutoBoot & vita2d: Rinnegatamante\n"
        "- Adrenaline / ABM: TheFloW, Isage, LMAN, ONElua, shoui520\n"
        "- Vita Auto Launcher: Fanatiikon | BetterTrackPlug & VitaSDK | UI Sounds: AI-made",
        "ModernFlow keeps its data in 'ux0:/data/ModernFlow/':\nROMS, COVERS, BACKGROUNDS, LOGOS, WALLPAPER, MUSIC, CACHE, DATABASES, TITLES, COLLECTIONS, CUSTOM, ICONS, logs and settings.\n\nTo reuse or import RetroFlow art and lists, open 'Settings' > 'Scanning & Emulators' > 'RetroFlow'.\n\nBack up, restore or reset your data in 'Settings' > 'System & Preferences' > 'Data & Backup'."
    };
    if (idx < 1 || idx > 7) return "";
    return lang_xo(contents[idx - 1]);
}
