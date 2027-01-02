#include "core/config.h"
#include "core/systems.h"
#include "core/lang.h"
#include "platform/vita_sys.h"
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
AppState g_app;
const uint8_t COLOR_WHEEL_RGB[MF_COLOR_WHEEL_COUNT][3] = {
    {220,  30,  30},
    {255,  10,  50},
    {235,  80,  30},
    {245, 130,  20},
    {250, 175,  20},
    {250, 225,  30},
    {150, 205,  45},
    { 40, 160,  65},
    { 16, 124,  16},
    { 15, 155, 145},
    {  0, 180, 255},
    { 25, 100, 220},
    {  2,  72, 158},
    { 85,  65, 205},
    {145,  50, 190},
    {195,  35, 125},
    {  0,   0,   0},
    {128, 128, 128},
    {255, 255, 255},
};
const char *COLOR_WHEEL_NAMES[MF_COLOR_WHEEL_COUNT] = {
    "Red", "Neon Red", "Red-Orange", "Orange", "Yellow-Orange", "Yellow", "Yellow-Green",
    "Green", "Xbox Green", "Blue-Green", "Neon Blue", "Blue", "PlayStation Blue", "Blue-Violet",
    "Violet", "Red-Violet", "Black", "Grey", "White"
};
void gamelist_init(GameList *gl) {
    gl->items = NULL;
    gl->count = 0;
    gl->capacity = 0;
}
void gamelist_free(GameList *gl) {
    free(gl->items);
    gl->items = NULL;
    gl->count = 0;
    gl->capacity = 0;
}
void gamelist_clear(GameList *gl) {
    gl->count = 0;
}
GameEntry *gamelist_add(GameList *gl, const GameEntry *entry) {
    if (gl->count >= gl->capacity) {
        int nc = gl->capacity == 0 ? 16 : gl->capacity * 2;
        GameEntry *tmp = (GameEntry *)realloc(gl->items, (size_t)nc * sizeof(GameEntry));
        if (!tmp) return NULL;
        gl->items = tmp;
        gl->capacity = nc;
    }
    gl->items[gl->count] = *entry;
    return &gl->items[gl->count++];
}
void gamelist_remove_at(GameList *gl, int idx) {
    if (idx < 0 || idx >= gl->count) return;
    if (idx < gl->count - 1) {
        memmove(&gl->items[idx], &gl->items[idx + 1], (size_t)(gl->count - 1 - idx) * sizeof(GameEntry));
    }
    gl->count--;
}
typedef struct { char key[280]; int val; } IntMapItem;
static IntMapItem *s_compat_map = NULL; static int s_compat_n = 0; static int s_compat_cap = 0;
static char (*s_hidden_cats)[64] = NULL; static int s_hcat_n = 0; static int s_hcat_cap = 0;
static char (*s_hidden_cols)[128] = NULL; static int s_hcol_n = 0; static int s_hcol_cap = 0;
static char (*s_fav_names)[256] = NULL; static int s_fav_n = 0; static int s_fav_cap = 0;
static IntMapItem *s_ov_map = NULL; static int s_ov_n = 0; static int s_ov_cap = 0;
static IntMapItem *s_cartcol_map = NULL; static int s_cartcol_n = 0; static int s_cartcol_cap = 0;
typedef struct {
    char          key[280];
    CartLabelCrop crop;
} CropMapItem;
static CropMapItem *s_cartcrop_map = NULL; static int s_cartcrop_n = 0; static int s_cartcrop_cap = 0;
typedef struct { char key[256]; int cover; int bg; int logo; int enlarged; int square; int cart; } ArtSrcItem;
static ArtSrcItem *s_art_src = NULL; static int s_art_src_n = 0; static int s_art_src_cap = 0;
static uint32_t s_lk_gen = 1;
typedef struct { uint32_t gen; int style, app_type, kind; char name[96]; bool found; CartLabelCrop crop; } CropMemo;
typedef struct { uint32_t gen; int style, kind; char name[96]; int val; } SrcMemo;
static CropMemo s_crop_memo[64];
static SrcMemo s_src_memo[64];
static unsigned lk_hash(const char *n, int a, int b) { unsigned h = 2166136261u ^ (unsigned)a ^ ((unsigned)b << 8); while (*n) h = (h ^ (unsigned char)*n++) * 16777619u; return h & 63u; }
void config_theme_defaults(AppConfig *cfg) {
    cfg->themeColor = 17;
    cfg->deckThemeColor = 14;
    cfg->xishThemeColor = 8;
    cfg->nswThemeColor = 1;
    cfg->ps5PanelColor = 0;
    cfg->deckPanelColor = 0;
    cfg->xishPanelColor = 0;
    cfg->nswPanelColor = 11;
    cfg->flixThemeColor = 0;
    cfg->flixPanelColor = 0;
    cfg->ps5HighlightColor = 19;
    cfg->deckHighlightColor = 19;
    cfg->xishHighlightColor = 9;
    cfg->nswHighlightColor = 19;
    cfg->flixHighlightColor = 19;
    cfg->ps5ViewStyle = 1;
    for (int v = 0; v < MF_VIEW_COUNT; v++) {
        cfg->viewBgMode[v] = 0;
        cfg->viewWall[v] = 1;
    }
    cfg->viewCoverShape[0] = 2; cfg->viewCoverShape[1] = 1; cfg->viewCoverShape[2] = 2; cfg->viewCoverShape[3] = 2; cfg->viewCoverShape[4] = 2; cfg->viewCoverShape[5] = 1;
    cfg->viewCoverEdge[0] = 2;  cfg->viewCoverEdge[1] = 1;  cfg->viewCoverEdge[2] = 1;  cfg->viewCoverEdge[3] = 1;  cfg->viewCoverEdge[4] = 0;  cfg->viewCoverEdge[5] = 0;
    cfg->ps5CarouselLayout = 0;
    cfg->ps5SmoothBounce   = 0;
    cfg->ps5DynamicTheme   = 0;
    cfg->deckLayoutMode    = 1;
    cfg->deckUiSounds      = 1;
    cfg->themeUiSounds     = 1;
    cfg->sfxVolume         = 70;
    cfg->bgTransition = 1;
    for (int v = 0; v < MF_VIEW_COUNT; v++) { cfg->coverSize[v] = 1; cfg->focusZoom[v] = 2; }
    cfg->cartThemeMode  = 0;
    cfg->cartPattern    = 0;
    cfg->cartPatOpacity = 10;
    cfg->cartVignette   = 42;
    cfg->showInfoInMain = 1;
    cfg->ps5ShowRecent = 1;
    cfg->ps5ShowFooterHints = 1;
    cfg->ps5ShowGameCount = 1;
    cfg->xishShowRecent = 1;
    cfg->xishShowFooterHints = 1;
    cfg->xishShowGameCount = 1;
    cfg->setBackground = cfg->viewWall[cfg->ps5ViewStyle];
}
void config_reset_theme(void) {
    config_theme_defaults(&g_app.cfg);
    config_save();
}
static void config_init_defaults(AppConfig *cfg) {
    memset(cfg, 0, sizeof(*cfg));
    cfg->setReflections = 1;
    cfg->setSounds = 1;
    cfg->setMusic = 1;
    cfg->setBackground = 1;
    cfg->setLanguage = 0;
    cfg->showView = 7;
    cfg->showHomebrews = 1;
    cfg->startupScan = 0;
    cfg->startCategory = 1;
    cfg->showRecentlyPlayed = 1;
    cfg->showAll = 1;
    cfg->Adrenaline_roms = 5;
    cfg->Game_Backgrounds = 1;
    cfg->hdBackgrounds = 1;
    cfg->artSourcesMask = ART_DL_DEFAULT;
    cfg->useRetroFlowArt = 0;
    cfg->setMusicShuffle = 1;
    cfg->setSwap_X_O_buttons = 0;
    cfg->setAdrPSButton = 0;
    cfg->showHidden = 0;
    cfg->hiddenShortcut = 1;
    cfg->showCollections = 1;
    cfg->filterGames = 0;
    cfg->showMissingCovers = 1;
    cfg->smoothScrolling = 1;
    cfg->set2DViews = 1;
    cfg->setChangeViews = 0;
    cfg->setTime = 0;
    cfg->setCRCScan = 1;
    cfg->showSysApps = 1;
    cfg->setPSPExtractBG = 0;
    cfg->setShowCores = 0;
    cfg->setScanCartridges = 0;
    snprintf(cfg->startCategory_collection, sizeof(cfg->startCategory_collection), "not_set");
    snprintf(cfg->username, sizeof(cfg->username), "Player");
    config_theme_defaults(cfg);
}
void config_init(void) {
    bool first_setup = !sys_does_file_exist(MF_DATA_DIR "/config.dat") ||
                       !sys_does_dir_exist(MF_BACKGROUNDS_DIR "/Nintendo - Nintendo 3DS");
    if (first_setup) {
        sys_create_dir_recursive(MF_DATA_DIR);
        sys_create_dir_recursive(MF_CACHE_DIR);
        sys_create_dir_recursive(MF_COVERS_DIR);
        sys_create_dir_recursive(MF_BACKGROUNDS_DIR);
        sys_create_dir_recursive(MF_ICONS_DIR);
        sys_create_dir_recursive(MF_WALLPAPER_DIR);
        sys_create_dir_recursive(MF_MUSIC_DIR);
        sys_create_dir_recursive(MF_ROMS_DIR);
        sys_create_dir_recursive(MF_TITLES_DIR);
        sys_create_dir_recursive(MF_COLLECTIONS_DIR);
        sys_create_dir_recursive(MF_DATABASES_DIR);
        for (int i = 0; i < sys_def_count(); i++) {
            const SystemDef *sd = sys_def_at(i);
            if (sd->default_rom_dir && strncmp(sd->default_rom_dir, MF_ROMS_DIR, strlen(MF_ROMS_DIR)) == 0) {
                sys_create_dir_recursive(sd->default_rom_dir);
            }
            if (sd->cover_folder) {
                char p[512];
                snprintf(p, sizeof(p), "%s/%s", MF_COVERS_DIR, sd->cover_folder);
                sys_create_dir_recursive(p);
                snprintf(p, sizeof(p), "%s/%s", MF_BACKGROUNDS_DIR, sd->cover_folder);
                sys_create_dir_recursive(p);
            }
        }
        if (!sys_does_file_exist(MF_DATA_DIR "/overrides.dat")) sys_write_file_all(MF_DATA_DIR "/overrides.dat", " ", 1);
        if (!sys_does_file_exist(MF_DATA_DIR "/favorites.dat")) sys_write_file_all(MF_DATA_DIR "/favorites.dat", " ", 1);
    }
    config_init_defaults(&g_app.cfg);
    config_load();
    config_load_username();
    config_load_default_apps();
    config_load_compat();
    config_load_hidden_categories();
    config_load_hidden_collections();
    config_load_favorites();
    config_load_overrides();
    config_load_cart_colors();
    config_load_cart_crops();
    config_load_new_games();
    config_load_art_sources();
    config_scan_wallpapers();
}
static bool parse_named_int(const char *str, const char *key, int *out) {
    size_t klen = strlen(key);
    const char *p = str;
    while ((p = strstr(p, key)) != NULL) {
        if ((p == str || p[-1] == '\n' || p[-1] == '\r') && p[klen] == '=') {
            *out = atoi(p + klen + 1);
            return true;
        }
        p += klen;
    }
    return false;
}
void config_load(void) {
    size_t sz = 0;
    char *str = (char *)sys_read_file_all(MF_DATA_DIR "/config.dat", &sz);
    if (!str) {
        g_app.cfg.setLanguage = lang_default_from_vita_system(sys_get_language());
        if (!lang_is_available(g_app.cfg.setLanguage)) g_app.cfg.setLanguage = 0;
        config_save();
        return;
    }
    int vec[64];
    int vcount = 0;
    const char *p = str;
    while (*p && vcount < 64) {
        if (*p == '-' && isdigit((unsigned char)p[1])) {
            vec[vcount++] = (int)strtol(p, (char **)&p, 10);
        } else if (isdigit((unsigned char)*p)) {
            vec[vcount++] = (int)strtol(p, (char **)&p, 10);
        } else {
            p++;
        }
    }
    AppConfig *c = &g_app.cfg;
    if (vcount >= 1)  c->setReflections = vec[0];
    if (vcount >= 2)  c->setSounds = vec[1];
    if (vcount >= 3)  c->themeColor = vec[2];
    if (vcount >= 4)  c->setBackground = vec[3];
    if (vcount >= 5)  c->setLanguage = vec[4];
    if (!lang_is_available(c->setLanguage)) c->setLanguage = 0;
    if (vcount >= 6)  c->showView = vec[5];
    if (vcount >= 7)  c->showHomebrews = vec[6];
    if (vcount >= 8)  c->startupScan = vec[7];
    if (vcount >= 9)  c->startCategory = vec[8];
    if (vcount >= 10) c->showRecentlyPlayed = vec[9];
    if (vcount >= 11) c->showAll = vec[10];
    if (vcount >= 12) c->Adrenaline_roms = vec[11];
    if (vcount >= 13) c->Game_Backgrounds = vec[12];
    if (vcount >= 14) c->setMusic = vec[13];
    if (vcount >= 15) c->setMusicShuffle = vec[14];
    if (vcount >= 17) c->setAdrPSButton = vec[16];
    if (vcount >= 18) c->showHidden = 0;
    if (vcount >= 19) c->showCollections = vec[18];
    if (vcount >= 20) c->filterGames = (vec[19] == 2) ? 0 : vec[19];
    if (vcount >= 21) c->showMissingCovers = vec[20];
    if (vcount >= 22) c->smoothScrolling = vec[21];
    if (vcount >= 23) c->set2DViews = vec[22];
    if (vcount >= 24) c->setChangeViews = vec[23];
    if (vcount >= 25) c->setTime = vec[24];
    if (vcount >= 26) c->setCRCScan = vec[25];
    if (vcount >= 27) c->showSysApps = vec[26];
    if (vcount >= 28) c->setPSPExtractBG = vec[27];
    if (vcount >= 29) c->setShowCores = vec[28];
    if (vcount >= 30) c->setScanCartridges = vec[29];
    c->setScanCartridges = 0;
    if (vcount >= 31 && vec[30] >= 0 && vec[30] <= MF_COLOR_WHEEL_COUNT) c->ps5PanelColor = vec[30];
    int tmp = 0;
    if (parse_named_int(str, "Swap_X_O_buttons", &tmp)) c->setSwap_X_O_buttons = tmp;
    if (parse_named_int(str, "Debug_log", &tmp)) c->debugLog = tmp ? 1 : 0;
    if (parse_named_int(str, "View_style", &tmp) && tmp >= 0 && tmp < MF_VIEW_COUNT) c->ps5ViewStyle = tmp;
    if (parse_named_int(str, "DECKish_Color", &tmp) && tmp >= 0 && tmp < MF_COLOR_WHEEL_COUNT) c->deckThemeColor = tmp;
    if (parse_named_int(str, "Xish_Color", &tmp) && tmp >= 0 && tmp < MF_COLOR_WHEEL_COUNT) c->xishThemeColor = tmp;
    if (parse_named_int(str, "NSWish_Color", &tmp) && tmp >= 0 && tmp < MF_COLOR_WHEEL_COUNT) c->nswThemeColor = tmp;
    if (parse_named_int(str, "Flixish_Color", &tmp) && tmp >= 0 && tmp < MF_COLOR_WHEEL_COUNT) c->flixThemeColor = tmp;
    if (parse_named_int(str, "DECKish_Panel_Color", &tmp) && tmp >= 0 && tmp <= MF_COLOR_WHEEL_COUNT) c->deckPanelColor = tmp;
    if (parse_named_int(str, "Xish_Panel_Color", &tmp) && tmp >= 0 && tmp <= MF_COLOR_WHEEL_COUNT) c->xishPanelColor = tmp;
    if (parse_named_int(str, "NSWish_Panel_Color", &tmp) && tmp >= 0 && tmp <= MF_COLOR_WHEEL_COUNT) c->nswPanelColor = tmp;
    if (parse_named_int(str, "Flixish_Panel_Color", &tmp) && tmp >= 0 && tmp <= MF_COLOR_WHEEL_COUNT) c->flixPanelColor = tmp;
    if (parse_named_int(str, "Highlight_Color", &tmp) && tmp >= 0 && tmp <= MF_COLOR_WHEEL_COUNT) c->ps5HighlightColor = tmp;
    if (parse_named_int(str, "DECKish_Highlight_Color", &tmp) && tmp >= 0 && tmp <= MF_COLOR_WHEEL_COUNT) c->deckHighlightColor = tmp;
    if (parse_named_int(str, "Xish_Highlight_Color", &tmp) && tmp >= 0 && tmp <= MF_COLOR_WHEEL_COUNT) c->xishHighlightColor = tmp;
    if (parse_named_int(str, "NSWish_Highlight_Color", &tmp) && tmp >= 0 && tmp <= MF_COLOR_WHEEL_COUNT) c->nswHighlightColor = tmp;
    if (parse_named_int(str, "Flixish_Highlight_Color", &tmp) && tmp >= 0 && tmp <= MF_COLOR_WHEEL_COUNT) c->flixHighlightColor = tmp;
    static const char *bgKeys[MF_VIEW_COUNT]   = { "PSish_BG_Source", "DECKish_BG_Source", "Xish_BG_Source", "NSWish_BG_Source", "Cartridge_BG_Source", "Flixish_BG_Source" };
    static const char *wallKeys[MF_VIEW_COUNT] = { "PSish_Wallpaper", "DECKish_Wallpaper", "Xish_Wallpaper", "NSWish_Wallpaper", "Cartridge_Wallpaper", "Flixish_Wallpaper" };
    static const char *shpKeys[MF_VIEW_COUNT]  = { "PSish_Cover_Shape", "DECKish_Cover_Shape", "Xish_Cover_Shape", "NSWish_Cover_Shape", "Cartridge_Cover_Shape", "Flixish_Cover_Shape" };
    static const char *edgKeys[MF_VIEW_COUNT]  = { "PSish_Cover_Edge", "DECKish_Cover_Edge", "Xish_Cover_Edge", "NSWish_Cover_Edge", "Cartridge_Cover_Edge", "Flixish_Cover_Edge" };
    for (int v = 0; v < MF_VIEW_COUNT; v++) {
        if (parse_named_int(str, bgKeys[v], &tmp) && (tmp == 0 || tmp == 1)) c->viewBgMode[v] = tmp;
        if (parse_named_int(str, wallKeys[v], &tmp)) c->viewWall[v] = tmp; else c->viewWall[v] = c->setBackground;
        if (parse_named_int(str, shpKeys[v], &tmp) && tmp >= 0 && tmp <= 2) c->viewCoverShape[v] = tmp;
        if (parse_named_int(str, edgKeys[v], &tmp) && tmp >= 0 && tmp <= 2) c->viewCoverEdge[v] = tmp;
    }
    if (parse_named_int(str, "PSish_Carousel_Layout", &tmp) && (tmp == 0 || tmp == 1)) c->ps5CarouselLayout = tmp;
    if (parse_named_int(str, "PSish_Smooth_Bounce", &tmp) && (tmp == 0 || tmp == 1)) c->ps5SmoothBounce = tmp;
    if (parse_named_int(str, "PSish_Dynamic_Theme", &tmp) && tmp >= 0 && tmp <= 3) c->ps5DynamicTheme = tmp;
    if (parse_named_int(str, "DECKish_Layout_Mode", &tmp) && (tmp == 0 || tmp == 1)) c->deckLayoutMode = tmp;
    if (parse_named_int(str, "DECKish_UI_Sounds", &tmp) && (tmp == 0 || tmp == 1)) c->deckUiSounds = tmp;
    if (parse_named_int(str, "Theme_UI_Sounds", &tmp) && (tmp == 0 || tmp == 1)) c->themeUiSounds = tmp;
    if (parse_named_int(str, "SFX_Volume", &tmp) && tmp >= 10 && tmp <= 100) c->sfxVolume = (tmp / 10) * 10;
    if (parse_named_int(str, "BG_Transition", &tmp) && tmp >= 0 && tmp <= 6) c->bgTransition = tmp;
    if (parse_named_int(str, "Cartridge_Theme_Mode", &tmp) && tmp >= 0 && tmp <= 3) c->cartThemeMode = tmp;
    if (parse_named_int(str, "Cartridge_Pattern", &tmp) && tmp >= 0 && tmp <= 3) c->cartPattern = tmp;
    if (parse_named_int(str, "Cartridge_Pat_Opacity", &tmp) && tmp >= 0 && tmp <= 40) c->cartPatOpacity = tmp;
    if (parse_named_int(str, "Cartridge_Vignette", &tmp) && tmp >= 0 && tmp <= 80) c->cartVignette = tmp;
    if (parse_named_int(str, "Show_Info_Main", &tmp) && (tmp == 0 || tmp == 1)) c->showInfoInMain = tmp;
    if (parse_named_int(str, "PS5_Show_Recent", &tmp) && (tmp == 0 || tmp == 1)) c->ps5ShowRecent = tmp;
    if (parse_named_int(str, "PS5_Show_Footer_Hints", &tmp) && (tmp == 0 || tmp == 1)) c->ps5ShowFooterHints = tmp;
    if (parse_named_int(str, "PS5_Show_Game_Count", &tmp) && (tmp == 0 || tmp == 1)) c->ps5ShowGameCount = tmp;
    if (parse_named_int(str, "Xish_Show_Recent", &tmp) && (tmp == 0 || tmp == 1)) c->xishShowRecent = tmp;
    if (parse_named_int(str, "Xish_Show_Footer_Hints", &tmp) && (tmp == 0 || tmp == 1)) c->xishShowFooterHints = tmp;
    if (parse_named_int(str, "Xish_Show_Game_Count", &tmp) && (tmp == 0 || tmp == 1)) c->xishShowGameCount = tmp;
    if (parse_named_int(str, "HD_Backgrounds", &tmp) && (tmp == 0 || tmp == 1)) c->hdBackgrounds = tmp;
    if (parse_named_int(str, "Art_Sources_Mask", &tmp) && tmp > 0 && tmp <= 15) c->artSourcesMask = tmp;
    if (parse_named_int(str, "Use_RetroFlow_Art", &tmp) && (tmp == 0 || tmp == 1)) c->useRetroFlowArt = tmp;
    if (parse_named_int(str, "Hidden_Shortcut", &tmp) && (tmp == 0 || tmp == 1)) c->hiddenShortcut = tmp;
    for (int v = 0; v < MF_VIEW_COUNT; v++) {
        char kn[32];
        snprintf(kn, sizeof(kn), "Cover_Size_%d", v);
        if (parse_named_int(str, kn, &tmp) && tmp >= 0 && tmp <= 3) c->coverSize[v] = tmp;
        snprintf(kn, sizeof(kn), "Focus_Zoom_%d", v);
        if (parse_named_int(str, kn, &tmp) && tmp >= 0 && tmp <= 4) c->focusZoom[v] = tmp;
    }
    const char *sc = strstr(str, "Startup_Collection=");
    if (sc) {
        sc += strlen("Startup_Collection=");
        size_t i = 0;
        while (sc[i] && sc[i] != '\n' && sc[i] != '\r' && sc[i] != ' ' && i < sizeof(c->startCategory_collection) - 1) {
            c->startCategory_collection[i] = sc[i];
            i++;
        }
        c->startCategory_collection[i] = '\0';
    }
    c->setBackground = c->viewWall[c->ps5ViewStyle];
    if (c->themeColor < 0 || c->themeColor >= MF_COLOR_WHEEL_COUNT) c->themeColor = 17;
    free(str);
}
unsigned g_tab_vis_rev = 0;
void config_save(void) {
    g_tab_vis_rev++;
    AppConfig *c = &g_app.cfg;
    FILE *fp = fopen(MF_DATA_DIR "/config.dat", "w");
    if (!fp) return;
    fprintf(fp,
        "Reflections=%d \n"
        "Sounds=%d \n"
        "Color=%d \n"
        "Background=%d \n"
        "Language=%d \n"
        "View=%d \n"
        "Homebrews=%d \n"
        "Scan=%d \n"
        "Category=%d \n"
        "Recent=%d \n"
        "All=%d \n"
        "Adrenaline_rom_location=%d \n"
        "Game_Backgrounds=%d \n"
        "Music=%d \n"
        "Music_Shuffle=%d \n"
        "Swap_X_O_buttons=%d \n"
        "Adrenaline_PS_Button=%d \n"
        "Show_hidden_games=%d \n"
        "Show_collections=%d \n"
        "Filter_Games=%d \n"
        "Show_missing_covers=%d \n"
        "Smooth_scrolling=%d \n"
        "Two_D_views=%d \n"
        "Change_views=%d \n"
        "Time=%d \n"
        "CRC=%d \n"
        "Show_System_Apps=%d \n"
        "Extract_PSP_backgrounds=%d \n"
        "Show_cores=%d \n"
        "Scan_cartridges=%d \n"
        "Panel_color=%d \n"
        "View_style=%d \n"
        "DECKish_Color=%d \n"
        "Xish_Color=%d \n"
        "DECKish_Panel_Color=%d \n"
        "Xish_Panel_Color=%d \n"
        "Highlight_Color=%d \n"
        "DECKish_Highlight_Color=%d \n"
        "Xish_Highlight_Color=%d \n"
        "PSish_BG_Source=%d \n"
        "DECKish_BG_Source=%d \n"
        "Xish_BG_Source=%d \n"
        "PSish_Wallpaper=%d \n"
        "DECKish_Wallpaper=%d \n"
        "Xish_Wallpaper=%d \n"
        "NSWish_Color=%d \n"
        "NSWish_Panel_Color=%d \n"
        "NSWish_Highlight_Color=%d \n"
        "NSWish_BG_Source=%d \n"
        "NSWish_Wallpaper=%d \n"
        "Cartridge_BG_Source=%d \n"
        "Cartridge_Wallpaper=%d \n"
        "PSish_Cover_Shape=%d \n"
        "DECKish_Cover_Shape=%d \n"
        "Xish_Cover_Shape=%d \n"
        "NSWish_Cover_Shape=%d \n"
        "Cartridge_Cover_Shape=%d \n"
        "PSish_Cover_Edge=%d \n"
        "DECKish_Cover_Edge=%d \n"
        "Xish_Cover_Edge=%d \n"
        "NSWish_Cover_Edge=%d \n"
        "Cartridge_Cover_Edge=%d \n"
        "PSish_Carousel_Layout=%d \n"
        "PSish_Smooth_Bounce=%d \n"
        "PSish_Dynamic_Theme=%d \n"
        "DECKish_Layout_Mode=%d \n"
        "DECKish_UI_Sounds=%d \n"
        "Theme_UI_Sounds=%d \n"
        "SFX_Volume=%d \n"
        "Color_Palette=3 \n"
        "BG_Transition=%d \n"
        "Cover_Size_0=%d \n" "Cover_Size_1=%d \n" "Cover_Size_2=%d \n" "Cover_Size_3=%d \n" "Cover_Size_4=%d \n" "Cover_Size_5=%d \n"
        "Focus_Zoom_0=%d \n" "Focus_Zoom_1=%d \n" "Focus_Zoom_2=%d \n" "Focus_Zoom_3=%d \n" "Focus_Zoom_4=%d \n" "Focus_Zoom_5=%d \n"
        "Flixish_Color=%d \n" "Flixish_Panel_Color=%d \n" "Flixish_Highlight_Color=%d \n"
        "Flixish_BG_Source=%d \n" "Flixish_Wallpaper=%d \n" "Flixish_Cover_Shape=%d \n" "Flixish_Cover_Edge=%d \n"
        "Cartridge_Theme_Mode=%d \n" "Cartridge_Pattern=%d \n" "Cartridge_Pat_Opacity=%d \n" "Cartridge_Vignette=%d \n"
        "Show_Info_Main=%d \n"
        "PS5_Show_Recent=%d \n"
        "PS5_Show_Footer_Hints=%d \n"
        "PS5_Show_Game_Count=%d \n"
        "Xish_Show_Recent=%d \n"
        "Xish_Show_Footer_Hints=%d \n"
        "Xish_Show_Game_Count=%d \n"
        "HD_Backgrounds=%d \n"
        "Art_Sources_Mask=%d \n"
        "Use_RetroFlow_Art=%d \n"
        "Hidden_Shortcut=%d \n"
        "Debug_log=%d \n"
        "Startup_Collection=%s",
        c->setReflections, c->setSounds, c->themeColor, c->setBackground, c->setLanguage,
        c->showView, c->showHomebrews, c->startupScan, c->startCategory, c->showRecentlyPlayed,
        c->showAll, c->Adrenaline_roms, c->Game_Backgrounds, c->setMusic, c->setMusicShuffle,
        c->setSwap_X_O_buttons, c->setAdrPSButton, c->showHidden, c->showCollections,
        c->filterGames, c->showMissingCovers, c->smoothScrolling, c->set2DViews,
        c->setChangeViews, c->setTime, c->setCRCScan, c->showSysApps, c->setPSPExtractBG,
        c->setShowCores, c->setScanCartridges, c->ps5PanelColor, c->ps5ViewStyle,
        c->deckThemeColor, c->xishThemeColor, c->deckPanelColor, c->xishPanelColor,
        c->ps5HighlightColor, c->deckHighlightColor, c->xishHighlightColor,
        c->viewBgMode[0], c->viewBgMode[1], c->viewBgMode[2],
        c->viewWall[0], c->viewWall[1], c->viewWall[2],
        c->nswThemeColor, c->nswPanelColor, c->nswHighlightColor,
        c->viewBgMode[3], c->viewWall[3], c->viewBgMode[4], c->viewWall[4],
        c->viewCoverShape[0], c->viewCoverShape[1], c->viewCoverShape[2], c->viewCoverShape[3], c->viewCoverShape[4],
        c->viewCoverEdge[0], c->viewCoverEdge[1], c->viewCoverEdge[2], c->viewCoverEdge[3], c->viewCoverEdge[4],
        c->ps5CarouselLayout, c->ps5SmoothBounce, c->ps5DynamicTheme,
        c->deckLayoutMode, c->deckUiSounds, c->themeUiSounds, c->sfxVolume, c->bgTransition, c->coverSize[0], c->coverSize[1], c->coverSize[2], c->coverSize[3], c->coverSize[4], c->coverSize[5],
        c->focusZoom[0], c->focusZoom[1], c->focusZoom[2], c->focusZoom[3], c->focusZoom[4], c->focusZoom[5],
        c->flixThemeColor, c->flixPanelColor, c->flixHighlightColor,
        c->viewBgMode[5], c->viewWall[5], c->viewCoverShape[5], c->viewCoverEdge[5],
        c->cartThemeMode, c->cartPattern, c->cartPatOpacity, c->cartVignette,
        c->showInfoInMain,
        c->ps5ShowRecent, c->ps5ShowFooterHints, c->ps5ShowGameCount,
        c->xishShowRecent, c->xishShowFooterHints, c->xishShowGameCount,
        c->hdBackgrounds,
        c->artSourcesMask,
        c->useRetroFlowArt,
        c->hiddenShortcut,
        c->debugLog,
        c->startCategory_collection);
    fclose(fp);
    config_flush_new_games();
}
static bool s_pin_loaded = false, s_pin_has = false;
static char s_pin_val[8] = "";
static bool read_hidden_pin_file(char out[8]) {
    if (!s_pin_loaded) {
        s_pin_loaded = true;
        s_pin_has = false;
        s_pin_val[0] = '\0';
        size_t sz = 0;
        char *s = (char *)sys_read_file_all(MF_DATA_DIR "/hidden_pin.txt", &sz);
        if (s) {
            int n = 0;
            for (size_t i = 0; i < sz && n < 4; i++) {
                if (s[i] >= '0' && s[i] <= '9') s_pin_val[n++] = s[i];
            }
            s_pin_val[n] = '\0';
            s_pin_has = (n == 4);
            free(s);
        }
    }
    if (out) {
        if (s_pin_has) snprintf(out, 8, "%s", s_pin_val);
        else out[0] = '\0';
    }
    return s_pin_has;
}
bool config_hidden_pin_is_set(void) {
    return read_hidden_pin_file(NULL);
}
bool config_hidden_pin_verify(const char *pin) {
    char stored[8];
    if (!read_hidden_pin_file(stored)) return true;
    return (pin && strcmp(stored, pin) == 0);
}
void config_hidden_pin_set(const char *pin) {
    s_pin_loaded = true;
    if (!pin || strlen(pin) != 4) {
        s_pin_has = false;
        s_pin_val[0] = '\0';
        sys_delete_file(MF_DATA_DIR "/hidden_pin.txt");
        return;
    }
    snprintf(s_pin_val, sizeof(s_pin_val), "%s", pin);
    s_pin_has = true;
    sys_write_file_all(MF_DATA_DIR "/hidden_pin.txt", pin, 4);
}
int config_active_view_theme_color(void) {
    switch (g_app.cfg.ps5ViewStyle) {
        case VIEW_DECKISH:   return g_app.cfg.deckThemeColor;
        case VIEW_FLIXISH:   return g_app.cfg.flixThemeColor;
        case VIEW_XISH:      return g_app.cfg.xishThemeColor;
        case VIEW_NSWISH:
        case VIEW_CARTRIDGE: return g_app.cfg.nswThemeColor;
        default:             return g_app.cfg.themeColor;
    }
}
int config_active_view_panel_color(void) {
    switch (g_app.cfg.ps5ViewStyle) {
        case VIEW_DECKISH:   return g_app.cfg.deckPanelColor;
        case VIEW_FLIXISH:   return g_app.cfg.flixPanelColor;
        case VIEW_XISH:      return g_app.cfg.xishPanelColor;
        case VIEW_NSWISH:
        case VIEW_CARTRIDGE: return g_app.cfg.nswPanelColor;
        default:             return g_app.cfg.ps5PanelColor;
    }
}
int config_active_view_highlight_color(void) {
    switch (g_app.cfg.ps5ViewStyle) {
        case VIEW_DECKISH:   return g_app.cfg.deckHighlightColor;
        case VIEW_FLIXISH:   return g_app.cfg.flixHighlightColor;
        case VIEW_XISH:      return g_app.cfg.xishHighlightColor;
        case VIEW_NSWISH:
        case VIEW_CARTRIDGE: return g_app.cfg.nswHighlightColor;
        default:             return g_app.cfg.ps5HighlightColor;
    }
}
void config_set_active_view_panel_color(int val) {
    switch (g_app.cfg.ps5ViewStyle) {
        case VIEW_DECKISH:   g_app.cfg.deckPanelColor = val; break;
        case VIEW_FLIXISH:   g_app.cfg.flixPanelColor = val; break;
        case VIEW_XISH:      g_app.cfg.xishPanelColor = val; break;
        case VIEW_NSWISH:
        case VIEW_CARTRIDGE: g_app.cfg.nswPanelColor = val; break;
        default:             g_app.cfg.ps5PanelColor = val; break;
    }
}
void config_set_active_view_highlight_color(int val) {
    switch (g_app.cfg.ps5ViewStyle) {
        case VIEW_DECKISH:   g_app.cfg.deckHighlightColor = val; break;
        case VIEW_FLIXISH:   g_app.cfg.flixHighlightColor = val; break;
        case VIEW_XISH:      g_app.cfg.xishHighlightColor = val; break;
        case VIEW_NSWISH:
        case VIEW_CARTRIDGE: g_app.cfg.nswHighlightColor = val; break;
        default:             g_app.cfg.ps5HighlightColor = val; break;
    }
}
unsigned int config_color_wheel_rgba(int idx, uint8_t alpha) {
    if (idx < 0 || idx >= MF_COLOR_WHEEL_COUNT) idx = 11;
    return (unsigned int)COLOR_WHEEL_RGB[idx][0] |
           ((unsigned int)COLOR_WHEEL_RGB[idx][1] << 8) |
           ((unsigned int)COLOR_WHEEL_RGB[idx][2] << 16) |
           ((unsigned int)alpha << 24);
}
void config_load_username(void) {
    size_t sz = 0;
    char *s = (char *)sys_read_file_all(MF_DATA_DIR "/username.dat", &sz);
    if (!s) return;
    char clean[32];
    size_t j = 0;
    for (size_t i = 0; s[i] && j < 16; i++) {
        unsigned char ch = (unsigned char)s[i];
        if (ch >= 0x20) clean[j++] = (char)ch;
    }
    clean[j] = '\0';
    while (j > 0 && clean[j - 1] == ' ') clean[--j] = '\0';
    if (clean[0]) snprintf(g_app.cfg.username, sizeof(g_app.cfg.username), "%s", clean);
    free(s);
}
void config_save_username(void) {
    sys_write_file_all(MF_DATA_DIR "/username.dat", g_app.cfg.username, strlen(g_app.cfg.username));
}
static void parse_csv_app_ids(const char *s, const char *key, char out[8][32], int *out_count) {
    *out_count = 0;
    const char *p = strstr(s, key);
    if (!p) return;
    p += strlen(key);
    char line[320];
    size_t i = 0;
    while (p[i] && p[i] != '\n' && p[i] != '\r' && i < sizeof(line) - 1) { line[i] = p[i]; i++; }
    line[i] = '\0';
    char *tok = strtok(line, ",");
    while (tok && *out_count < 8) {
        if (tok[0]) snprintf(out[(*out_count)++], 32, "%s", tok);
        tok = strtok(NULL, ",");
    }
}
void config_load_default_apps(void) {
    size_t sz = 0;
    char *s = (char *)sys_read_file_all(MF_DATA_DIR "/defaultapps.dat", &sz);
    if (!s) return;
    parse_csv_app_ids(s, "store=", g_app.cfg.def_store, &g_app.cfg.def_store_count);
    parse_csv_app_ids(s, "files=", g_app.cfg.def_files, &g_app.cfg.def_files_count);
    parse_csv_app_ids(s, "media=", g_app.cfg.def_media, &g_app.cfg.def_media_count);
    free(s);
}
static void write_csv_app_ids(FILE *fp, const char *key, char ids[8][32], int count) {
    fprintf(fp, "%s", key);
    for (int i = 0; i < count; i++) {
        fprintf(fp, "%s%s", i > 0 ? "," : "", ids[i]);
    }
    fprintf(fp, "\n");
}
void config_save_default_apps(void) {
    FILE *fp = fopen(MF_DATA_DIR "/defaultapps.dat", "w");
    if (!fp) return;
    write_csv_app_ids(fp, "store=", g_app.cfg.def_store, g_app.cfg.def_store_count);
    write_csv_app_ids(fp, "files=", g_app.cfg.def_files, g_app.cfg.def_files_count);
    write_csv_app_ids(fp, "media=", g_app.cfg.def_media, g_app.cfg.def_media_count);
    fclose(fp);
}
static void compat_key(const GameEntry *g, char *out, size_t max_len) {
    snprintf(out, max_len, "%d:%s", g->app_type, g->name);
}
void config_load_compat(void) {
    s_compat_n = 0;
    size_t sz = 0;
    char *s = (char *)sys_read_file_all(MF_DATA_DIR "/compat.dat", &sz);
    if (!s) return;
    char *p = s;
    while (*p) {
        char *eol = strchr(p, '\n');
        if (eol) *eol = '\0';
        char *tab = strrchr(p, '\t');
        if (tab) {
            *tab = '\0';
            int v = atoi(tab + 1);
            if (v >= 1 && v <= 4) {
                if (s_compat_n >= s_compat_cap) {
                    s_compat_cap = s_compat_cap == 0 ? 32 : s_compat_cap * 2;
                    s_compat_map = (IntMapItem *)realloc(s_compat_map, (size_t)s_compat_cap * sizeof(IntMapItem));
                }
                snprintf(s_compat_map[s_compat_n].key, 280, "%s", p);
                s_compat_map[s_compat_n].val = v;
                s_compat_n++;
            }
        }
        if (!eol) break;
        p = eol + 1;
    }
    free(s);
}
void config_save_compat(void) {
    FILE *fp = fopen(MF_DATA_DIR "/compat.dat", "w");
    if (!fp) return;
    for (int i = 0; i < s_compat_n; i++) {
        if (s_compat_map[i].val >= 1 && s_compat_map[i].val <= 4) {
            fprintf(fp, "%s\t%d\n", s_compat_map[i].key, s_compat_map[i].val);
        }
    }
    fclose(fp);
}
int config_compat_get(const GameEntry *g) {
    if (!g) return 0;
    char k[280];
    compat_key(g, k, sizeof(k));
    for (int i = 0; i < s_compat_n; i++) {
        if (strcmp(s_compat_map[i].key, k) == 0) return s_compat_map[i].val == 4 ? 0 : s_compat_map[i].val;
    }
    return 1;
}
void config_compat_cycle(GameEntry *g) {
    if (!g) return;
    char k[280];
    compat_key(g, k, sizeof(k));
    int cur = config_compat_get(g);
    int nxt = (cur + 1) % 4;
    g->compat_status = nxt;
    bool found = false;
    for (int i = 0; i < s_compat_n; i++) {
        if (strcmp(s_compat_map[i].key, k) == 0) {
            s_compat_map[i].val = nxt ? nxt : 4;
            found = true;
            break;
        }
    }
    if (!found) {
        if (s_compat_n >= s_compat_cap) {
            s_compat_cap = s_compat_cap == 0 ? 32 : s_compat_cap * 2;
            s_compat_map = (IntMapItem *)realloc(s_compat_map, (size_t)s_compat_cap * sizeof(IntMapItem));
        }
        snprintf(s_compat_map[s_compat_n].key, 280, "%s", k);
        s_compat_map[s_compat_n].val = nxt ? nxt : 4;
        s_compat_n++;
    }
    config_save_compat();
}
void config_load_cart_colors(void) {
    s_cartcol_n = 0;
    size_t sz = 0;
    char *s = (char *)sys_read_file_all(MF_DATA_DIR "/cart_colors.dat", &sz);
    if (!s) return;
    char *p = s;
    while (*p) {
        char *eol = strchr(p, '\n');
        if (eol) *eol = '\0';
        char *tab = strchr(p, '\t');
        if (tab) {
            *tab = '\0';
            int v = atoi(tab + 1);
            if (v >= 1 && v <= 16 && p[0]) {
                if (s_cartcol_n >= s_cartcol_cap) {
                    s_cartcol_cap = s_cartcol_cap == 0 ? 32 : s_cartcol_cap * 2;
                    s_cartcol_map = (IntMapItem *)realloc(s_cartcol_map, (size_t)s_cartcol_cap * sizeof(IntMapItem));
                }
                snprintf(s_cartcol_map[s_cartcol_n].key, 280, "%s", p);
                s_cartcol_map[s_cartcol_n].val = v;
                s_cartcol_n++;
            }
        }
        if (!eol) break;
        p = eol + 1;
    }
    free(s);
}
void config_save_cart_colors(void) {
    FILE *fp = fopen(MF_DATA_DIR "/cart_colors.dat", "w");
    if (!fp) return;
    for (int i = 0; i < s_cartcol_n; i++) {
        if (s_cartcol_map[i].val >= 1 && s_cartcol_map[i].val <= 16) {
            fprintf(fp, "%s\t%d\n", s_cartcol_map[i].key, s_cartcol_map[i].val);
        }
    }
    fclose(fp);
}
int config_cart_color_get(const GameEntry *g) {
    if (!g) return 0;
    char k[280];
    compat_key(g, k, sizeof(k));
    for (int i = 0; i < s_cartcol_n; i++) {
        if (strcmp(s_cartcol_map[i].key, k) == 0) return s_cartcol_map[i].val;
    }
    return 0;
}
void config_cart_color_set(const GameEntry *g, int color_idx) {
    if (!g) return;
    if (color_idx < 0 || color_idx > 16) color_idx = 0;
    char k[280];
    compat_key(g, k, sizeof(k));
    bool found = false;
    for (int i = 0; i < s_cartcol_n; i++) {
        if (strcmp(s_cartcol_map[i].key, k) == 0) {
            s_cartcol_map[i].val = color_idx;
            found = true;
            break;
        }
    }
    if (!found && color_idx > 0) {
        if (s_cartcol_n >= s_cartcol_cap) {
            s_cartcol_cap = s_cartcol_cap == 0 ? 32 : s_cartcol_cap * 2;
            s_cartcol_map = (IntMapItem *)realloc(s_cartcol_map, (size_t)s_cartcol_cap * sizeof(IntMapItem));
        }
        snprintf(s_cartcol_map[s_cartcol_n].key, 280, "%s", k);
        s_cartcol_map[s_cartcol_n].val = color_idx;
        s_cartcol_n++;
    }
    config_save_cart_colors();
}
static bool cart_crop_is_default(const CartLabelCrop *c) {
    return (!c || (c->fit_fill == 0 && c->art_src == 0 && fabsf(c->zoom - 1.0f) < 0.001f &&
                   fabsf(c->off_x) < 0.001f && fabsf(c->off_y) < 0.001f));
}
static void cart_crop_clamp(CartLabelCrop *c) {
    if (c->zoom < 0.5f) c->zoom = 0.5f;
    if (c->zoom > 4.0f) c->zoom = 4.0f;
    if (c->off_x < -4.0f) c->off_x = -4.0f;
    if (c->off_x >  4.0f) c->off_x =  4.0f;
    if (c->off_y < -4.0f) c->off_y = -4.0f;
    if (c->off_y >  4.0f) c->off_y =  4.0f;
    c->fit_fill = c->fit_fill ? 1 : 0;
    if (c->art_src > 3) c->art_src = 0;
}
void config_load_cart_crops(void) {
    s_cartcrop_n = 0; s_lk_gen++;
    size_t sz = 0;
    char *s = (char *)sys_read_file_all(MF_DATA_DIR "/cart_crops.dat", &sz);
    if (!s) return;
    char *p = s;
    while (*p) {
        char *eol = strchr(p, '\n');
        if (eol) *eol = '\0';
        char *tab = strchr(p, '\t');
        if (tab && p[0]) {
            *tab = '\0';
            float z = 1.0f, ox = 0.0f, oy = 0.0f;
            int ff = 0, asrc = 0;
            if (sscanf(tab + 1, "%f %f %f %d %d", &z, &ox, &oy, &ff, &asrc) >= 3) {
                CartLabelCrop c = { z, ox, oy, (uint8_t)(ff ? 1 : 0), (uint8_t)((asrc >= 0 && asrc <= 3) ? asrc : 0) };
                cart_crop_clamp(&c);
                if (!cart_crop_is_default(&c)) {
                    if (s_cartcrop_n >= s_cartcrop_cap) {
                        s_cartcrop_cap = s_cartcrop_cap == 0 ? 32 : s_cartcrop_cap * 2;
                        s_cartcrop_map = (CropMapItem *)realloc(s_cartcrop_map, (size_t)s_cartcrop_cap * sizeof(CropMapItem));
                    }
                    snprintf(s_cartcrop_map[s_cartcrop_n].key, 280, "%s", p);
                    s_cartcrop_map[s_cartcrop_n].crop = c;
                    s_cartcrop_n++;
                }
            }
        }
        if (!eol) break;
        p = eol + 1;
    }
    free(s);
}
void config_save_cart_crops(void) {
    FILE *fp = fopen(MF_DATA_DIR "/cart_crops.dat", "w");
    if (!fp) return;
    for (int i = 0; i < s_cartcrop_n; i++) {
        if (!cart_crop_is_default(&s_cartcrop_map[i].crop)) {
            fprintf(fp, "%s\t%.4f %.4f %.4f %d %d\n",
                    s_cartcrop_map[i].key,
                    s_cartcrop_map[i].crop.zoom,
                    s_cartcrop_map[i].crop.off_x,
                    s_cartcrop_map[i].crop.off_y,
                    (int)s_cartcrop_map[i].crop.fit_fill,
                    (int)s_cartcrop_map[i].crop.art_src);
        }
    }
    fclose(fp);
}
static void art_crop_key(const GameEntry *g, int crop_kind, char *out, size_t max_len) {
    char base[280];
    compat_key(g, base, sizeof(base));
    char tmp[280];
    if (g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE && crop_kind <= 0) {
        snprintf(tmp, sizeof(tmp), "C~%s", base);
    } else {
        snprintf(tmp, sizeof(tmp), "V%d~%s", g_app.cfg.ps5ViewStyle, base);
    }
    snprintf(base, sizeof(base), "%s", tmp);
    if (crop_kind <= 0 || crop_kind >= ART_CROP_COUNT) {
        snprintf(out, max_len, "%s", base);
    } else {
        snprintf(out, max_len, "%s#%d", base, crop_kind);
    }
}
bool config_art_crop_get(const GameEntry *g, int crop_kind, CartLabelCrop *out) {
    if (out) { out->zoom = 1.0f; out->off_x = 0.0f; out->off_y = 0.0f; out->fit_fill = 0; out->art_src = 0; }
    if (!g || !out) return false;
    int st = g_app.cfg.ps5ViewStyle;
    CropMemo *m = &s_crop_memo[lk_hash(g->name, g->app_type, crop_kind)];
    if (m->gen == s_lk_gen && m->style == st && m->app_type == g->app_type && m->kind == crop_kind && strcmp(m->name, g->name) == 0) {
        if (m->found) *out = m->crop;
        return m->found;
    }
    char k[280];
    art_crop_key(g, crop_kind, k, sizeof(k));
    bool found = false;
    for (int i = 0; i < s_cartcrop_n; i++) {
        if (strcmp(s_cartcrop_map[i].key, k) == 0) {
            *out = s_cartcrop_map[i].crop;
            found = true;
            break;
        }
    }
    if (!found && st != VIEW_CARTRIDGE) {
        char legacy_k[280];
        compat_key(g, legacy_k, sizeof(legacy_k));
        if (crop_kind > 0 && crop_kind < ART_CROP_COUNT) {
            char tmp[280];
            snprintf(tmp, sizeof(tmp), "%s#%d", legacy_k, crop_kind);
            snprintf(legacy_k, sizeof(legacy_k), "%s", tmp);
        }
        for (int i = 0; i < s_cartcrop_n; i++) {
            if (strcmp(s_cartcrop_map[i].key, legacy_k) == 0) {
                *out = s_cartcrop_map[i].crop;
                found = true;
                break;
            }
        }
    }
    if (strlen(g->name) < sizeof(m->name)) {
        m->gen = s_lk_gen; m->style = st; m->app_type = g->app_type; m->kind = crop_kind;
        snprintf(m->name, sizeof(m->name), "%s", g->name);
        m->found = found; if (found) m->crop = *out;
    }
    return found;
}
void config_art_crop_set(const GameEntry *g, int crop_kind, const CartLabelCrop *crop) {
    if (!g) return;
    CartLabelCrop c = crop ? *crop : (CartLabelCrop){ 1.0f, 0.0f, 0.0f, 0, 0 };
    cart_crop_clamp(&c);
    s_lk_gen++;
    char k[280];
    art_crop_key(g, crop_kind, k, sizeof(k));
    bool found = false;
    for (int i = 0; i < s_cartcrop_n; i++) {
        if (strcmp(s_cartcrop_map[i].key, k) == 0) {
            s_cartcrop_map[i].crop = c;
            found = true;
            break;
        }
    }
    if (!found && !cart_crop_is_default(&c)) {
        if (s_cartcrop_n >= s_cartcrop_cap) {
            s_cartcrop_cap = s_cartcrop_cap == 0 ? 32 : s_cartcrop_cap * 2;
            s_cartcrop_map = (CropMapItem *)realloc(s_cartcrop_map, (size_t)s_cartcrop_cap * sizeof(CropMapItem));
        }
        snprintf(s_cartcrop_map[s_cartcrop_n].key, 280, "%s", k);
        s_cartcrop_map[s_cartcrop_n].crop = c;
        s_cartcrop_n++;
    }
    config_save_cart_crops();
}
void config_load_hidden_categories(void) {
    s_hcat_n = 0;
    size_t sz = 0;
    char *txt = (char *)sys_read_file_all(MF_DATA_DIR "/hidden_categories.lua", &sz);
    if (!txt) return;
    char *p = txt;
    while (*p) {
        char *eol = strchr(p, '\n');
        if (eol) *eol = '\0';
        char *ks = strstr(p, "[\"");
        if (ks && strstr(p, "true")) {
            ks += 2;
            char *ke = strstr(ks, "\"]");
            if (ke) {
                *ke = '\0';
                if (s_hcat_n >= s_hcat_cap) {
                    s_hcat_cap = s_hcat_cap == 0 ? 32 : s_hcat_cap * 2;
                    s_hidden_cats = realloc(s_hidden_cats, (size_t)s_hcat_cap * 64);
                }
                snprintf(s_hidden_cats[s_hcat_n++], 64, "%s", ks);
            }
        }
        if (!eol) break;
        p = eol + 1;
    }
    free(txt);
}
void config_save_hidden_categories(void) {
    g_tab_vis_rev++;
    FILE *fp = fopen(MF_DATA_DIR "/hidden_categories.lua", "w");
    if (!fp) return;
    fprintf(fp, "return\n{\n");
    for (int i = 0; i < s_hcat_n; i++) {
        fprintf(fp, "\t[\"%s\"] = true,\n", s_hidden_cats[i]);
    }
    fprintf(fp, "}");
    fclose(fp);
}
bool config_is_category_visible(int showcat) {
    if (showcat == 50) return false;
    if (showcat == 0)  return g_app.cfg.showAll == 1;
    if (showcat == 2)  return g_app.cfg.showHomebrews == 1;
    if (showcat == 47) return g_app.cfg.showSysApps == 1;
    if (showcat == 49) return g_app.cfg.showRecentlyPlayed == 1;
    if (showcat >= 51) return config_is_collection_visible(showcat - 51);
    const CategoryDef *d = cat_def_by_showcat(showcat);
    if (!d) return false;
    for (int i = 0; i < s_hcat_n; i++) {
        if (strcmp(s_hidden_cats[i], d->key) == 0) return false;
    }
    return true;
}
void config_set_category_visible(int showcat, bool visible) {
    if (showcat == 0)  { g_app.cfg.showAll = visible ? 1 : 0; return; }
    if (showcat == 2)  { g_app.cfg.showHomebrews = visible ? 1 : 0; return; }
    if (showcat == 47) { g_app.cfg.showSysApps = visible ? 1 : 0; return; }
    if (showcat == 49) { g_app.cfg.showRecentlyPlayed = visible ? 1 : 0; return; }
    const CategoryDef *d = cat_def_by_showcat(showcat);
    if (!d) return;
    if (visible) {
        for (int i = 0; i < s_hcat_n; i++) {
            if (strcmp(s_hidden_cats[i], d->key) == 0) {
                memmove(s_hidden_cats[i], s_hidden_cats[i + 1], (size_t)(s_hcat_n - 1 - i) * 64);
                s_hcat_n--;
                return;
            }
        }
    } else {
        for (int i = 0; i < s_hcat_n; i++) {
            if (strcmp(s_hidden_cats[i], d->key) == 0) return;
        }
        if (s_hcat_n >= s_hcat_cap) {
            s_hcat_cap = s_hcat_cap == 0 ? 32 : s_hcat_cap * 2;
            s_hidden_cats = realloc(s_hidden_cats, (size_t)s_hcat_cap * 64);
        }
        snprintf(s_hidden_cats[s_hcat_n++], 64, "%s", d->key);
    }
}
void config_load_hidden_collections(void) {
    s_hcol_n = 0;
    size_t sz = 0;
    char *txt = (char *)sys_read_file_all(MF_DATA_DIR "/hidden_collections.lua", &sz);
    if (!txt) return;
    char *p = txt;
    while (*p) {
        char *eol = strchr(p, '\n');
        if (eol) *eol = '\0';
        char *ks = strstr(p, "[\"");
        if (ks && strstr(p, "true")) {
            ks += 2;
            char *ke = strstr(ks, "\"]");
            if (ke) {
                *ke = '\0';
                if (s_hcol_n >= s_hcol_cap) {
                    s_hcol_cap = s_hcol_cap == 0 ? 16 : s_hcol_cap * 2;
                    s_hidden_cols = realloc(s_hidden_cols, (size_t)s_hcol_cap * 128);
                }
                snprintf(s_hidden_cols[s_hcol_n++], 128, "%s", ks);
            }
        }
        if (!eol) break;
        p = eol + 1;
    }
    free(txt);
}
void config_save_hidden_collections(void) {
    g_tab_vis_rev++;
    FILE *fp = fopen(MF_DATA_DIR "/hidden_collections.lua", "w");
    if (!fp) return;
    fprintf(fp, "return\n{\n");
    for (int i = 0; i < s_hcol_n; i++) {
        fprintf(fp, "\t[\"%s\"] = true,\n", s_hidden_cols[i]);
    }
    fprintf(fp, "}");
    fclose(fp);
}
bool config_is_collection_visible(int col_idx) {
    if (g_app.cfg.showCollections != 1) return false;
    if (col_idx < 0 || col_idx >= g_app.collection_count) return false;
    const char *key = g_app.collections[col_idx].table_name;
    for (int i = 0; i < s_hcol_n; i++) {
        if (strcmp(s_hidden_cols[i], key) == 0) return false;
    }
    return true;
}
void config_set_collection_visible(int col_idx, bool visible) {
    if (col_idx < 0 || col_idx >= g_app.collection_count) return;
    const char *key = g_app.collections[col_idx].table_name;
    if (visible) {
        for (int i = 0; i < s_hcol_n; i++) {
            if (strcmp(s_hidden_cols[i], key) == 0) {
                memmove(s_hidden_cols[i], s_hidden_cols[i + 1], (size_t)(s_hcol_n - 1 - i) * 128);
                s_hcol_n--;
                return;
            }
        }
    } else {
        for (int i = 0; i < s_hcol_n; i++) {
            if (strcmp(s_hidden_cols[i], key) == 0) return;
        }
        if (s_hcol_n >= s_hcol_cap) {
            s_hcol_cap = s_hcol_cap == 0 ? 16 : s_hcol_cap * 2;
            s_hidden_cols = realloc(s_hidden_cols, (size_t)s_hcol_cap * 128);
        }
        snprintf(s_hidden_cols[s_hcol_n++], 128, "%s", key);
    }
}
void config_load_favorites(void) {
    s_fav_n = 0;
    size_t sz = 0;
    char *s = (char *)sys_read_file_all(MF_DATA_DIR "/favorites.dat", &sz);
    if (!s) return;
    char *p = s;
    while (*p) {
        char *eol = strchr(p, '\n');
        if (eol) *eol = '\0';
        size_t len = strlen(p);
        while (len > 0 && (p[len - 1] == '\r' || p[len - 1] == ' ')) p[--len] = '\0';
        if (len > 0) {
            if (s_fav_n >= s_fav_cap) {
                s_fav_cap = s_fav_cap == 0 ? 64 : s_fav_cap * 2;
                s_fav_names = realloc(s_fav_names, (size_t)s_fav_cap * 256);
            }
            snprintf(s_fav_names[s_fav_n++], 256, "%s", p);
        }
        if (!eol) break;
        p = eol + 1;
    }
    free(s);
}
void config_save_favorites(void) {
    FILE *fp = fopen(MF_DATA_DIR "/favorites.dat", "w");
    if (!fp) return;
    for (int i = 0; i < s_fav_n; i++) {
        fprintf(fp, "%s\n", s_fav_names[i]);
    }
    fclose(fp);
}
bool config_is_favorite(const char *name) {
    if (!name || !name[0]) return false;
    for (int i = 0; i < s_fav_n; i++) {
        if (strcmp(s_fav_names[i], name) == 0) return true;
    }
    return false;
}
void config_set_favorite_deferred(const char *name, bool fav) {
    if (!name || !name[0]) return;
    if (fav) {
        if (config_is_favorite(name)) return;
        if (s_fav_n >= s_fav_cap) {
            s_fav_cap = s_fav_cap == 0 ? 64 : s_fav_cap * 2;
            s_fav_names = realloc(s_fav_names, (size_t)s_fav_cap * 256);
        }
        snprintf(s_fav_names[s_fav_n++], 256, "%s", name);
    } else {
        for (int i = 0; i < s_fav_n; i++) {
            if (strcmp(s_fav_names[i], name) == 0) {
                memmove(s_fav_names[i], s_fav_names[i + 1], (size_t)(s_fav_n - 1 - i) * 256);
                s_fav_n--;
                break;
            }
        }
    }
    g_tab_vis_rev++;
}
void config_set_favorite(const char *name, bool fav) {
    if (!name || !name[0]) return;
    config_set_favorite_deferred(name, fav);
    config_save_favorites();
}
void config_load_overrides(void) {
    s_ov_n = 0;
    size_t sz = 0;
    char *s = (char *)sys_read_file_all(MF_DATA_DIR "/overrides.dat", &sz);
    if (!s) return;
    char *p = s;
    while (*p) {
        char *eol = strchr(p, '\n');
        if (eol) *eol = '\0';
        char *eq = strrchr(p, '=');
        if (eq) {
            *eq = '\0';
            int raw = atoi(eq + 1);
            int target_t = -1;
            if (raw >= 100 && raw <= 147) target_t = raw - 100;
            else if (raw == 1) target_t = 1;
            else if (raw == 2) target_t = 2;
            else if (raw == 3) target_t = 3;
            else if (raw == 4) target_t = 0;
            if (target_t >= 0 && target_t < 48 && p[0]) {
                if (s_ov_n >= s_ov_cap) {
                    s_ov_cap = s_ov_cap == 0 ? 32 : s_ov_cap * 2;
                    s_ov_map = realloc(s_ov_map, (size_t)s_ov_cap * sizeof(IntMapItem));
                }
                snprintf(s_ov_map[s_ov_n].key, 280, "%s", p);
                s_ov_map[s_ov_n].val = 100 + target_t;
                s_ov_n++;
            }
        }
        if (!eol) break;
        p = eol + 1;
    }
    free(s);
}
int config_get_override_apptype(const char *name) {
    if (!name || !name[0]) return -1;
    for (int i = 0; i < s_ov_n; i++) {
        if (strcmp(s_ov_map[i].key, name) == 0) {
            int v = s_ov_map[i].val;
            if (v >= 100 && v <= 147) return v - 100;
        }
    }
    return -1;
}
void config_set_override_apptype(const char *name, int app_type) {
    if (!name || !name[0]) return;
    int enc = (app_type >= 0 && app_type < 48) ? (100 + app_type) : 0;
    bool found = false;
    for (int i = 0; i < s_ov_n; i++) {
        if (strcmp(s_ov_map[i].key, name) == 0) {
            if (enc <= 0) {
                memmove(&s_ov_map[i], &s_ov_map[i + 1], (size_t)(s_ov_n - 1 - i) * sizeof(IntMapItem));
                s_ov_n--;
            } else {
                s_ov_map[i].val = enc;
            }
            found = true;
            break;
        }
    }
    if (!found && enc > 0) {
        if (s_ov_n >= s_ov_cap) {
            s_ov_cap = s_ov_cap == 0 ? 32 : s_ov_cap * 2;
            s_ov_map = realloc(s_ov_map, (size_t)s_ov_cap * sizeof(IntMapItem));
        }
        snprintf(s_ov_map[s_ov_n].key, 280, "%s", name);
        s_ov_map[s_ov_n].val = enc;
        s_ov_n++;
    }
    FILE *fp = fopen(MF_DATA_DIR "/overrides.dat", "w");
    if (fp) {
        for (int i = 0; i < s_ov_n; i++) fprintf(fp, "%s=%d\n", s_ov_map[i].key, s_ov_map[i].val);
        fclose(fp);
    }
}
static char (*s_known_keys)[300] = NULL;
static int  s_known_n = 0;
static int  s_known_cap = 0;
static bool s_known_file_existed = false;
static char (*s_new_keys)[300] = NULL;
static int  s_new_n = 0;
static int  s_new_cap = 0;
static void add_str_key(char (**arr)[300], int *n, int *cap, const char *key) {
    if (!key || !key[0]) return;
    for (int i = 0; i < *n; i++) {
        if (strcmp((*arr)[i], key) == 0) return;
    }
    if (*n >= *cap) {
        *cap = (*cap == 0) ? 64 : (*cap * 2);
        *arr = realloc(*arr, (size_t)(*cap) * sizeof((*arr)[0]));
    }
    snprintf((*arr)[(*n)++], 300, "%s", key);
}
typedef struct {
    const char **slots;
    int cap;
} StrHashSet;
static uint32_t fnv1a_str(const char *s) {
    uint32_t h = 2166136261u;
    while (*s) { h ^= (unsigned char)*s++; h *= 16777619u; }
    return h;
}
static void hs_free(StrHashSet *hs) {
    free(hs->slots);
    hs->slots = NULL;
    hs->cap = 0;
}
static void hs_init(StrHashSet *hs, int expected) {
    int cap = 64;
    while (cap < expected * 2) cap <<= 1;
    hs->slots = (const char **)calloc((size_t)cap, sizeof(const char *));
    hs->cap = hs->slots ? cap : 0;
}
static bool hs_has(const StrHashSet *hs, const char *key) {
    if (!hs->slots || hs->cap <= 0 || !key || !key[0]) return false;
    uint32_t mask = (uint32_t)(hs->cap - 1);
    uint32_t i = fnv1a_str(key) & mask;
    for (int step = 0; step < hs->cap; step++) {
        const char *s = hs->slots[i];
        if (!s) return false;
        if (strcmp(s, key) == 0) return true;
        i = (i + 1u) & mask;
    }
    return false;
}
static void hs_add(StrHashSet *hs, const char *key) {
    if (!hs->slots || hs->cap <= 0 || !key || !key[0]) return;
    uint32_t mask = (uint32_t)(hs->cap - 1);
    uint32_t i = fnv1a_str(key) & mask;
    for (int step = 0; step < hs->cap; step++) {
        const char *s = hs->slots[i];
        if (!s) { hs->slots[i] = key; return; }
        if (strcmp(s, key) == 0) return;
        i = (i + 1u) & mask;
    }
}
static StrHashSet s_new_set = { NULL, 0 };
static bool s_new_set_dirty = true;
static void ensure_new_set(void) {
    if (!s_new_set_dirty) return;
    hs_free(&s_new_set);
    if (s_new_n > 0) {
        hs_init(&s_new_set, s_new_n);
        for (int i = 0; i < s_new_n; i++) hs_add(&s_new_set, s_new_keys[i]);
    }
    s_new_set_dirty = false;
}

static void save_str_key_file(const char *path, char (*arr)[300], int n) {
    FILE *fp = fopen(path, "w");
    if (!fp) return;
    for (int i = 0; i < n; i++) {
        fprintf(fp, "%s\n", arr[i]);
    }
    fclose(fp);
}
static void add_str_key_hashed(char (**arr)[300], int *n, int *cap, int *slots, uint32_t mask, const char *key) {
    if (!key || !key[0]) return;
    uint32_t pos = fnv1a_str(key) & mask;
    while (slots[pos] != 0) {
        if (strcmp((*arr)[slots[pos] - 1], key) == 0) return;
        pos = (pos + 1u) & mask;
    }
    if (*n >= *cap) {
        *cap = (*cap == 0) ? 64 : (*cap * 2);
        *arr = realloc(*arr, (size_t)(*cap) * sizeof((*arr)[0]));
    }
    snprintf((*arr)[(*n)++], 300, "%s", key);
    slots[pos] = *n;
}
static void load_str_key_file(const char *path, char (**arr)[300], int *n, int *cap, bool *out_existed) {
    *n = 0;
    size_t sz = 0;
    char *s = (char *)sys_read_file_all(path, &sz);
    if (!s) {
        if (out_existed) *out_existed = false;
        return;
    }
    if (out_existed) *out_existed = true;
    int est = 1;
    for (const char *q = s; *q; q++) if (*q == '\n') est++;
    int hcap = 64;
    while (hcap < est * 2 + 16) hcap <<= 1;
    int *slots = (int *)calloc((size_t)hcap, sizeof(int));
    uint32_t mask = (uint32_t)(hcap - 1);
    char *p = s;
    while (*p) {
        char *eol = strchr(p, '\n');
        if (eol) *eol = '\0';
        size_t len = strlen(p);
        while (len > 0 && (p[len - 1] == '\r' || p[len - 1] == ' ')) p[--len] = '\0';
        if (len > 0) {
            if (slots) add_str_key_hashed(arr, n, cap, slots, mask, p);
            else add_str_key(arr, n, cap, p);
        }
        if (!eol) break;
        p = eol + 1;
    }
    free(slots);
    free(s);
}
void config_make_game_new_key(const GameEntry *g, char *out, size_t max_len) {
    if (!out || max_len == 0) return;
    out[0] = '\0';
    if (!g || !g->name[0]) return;
    int def_t = g->app_type_default;
    if (def_t == 0 && g->app_type != 0 && config_get_override_apptype(g->name) < 0) {
        def_t = g->app_type;
    }
    snprintf(out, max_len, "%d|%s", def_t, g->name);
}
void config_load_new_games(void) {
    load_str_key_file(MF_DATA_DIR "/known_games.dat", &s_known_keys, &s_known_n, &s_known_cap, &s_known_file_existed);
    load_str_key_file(MF_DATA_DIR "/new_games.dat",   &s_new_keys,   &s_new_n,   &s_new_cap,   NULL);
    s_new_set_dirty = true;
}
bool config_sync_new_games_after_scan(char *out_first_new_key, size_t max_len) {
    if (out_first_new_key && max_len > 0) out_first_new_key[0] = '\0';
    int total_games = 0;
    for (int t = 0; t < 48; t++) {
        if (t != 42) total_games += g_app.by_apptype[t].count;
    }
    if (!s_known_file_existed) {
        int hcap = 64;
        while (hcap < total_games * 2 + 16) hcap <<= 1;
        int *slots = (int *)calloc((size_t)hcap, sizeof(int));
        uint32_t mask = (uint32_t)(hcap - 1);
        for (int t = 0; t < 48; t++) {
            if (t == 42) continue;
            for (int i = 0; i < g_app.by_apptype[t].count; i++) {
                const GameEntry *g = &g_app.by_apptype[t].items[i];
                if (g->app_type_default == 42) continue;
                char key[300];
                config_make_game_new_key(g, key, sizeof(key));
                if (slots) add_str_key_hashed(&s_known_keys, &s_known_n, &s_known_cap, slots, mask, key);
                else add_str_key(&s_known_keys, &s_known_n, &s_known_cap, key);
            }
        }
        free(slots);
        s_known_file_existed = true;
        save_str_key_file(MF_DATA_DIR "/known_games.dat", s_known_keys, s_known_n);
        return false;
    }
    char (*cur_keys)[300] = total_games > 0 ? (char (*)[300])malloc((size_t)total_games * sizeof(*cur_keys)) : NULL;
    if (total_games > 0 && !cur_keys) return false;
    int cur_n = 0;
    StrHashSet cur_set = { NULL, 0 };
    if (cur_keys) {
        hs_init(&cur_set, total_games);
        for (int t = 0; t < 48; t++) {
            if (t == 42) continue;
            for (int i = 0; i < g_app.by_apptype[t].count; i++) {
                const GameEntry *g = &g_app.by_apptype[t].items[i];
                if (g->app_type_default == 42) continue;
                config_make_game_new_key(g, cur_keys[cur_n], 300);
                if (cur_keys[cur_n][0]) {
                    hs_add(&cur_set, cur_keys[cur_n]);
                    cur_n++;
                }
            }
        }
    }
    if (s_known_n + cur_n > s_known_cap) {
        int ncap = s_known_cap == 0 ? 64 : s_known_cap;
        while (ncap < s_known_n + cur_n) ncap *= 2;
        char (*nb)[300] = (char (*)[300])realloc(s_known_keys, (size_t)ncap * sizeof(*s_known_keys));
        if (!nb) {
            hs_free(&cur_set);
            free(cur_keys);
            return false;
        }
        s_known_keys = nb;
        s_known_cap = ncap;
    }
    if (s_new_n + cur_n > s_new_cap) {
        int ncap = s_new_cap == 0 ? 64 : s_new_cap;
        while (ncap < s_new_n + cur_n) ncap *= 2;
        char (*nb)[300] = (char (*)[300])realloc(s_new_keys, (size_t)ncap * sizeof(*s_new_keys));
        if (!nb) {
            hs_free(&cur_set);
            free(cur_keys);
            return false;
        }
        s_new_keys = nb;
        s_new_cap = ncap;
        s_new_set_dirty = true;
    }
    StrHashSet known_set = { NULL, 0 };
    hs_init(&known_set, s_known_n + cur_n + 16);
    for (int i = 0; i < s_known_n; i++) hs_add(&known_set, s_known_keys[i]);
    ensure_new_set();
    bool known_dirty = false;
    bool new_dirty = false;
    char first_fresh[300] = "";
    for (int i = 0; i < cur_n; i++) {
        const char *key = cur_keys[i];
        if (!hs_has(&known_set, key)) {
            int kidx = s_known_n;
            add_str_key(&s_known_keys, &s_known_n, &s_known_cap, key);
            hs_add(&known_set, s_known_keys[kidx]);
            known_dirty = true;
            if (!hs_has(&s_new_set, key)) {
                add_str_key(&s_new_keys, &s_new_n, &s_new_cap, key);
                new_dirty = true;
                s_new_set_dirty = true;
            }
            if (!first_fresh[0]) snprintf(first_fresh, sizeof(first_fresh), "%s", key);
        }
    }
    for (int i = s_new_n - 1; i >= 0; i--) {
        if (!hs_has(&cur_set, s_new_keys[i])) {
            if (i < s_new_n - 1) {
                memmove(s_new_keys[i], s_new_keys[i + 1], (size_t)(s_new_n - 1 - i) * sizeof(s_new_keys[0]));
            }
            s_new_n--;
            new_dirty = true;
            s_new_set_dirty = true;
        }
    }
    for (int i = s_known_n - 1; i >= 0; i--) {
        if (!hs_has(&cur_set, s_known_keys[i])) {
            if (i < s_known_n - 1) {
                memmove(s_known_keys[i], s_known_keys[i + 1], (size_t)(s_known_n - 1 - i) * sizeof(s_known_keys[0]));
            }
            s_known_n--;
            known_dirty = true;
        }
    }
    hs_free(&known_set);
    hs_free(&cur_set);
    free(cur_keys);
    if (known_dirty) save_str_key_file(MF_DATA_DIR "/known_games.dat", s_known_keys, s_known_n);
    if (new_dirty)   save_str_key_file(MF_DATA_DIR "/new_games.dat",   s_new_keys,   s_new_n);
    if (first_fresh[0]) {
        if (out_first_new_key && max_len > 0) snprintf(out_first_new_key, max_len, "%s", first_fresh);
        return true;
    }
    return false;
}
bool config_has_whats_new(void) {
    return (s_new_n > 0);
}
typedef struct {
    const char *key;
    uint32_t hash;
    const GameEntry *g;
} WnMapSlot;

static int config_get_whats_new_games_ex(GameList *out, int max_items) {
    if (!out) return 0;
    gamelist_clear(out);
    if (s_new_n <= 0) return 0;
    int all_total = 0;
    for (int t = 0; t < 48; t++) all_total += g_app.by_apptype[t].count;
    int cap = 16;
    while (cap < all_total * 2 + 16) cap <<= 1;
    uint32_t mask = (uint32_t)(cap - 1);
    WnMapSlot *map = (WnMapSlot *)calloc((size_t)cap, sizeof(WnMapSlot));
    char *keys = (char *)malloc((size_t)(all_total > 0 ? all_total : 1) * 300u);
    if (!map || !keys) {
        free(map);
        free(keys);
        return 0;
    }
    int kidx = 0;
    for (int t = 0; t < 48; t++) {
        const GameList *gl = &g_app.by_apptype[t];
        for (int j = 0; j < gl->count; j++) {
            const GameEntry *g = &gl->items[j];
            if (g->is_hidden && !g_app.cfg.showHidden) continue;
            if (kidx >= all_total) break;
            char *kp = keys + (size_t)kidx * 300u;
            config_make_game_new_key(g, kp, 300u);
            kidx++;
            uint32_t h = 2166136261u;
            for (const unsigned char *p = (const unsigned char *)kp; *p; p++) {
                h ^= *p;
                h *= 16777619u;
            }
            uint32_t slot = h & mask;
            while (map[slot].key && !(map[slot].hash == h && strcmp(map[slot].key, kp) == 0)) {
                slot = (slot + 1u) & mask;
            }
            if (!map[slot].key) {
                map[slot].key = kp;
                map[slot].hash = h;
                map[slot].g = g;
            }
        }
    }
    int total = 0;
    for (int i = s_new_n - 1; i >= 0; i--) {
        const char *nk = s_new_keys[i];
        uint32_t h = 2166136261u;
        for (const unsigned char *p = (const unsigned char *)nk; *p; p++) {
            h ^= *p;
            h *= 16777619u;
        }
        uint32_t slot = h & mask;
        while (map[slot].key) {
            if (map[slot].hash == h && strcmp(map[slot].key, nk) == 0) {
                if (max_items <= 0 || out->count < max_items) {
                    gamelist_add(out, map[slot].g);
                }
                total++;
                break;
            }
            slot = (slot + 1u) & mask;
        }
    }
    free(map);
    free(keys);
    return total;
}

static int s_wn_total_cached = 0;
const GameList *config_get_whats_new_cached(void) {
    static GameList cache;
    static bool have = false;
    static long sig = -1;
    long ns = (long)s_new_n * 1000003L + (long)g_tab_vis_rev * 37L + (g_app.cfg.showHidden ? 1 : 0);
    for (int t = 0; t < 48; t++) ns = ns * 31 + g_app.by_apptype[t].count + (long)(uintptr_t)g_app.by_apptype[t].items;
    if (!have) { gamelist_init(&cache); have = true; sig = -1; }
    if (ns != sig) {
        s_wn_total_cached = config_get_whats_new_games_ex(&cache, 20);
        sig = ns;
    }
    return &cache;
}
int config_get_whats_new_total(void) {
    config_get_whats_new_cached();
    return s_wn_total_cached;
}
bool config_is_game_new(const GameEntry *g) {
    if (!g || s_new_n <= 0) return false;
    char key[300];
    config_make_game_new_key(g, key, sizeof(key));
    ensure_new_set();
    return hs_has(&s_new_set, key);
}
static bool s_new_file_dirty = false;
void config_flush_new_games(void) {
    if (!s_new_file_dirty) return;
    s_new_file_dirty = false;
    save_str_key_file(MF_DATA_DIR "/new_games.dat", s_new_keys, s_new_n);
}
void config_mark_game_seen_key(const char *key) {
    if (!key || !key[0] || s_new_n <= 0) return;
    for (int i = 0; i < s_new_n; i++) {
        if (strcmp(s_new_keys[i], key) == 0) {
            if (i < s_new_n - 1) {
                memmove(s_new_keys[i], s_new_keys[i + 1], (size_t)(s_new_n - 1 - i) * sizeof(s_new_keys[0]));
            }
            s_new_n--;
            s_new_set_dirty = true;
            s_new_file_dirty = true;
            return;
        }
    }
}
void config_mark_game_seen(const GameEntry *g) {
    if (!g || s_new_n <= 0) return;
    char key[300];
    config_make_game_new_key(g, key, sizeof(key));
    config_mark_game_seen_key(key);
}
void config_load_art_sources(void) {
    s_art_src_n = 0; s_lk_gen++;
    size_t sz = 0;
    char *s = (char *)sys_read_file_all(MF_DATA_DIR "/art_sources.dat", &sz);
    if (!s) return;
    char *p = s;
    while (*p) {
        char *eol = strchr(p, '\n');
        if (eol) *eol = '\0';
        char *eq = strrchr(p, '=');
        if (eq) {
            *eq = '\0';
            int c = 0, b = 0, l = 0, e = 0, sq = 0, ct = 0;
            if (sscanf(eq + 1, "%d,%d,%d,%d,%d,%d", &c, &b, &l, &e, &sq, &ct) >= 3) {
                if (c < 0 || c > 19) c = 0;
                if (b < 0 || b > 19) b = 0;
                if (l < 0 || l > 3) l = 0;
                if (e < 0 || e > 19) e = 0;
                if (sq < 0 || sq > 19) sq = 0;
                if (ct < 0 || ct > 19) ct = 0;
                if (p[0] && (c != 0 || b != 0 || l != 0 || e != 0 || sq != 0 || ct != 0)) {
                    if (s_art_src_n >= s_art_src_cap) {
                        s_art_src_cap = s_art_src_cap == 0 ? 32 : s_art_src_cap * 2;
                        s_art_src = (ArtSrcItem *)realloc(s_art_src, (size_t)s_art_src_cap * sizeof(ArtSrcItem));
                    }
                    snprintf(s_art_src[s_art_src_n].key, sizeof(s_art_src[0].key), "%s", p);
                    s_art_src[s_art_src_n].cover    = c;
                    s_art_src[s_art_src_n].bg       = b;
                    s_art_src[s_art_src_n].logo     = l;
                    s_art_src[s_art_src_n].enlarged = e;
                    s_art_src[s_art_src_n].square   = sq;
                    s_art_src[s_art_src_n].cart     = ct;
                    s_art_src_n++;
                }
            }
        }
        if (!eol) break;
        p = eol + 1;
    }
    free(s);
}
void config_save_art_sources(void) {
    FILE *fp = fopen(MF_DATA_DIR "/art_sources.dat", "w");
    if (!fp) return;
    for (int i = 0; i < s_art_src_n; i++) {
        if (s_art_src[i].cover || s_art_src[i].bg || s_art_src[i].logo || s_art_src[i].enlarged || s_art_src[i].square || s_art_src[i].cart) {
            fprintf(fp, "%s=%d,%d,%d,%d,%d,%d\n", s_art_src[i].key,
                    s_art_src[i].cover, s_art_src[i].bg, s_art_src[i].logo, s_art_src[i].enlarged, s_art_src[i].square, s_art_src[i].cart);
        }
    }
    fclose(fp);
}
static const char *art_scope_key(const char *game_id, char *buf, size_t n) {
    if (g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE) {
        snprintf(buf, n, "C~%s", game_id);
    } else {
        snprintf(buf, n, "V%d~%s", g_app.cfg.ps5ViewStyle, game_id);
    }
    return buf;
}
int config_get_art_source(const char *game_id, int kind) {
    if (!game_id || !game_id[0]) return ART_SRC_AUTO;
    int st = g_app.cfg.ps5ViewStyle;
    SrcMemo *m = &s_src_memo[lk_hash(game_id, 0, kind)];
    if (m->gen == s_lk_gen && m->style == st && m->kind == kind && strcmp(m->name, game_id) == 0) return m->val;
    const char *orig = game_id;
    char scoped[256];
    game_id = art_scope_key(game_id, scoped, sizeof(scoped));
    int val = ART_SRC_AUTO;
    bool hit = false;
    for (int i = 0; i < s_art_src_n; i++) {
        if (strcmp(s_art_src[i].key, game_id) == 0) {
            if (kind == 0) val = s_art_src[i].cover;
            else if (kind == 1) val = s_art_src[i].bg;
            else if (kind == 2) val = s_art_src[i].logo;
            else if (kind == 3) val = s_art_src[i].enlarged;
            else if (kind == 4) val = s_art_src[i].square;
            else if (kind == 5) val = s_art_src[i].cart;
            hit = true;
            break;
        }
    }
    if (!hit && st != VIEW_CARTRIDGE) {
        for (int i = 0; i < s_art_src_n; i++) {
            if (strcmp(s_art_src[i].key, orig) == 0) {
                if (kind == 0) val = s_art_src[i].cover;
                else if (kind == 1) val = s_art_src[i].bg;
                else if (kind == 2) val = s_art_src[i].logo;
                else if (kind == 3) val = s_art_src[i].enlarged;
                else if (kind == 4) val = s_art_src[i].square;
                else if (kind == 5) val = s_art_src[i].cart;
                break;
            }
        }
    }
    if (strlen(orig) < sizeof(m->name)) {
        m->gen = s_lk_gen; m->style = st; m->kind = kind; m->val = val;
        snprintf(m->name, sizeof(m->name), "%s", orig);
    }
    return val;
}
static bool s_art_batch = false;
void config_art_sources_batch(bool on) {
    if (s_art_batch && !on) {
        s_art_batch = false;
        config_save_art_sources();
    } else {
        s_art_batch = on;
    }
}
void config_set_art_source(const char *game_id, int kind, int src) {
    if (!game_id || !game_id[0] || kind < 0 || kind > 5) return;
    if (src < 0 || src > 19) src = 0;
    s_lk_gen++;
    const char *orig = game_id;
    char scoped[256];
    game_id = art_scope_key(game_id, scoped, sizeof(scoped));
    bool orig_cleared = false;
    if (src == 0) {
        for (int i = 0; i < s_art_src_n; i++) {
            if (strcmp(s_art_src[i].key, orig) == 0) {
                if (kind == 0) s_art_src[i].cover = 0;
                else if (kind == 1) s_art_src[i].bg = 0;
                else if (kind == 2) s_art_src[i].logo = 0;
                else if (kind == 3) s_art_src[i].enlarged = 0;
                else if (kind == 4) s_art_src[i].square = 0;
                else s_art_src[i].cart = 0;
                orig_cleared = true;
                break;
            }
        }
    }
    int idx = -1;
    for (int i = 0; i < s_art_src_n; i++) {
        if (strcmp(s_art_src[i].key, game_id) == 0) { idx = i; break; }
    }
    if (idx < 0) {
        if (src == 0) {
            if (orig_cleared && !s_art_batch) config_save_art_sources();
            return;
        }
        if (s_art_src_n >= s_art_src_cap) {
            s_art_src_cap = s_art_src_cap == 0 ? 32 : s_art_src_cap * 2;
            s_art_src = (ArtSrcItem *)realloc(s_art_src, (size_t)s_art_src_cap * sizeof(ArtSrcItem));
        }
        idx = s_art_src_n++;
        memset(&s_art_src[idx], 0, sizeof(ArtSrcItem));
        snprintf(s_art_src[idx].key, sizeof(s_art_src[idx].key), "%s", game_id);
    }
    if (kind == 0) s_art_src[idx].cover = src;
    else if (kind == 1) s_art_src[idx].bg = src;
    else if (kind == 2) s_art_src[idx].logo = src;
    else if (kind == 3) s_art_src[idx].enlarged = src;
    else if (kind == 4) s_art_src[idx].square = src;
    else s_art_src[idx].cart = src;
    if (!s_art_batch) config_save_art_sources();
}
const char *config_art_source_name(int src) {
    switch (src) {
        case ART_SRC_ORIGINAL:  return "Original App";
        case ART_SRC_STEAMGRID: return "Portrait";
        case ART_SRC_CUSTOM:    return "Custom";
        case ART_SRC_WIDE:      return "Wide Cover 1";
        case ART_SRC_HERO:      return "Hero 1";
        case ART_SRC_SQUARE:    return "Square Cover";
        case ART_SRC_WIDE2:     return "Wide Cover 2";
        case ART_SRC_WIDE3:     return "Wide Cover 3";
        case ART_SRC_WIDE4:     return "Wide Cover 4";
        case ART_SRC_WIDE5:     return "Wide Cover 5";
        case ART_SRC_HERO2:     return "Hero 2";
        case ART_SRC_HERO3:     return "Hero 3";
        case ART_SRC_HERO4:     return "Hero 4";
        case ART_SRC_HERO5:     return "Hero 5";
        case ART_SRC_BG_CART:   return "Background";
        case ART_SRC_CART_LB:   return "LaunchBox Cart";
        case ART_SRC_LIBRETRO:  return "Cover (Libretro)";
        case ART_SRC_HEXFLOW:   return "Cover (HexFlow)";
        case ART_SRC_LAUNCHBOX: return "Cover (LaunchBox)";
        default:                return "Auto";
    }
}
static int cmp_wall(const void *a, const void *b) {
    const WallpaperEntry *wa = (const WallpaperEntry *)a;
    const WallpaperEntry *wb = (const WallpaperEntry *)b;
    return strcasecmp(wa->filename, wb->filename);
}
void config_scan_wallpapers(void) {
    free(g_app.wallpapers);
    g_app.wallpapers = NULL;
    g_app.wallpaper_count = 0;
    DirEntryInfo *ents = NULL;
    int n = sys_list_dir(MF_WALLPAPER_DIR, &ents);
    int cap = 1 + n;
    g_app.wallpapers = (WallpaperEntry *)calloc((size_t)cap, sizeof(WallpaperEntry));
    g_app.wallpapers[0].filename[0] = '\0';
    snprintf(g_app.wallpapers[0].display_name, 256, "Default");
    g_app.wallpapers[0].path[0] = '\0';
    g_app.wallpaper_count = 1;
    for (int i = 0; i < n; i++) {
        if (ents[i].is_dir) continue;
        const char *ext = strrchr(ents[i].name, '.');
        if (!ext) continue;
        if (strcasecmp(ext, ".png") == 0 || strcasecmp(ext, ".jpg") == 0) {
            WallpaperEntry *w = &g_app.wallpapers[g_app.wallpaper_count++];
            snprintf(w->filename, 256, "%s", ents[i].name);
            snprintf(w->display_name, 256, "%.*s", (int)(ext - ents[i].name), ents[i].name);
            snprintf(w->path, 512, "%s/%s", MF_WALLPAPER_DIR, ents[i].name);
        }
    }
    sys_free_dir_list(ents);
    if (g_app.wallpaper_count > 2) {
        qsort(&g_app.wallpapers[1], (size_t)(g_app.wallpaper_count - 1), sizeof(WallpaperEntry), cmp_wall);
    }
}
bool config_delete_all_data(void) {
    return sys_delete_dir_recursive(MF_DATA_DIR);
}
typedef struct { char key[280]; } InfoHidItem;
static InfoHidItem *s_infohid = NULL; static int s_infohid_n = 0, s_infohid_cap = 0;
static bool s_infohid_loaded = false;
static void info_hidden_load(void) {
    s_infohid_loaded = true;
    s_infohid_n = 0;
    size_t sz = 0;
    char *s = (char *)sys_read_file_all(MF_DATA_DIR "/info_hidden.dat", &sz);
    if (!s) return;
    char *p = s;
    while (*p) {
        char *eol = strchr(p, '\n');
        if (eol) *eol = '\0';
        if (p[0]) {
            if (s_infohid_n >= s_infohid_cap) {
                s_infohid_cap = s_infohid_cap == 0 ? 32 : s_infohid_cap * 2;
                s_infohid = (InfoHidItem *)realloc(s_infohid, (size_t)s_infohid_cap * sizeof(InfoHidItem));
            }
            snprintf(s_infohid[s_infohid_n++].key, 280, "%s", p);
        }
        if (!eol) break;
        p = eol + 1;
    }
    free(s);
}
static int info_hidden_find(const char *k) {
    for (int i = 0; i < s_infohid_n; i++) if (strcmp(s_infohid[i].key, k) == 0) return i;
    return -1;
}
bool config_show_info_get(const GameEntry *g) {
    if (!g) return true;
    if (!s_infohid_loaded) info_hidden_load();
    char k[280];
    compat_key(g, k, sizeof(k));
    return info_hidden_find(k) < 0;
}
void config_show_info_toggle(const GameEntry *g) {
    if (!g) return;
    if (!s_infohid_loaded) info_hidden_load();
    char k[280];
    compat_key(g, k, sizeof(k));
    int i = info_hidden_find(k);
    if (i >= 0) {
        s_infohid[i] = s_infohid[--s_infohid_n];
    } else {
        if (s_infohid_n >= s_infohid_cap) {
            s_infohid_cap = s_infohid_cap == 0 ? 32 : s_infohid_cap * 2;
            s_infohid = (InfoHidItem *)realloc(s_infohid, (size_t)s_infohid_cap * sizeof(InfoHidItem));
        }
        snprintf(s_infohid[s_infohid_n++].key, 280, "%s", k);
    }
    FILE *fp = fopen(MF_DATA_DIR "/info_hidden.dat", "w");
    if (!fp) return;
    for (int j = 0; j < s_infohid_n; j++) fprintf(fp, "%s\n", s_infohid[j].key);
    fclose(fp);
}
