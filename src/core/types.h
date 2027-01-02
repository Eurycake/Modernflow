#ifndef MODERNFLOW_CORE_TYPES_H
#define MODERNFLOW_CORE_TYPES_H
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
#define MF_DATA_DIR       "ux0:/data/ModernFlow"
#define MF_CACHE_DIR      "ux0:/data/ModernFlow/CACHE"
#define MF_COVERS_DIR     "ux0:/data/ModernFlow/COVERS"
#define MF_BACKGROUNDS_DIR "ux0:/data/ModernFlow/BACKGROUNDS"
#define MF_LOGOS_DIR      "ux0:/data/ModernFlow/LOGOS"
#define MF_CUSTOM_ART_DIR "ux0:/data/ModernFlow/CUSTOM"
#define MF_ICONS_DIR      "ux0:/data/ModernFlow/ICONS"
#define MF_WALLPAPER_DIR  "ux0:/data/ModernFlow/WALLPAPER"
#define MF_MUSIC_DIR      "ux0:/data/ModernFlow/MUSIC"
#define MF_ROMS_DIR       "ux0:/data/ModernFlow/ROMS"
#define MF_TITLES_DIR     "ux0:/data/ModernFlow/TITLES"
#define MF_COLLECTIONS_DIR "ux0:/data/ModernFlow/COLLECTIONS"
#define MF_DATABASES_DIR  "ux0:/data/ModernFlow/DATABASES"
#define MF_RETROFLOW_DIR  "ux0:/data/RetroFlow"
#define MF_APP_VERSION    "0.6.9"
#define ART_DL_SGDB       (1 << 0)
#define ART_DL_HEXFLOW    (1 << 1)
#define ART_DL_LIBRETRO   (1 << 2)
#define ART_DL_LAUNCHBOX  (1 << 3)
#define ART_DL_DEFAULT    (ART_DL_SGDB | ART_DL_HEXFLOW)
#define MF_COLOR_WHEEL_COUNT 19
#define MF_VIEW_COUNT 6
#define MF_CAT_HIDDEN -10
#define MF_START_CAT_LAST_PLAYED 49
typedef enum {
    VIEW_PSISH     = 0,
    VIEW_DECKISH   = 1,
    VIEW_XISH      = 2,
    VIEW_NSWISH    = 3,
    VIEW_CARTRIDGE = 4,
    VIEW_FLIXISH   = 5
} ViewStyle;
typedef enum {
    ART_SRC_AUTO      = 0,
    ART_SRC_ORIGINAL  = 1,
    ART_SRC_STEAMGRID = 2,
    ART_SRC_CUSTOM    = 3,
    ART_SRC_WIDE      = 4,
    ART_SRC_HERO      = 5,
    ART_SRC_SQUARE    = 6,
    ART_SRC_WIDE2     = 7,
    ART_SRC_WIDE3     = 8,
    ART_SRC_HERO2     = 9,
    ART_SRC_HERO3     = 10,
    ART_SRC_WIDE4     = 11,
    ART_SRC_WIDE5     = 12,
    ART_SRC_HERO4     = 13,
    ART_SRC_HERO5     = 14,
    ART_SRC_CART_LB   = 15,
    ART_SRC_BG_CART   = 16,
    ART_SRC_LIBRETRO  = 17,
    ART_SRC_HEXFLOW   = 18,
    ART_SRC_LAUNCHBOX = 19
} ArtSource;
typedef struct {
    char name[256];
    char apptitle[256];
    char name_title_search[256];
    char game_path[512];
    char icon_path[512];
    char snap_path_local[512];
    char icon2_path[512];
    char cover_path_local[256];
    char cover_path_online[256];
    char snap_path_online[256];
    char core_override[128];
    char crc_hex[16];
    int app_type;
    int app_type_default;
    bool is_directory;
    bool has_cover;
    bool is_favourite;
    bool is_hidden;
    bool is_cartridge;
    int compat_status;
    int custom_sort_order;
    int adr_driver;
    int adr_execute;
    int adr_plugins;
    int adr_speed;
    int adr_highmem;
    int adr_nonpdrm;
    int adr_suspend;
} GameEntry;
typedef struct {
    GameEntry *items;
    int count;
    int capacity;
} GameList;
typedef struct {
    char filename[128];
    char display_name[128];
    char table_name[128];
    GameList games;
} Collection;
typedef struct {
    char filename[256];
    char display_name[256];
    char path[512];
} WallpaperEntry;
typedef struct {
    int setReflections;
    int setSounds;
    int themeColor;
    int setBackground;
    int setLanguage;
    int showView;
    int showHomebrews;
    int startupScan;
    int startCategory;
    int showRecentlyPlayed;
    int showAll;
    int Adrenaline_roms;
    int Game_Backgrounds;
    int hdBackgrounds;
    int artSourcesMask;
    int useRetroFlowArt;
    int setMusic;
    int setMusicShuffle;
    int setSwap_X_O_buttons;
    int setAdrPSButton;
    int showHidden;
    int hiddenShortcut;
    int showCollections;
    int filterGames;
    int showMissingCovers;
    int smoothScrolling;
    int set2DViews;
    int setChangeViews;
    int setTime;
    int setCRCScan;
    int showSysApps;
    int setPSPExtractBG;
    int setShowCores;
    int setScanCartridges;
    int debugLog;
    int ps5PanelColor;
    int ps5ViewStyle;
    int deckThemeColor;
    int xishThemeColor;
    int deckPanelColor;
    int xishPanelColor;
    int ps5HighlightColor;
    int deckHighlightColor;
    int xishHighlightColor;
    int nswThemeColor;
    int nswPanelColor;
    int nswHighlightColor;
    int flixThemeColor;
    int flixPanelColor;
    int flixHighlightColor;
    int viewBgMode[MF_VIEW_COUNT];
    int viewWall[MF_VIEW_COUNT];
    int viewCoverShape[MF_VIEW_COUNT];
    int viewCoverEdge[MF_VIEW_COUNT];
    int ps5CarouselLayout;
    int ps5SmoothBounce;
    int ps5DynamicTheme;
    int deckLayoutMode;
    int deckUiSounds;
    int themeUiSounds;
    int sfxVolume;
    int bgTransition;
    int coverSize[MF_VIEW_COUNT];
    int focusZoom[MF_VIEW_COUNT];
    int cartThemeMode;
    int cartPattern;
    int cartPatOpacity;
    int cartVignette;
    int showInfoInMain;
    int ps5ShowRecent;
    int ps5ShowFooterHints;
    int ps5ShowGameCount;
    int xishShowRecent;
    int xishShowFooterHints;
    int xishShowGameCount;
    char startCategory_collection[128];
    char username[32];
    char def_store[8][32];
    int  def_store_count;
    char def_files[8][32];
    int  def_files_count;
    char def_media[8][32];
    int  def_media_count;
} AppConfig;
typedef struct {
    AppConfig cfg;
    GameList by_apptype[48];
    GameList all_games;
    GameList favorites;
    GameList recents_all;
    GameList recently_played;
    GameList search_results;
    GameList active_view_list;
    Collection *collections;
    int collection_count;
    int collection_cap;
    WallpaperEntry *wallpapers;
    int wallpaper_count;
    char search_query[128];
    int current_category;
    int selected_index;
    int show_menu;
    bool running;
    bool need_rescan;
    int rescan_mode;           /* 0/1=full, 2=system, 3=auto-detect, 4=add single folder */
    int rescan_apptype;        /* app_type for mode 2/4 (-1 = Auto-Detect in mode 4) */
    char rescan_path[512];     /* newly added folder for mode 4 */
    char rescan_old_path[512]; /* old folder to prune for mode 2/3 */
    bool need_full_restart;
} AppState;
extern AppState g_app;
void gamelist_init(GameList *gl);
void gamelist_free(GameList *gl);
void gamelist_clear(GameList *gl);
GameEntry *gamelist_add(GameList *gl, const GameEntry *entry);
const GameList *config_get_whats_new_cached(void);
extern unsigned g_tab_vis_rev;
void gamelist_remove_at(GameList *gl, int idx);
#ifdef __cplusplus
}
#endif
#endif
