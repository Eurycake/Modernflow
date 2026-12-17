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

#define MF_COLOR_WHEEL_COUNT 19
#define MF_VIEW_COUNT 6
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
    ART_SRC_HERO5     = 14
} ArtSource;

typedef struct {
    char name[256];               /* Title ID (Vita/PSP/PSM) or ROM filename */
    char apptitle[256];           /* Clean display title */
    char name_title_search[256];  /* Libretro / online cover search name */
    char game_path[512];          /* Full path to ROM / ISO / app folder */
    char icon_path[512];          /* Cover image path */
    char snap_path_local[512];    /* Background / screenshot path */
    char icon2_path[512];         /* Small square/circle icon path */
    char cover_path_local[256];
    char cover_path_online[256];
    char snap_path_online[256];
    char core_override[128];
    char crc_hex[16];

    int app_type;                 /* 0..47 (SystemsToScan apptype) */
    int app_type_default;
    bool is_directory;
    bool has_cover;
    bool is_favourite;
    bool is_hidden;
    bool is_cartridge;
    int compat_status;            /* 0=none, 1=verified, 2=playable, 3=unsupported */
    int custom_sort_order;

    /* Adrenaline per-game flags */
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
    /* Core settings matching config.dat */
    int setReflections;
    int setSounds;
    int themeColor;               /* PSish theme color */
    int setBackground;            /* active view wallpaper index */
    int setLanguage;              /* 0..21 */
    int showView;                 /* 7 */
    int showHomebrews;
    int startupScan;
    int startCategory;            /* 0..49, 51+ */
    int showRecentlyPlayed;
    int showAll;
    int Adrenaline_roms;          /* 1=ux0,2=ur0,3=imc0,4=xmc0,5=uma0 */
    int Game_Backgrounds;
    int setMusic;
    int setMusicShuffle;
    int setSwap_X_O_buttons;
    int setAdrPSButton;
    int showHidden;
    int showCollections;
    int filterGames;              /* 0=All, 1=Favs, 2=Hidden, 3=MissingCovers, 4=Compat */
    int showMissingCovers;
    int smoothScrolling;
    int set2DViews;
    int setChangeViews;
    int setTime;                  /* 0=24h, 1=12h */
    int setCRCScan;
    int showSysApps;
    int setPSPExtractBG;
    int setShowCores;
    int setScanCartridges;

    int ps5PanelColor;
    int ps5ViewStyle;             /* 0..4 */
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

    /* PSish MyShell-inspired options */
    int ps5CarouselLayout;        /* 0=Classic, 1=Future */
    int ps5SmoothBounce;          /* 0=Off, 1=On */
    int ps5DynamicTheme;          /* 0=Off, 1=PS5 Waves, 2=Particles, 3=Waves + Particles */

    /* DECKish VitaDeck-inspired options */
    int deckLayoutMode;           /* 0=Classic, 1=VitaDeck */
    int deckUiSounds;             /* 0=Off, 1=Steam Deck UI SFX */
    int bgTransition;             /* 0=Default wipe,1=Crossfade,2=Slide/Push,3=Dip to Black,4=Zoom Dissolve,5=Wipe/Reveal,6=Blur */
    int coverSize[MF_VIEW_COUNT]; /* per theme: 0=Small,1=Default,2=Large,3=X-Large */
    int focusZoom[MF_VIEW_COUNT]; /* per theme: 0=Off,1=Small,2=Default,3=Large,4=X-Large */

    /* Cartridge (Socket) theme options */
    int cartThemeMode;            /* 0=Lavender, 1=Cream, 2=Dark */
    int cartPattern;              /* 0=Graph, 1=Dots, 2=Plus, 3=Hatch, 4=Grain */
    int cartPatOpacity;           /* 0..40 (%) */
    int cartVignette;             /* 0..80 (%) */
    int showInfoInMain;           /* 1=show game info on main screen, 0=hide info */

    char startCategory_collection[128];
    char username[32];

    /* Default quick-launch apps */
    char def_store[8][32];
    int  def_store_count;
    char def_files[8][32];
    int  def_files_count;
    char def_media[8][32];
    int  def_media_count;
} AppConfig;

/* Global application state container */
typedef struct {
    AppConfig cfg;

    /* Master lists by apptype 0..47 */
    GameList by_apptype[48];
    GameList all_games;           /* combined view */
    GameList favorites;
    GameList recently_played;
    GameList search_results;
    GameList active_view_list;    /* filtered/sorted list for current category */

    Collection *collections;
    int collection_count;
    int collection_cap;

    WallpaperEntry *wallpapers;
    int wallpaper_count;

    char search_query[128];
    int current_category;         /* 0..49 or 51+ */
    int selected_index;           /* 0-based index into active_view_list */
    int show_menu;                /* 0 = main view, 1..34, 61 = menus */
    bool running;
    bool need_rescan;
    bool need_full_restart;
} AppState;

extern AppState g_app;

void gamelist_init(GameList *gl);
void gamelist_free(GameList *gl);
void gamelist_clear(GameList *gl);
GameEntry *gamelist_add(GameList *gl, const GameEntry *entry);
void gamelist_remove_at(GameList *gl, int idx);

#ifdef __cplusplus
}
#endif

#endif /* MODERNFLOW_CORE_TYPES_H */
