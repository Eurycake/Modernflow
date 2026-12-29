#include "core/systems.h"
#include "core/types.h"
#include "core/lang.h"
#include "platform/vita_sys.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static const SystemDef s_sys_defs[MF_MAX_SYSTEM_DEFS] = {
    { 1,  "games_table", "db_games.lua", NULL, NULL,
      "Sony - PlayStation Vita",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/PSVita/", "",
      "missing_cover_psv.png", "icon_psv.png", NULL, NULL, {NULL}, 0 },
    { 0,  "homebrews_table", "db_homebrews.lua", NULL, NULL,
      "Homebrew",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/PSVita/", "",
      "missing_cover_homebrew.png", "icon_homebrew.png", NULL, NULL, {NULL}, 0 },
    { 2,  "psp_table", "db_psp.lua", NULL, NULL,
      "Sony - PlayStation Portable",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/PSP/",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/PSP/Named_Snaps/",
      "missing_cover_psp.png", "icon_psp.png", NULL, NULL, {NULL}, 0 },
    { 3,  "psx_table", "db_psx.lua", "PlayStation", MF_ROMS_DIR "/Sony - PlayStation - RetroArch",
      "Sony - PlayStation",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/PS1/",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/PS1/Named_Snaps/",
      "missing_cover_psx.png", "icon_psx.png", NULL, NULL,
      {".pbp", ".cue", ".img", ".mdf", ".toc", ".cbn", ".m3u", ".ccd", ".chd", NULL}, 1 },
    { 5,  "n64_table", "db_n64.lua", "Nintendo_64", MF_ROMS_DIR "/Nintendo - Nintendo 64",
      "Nintendo - Nintendo 64",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/N64/Covers/",
      "https://raw.githubusercontent.com/libretro-thumbnails/Nintendo_-_Nintendo_64/ec7430189022b591a8fb0fa16101201f861363f8/Named_Snaps/",
      "missing_cover_n64.png", "icon_n64.png", "n64", NULL, {NULL}, 0 },
    { 6,  "snes_table", "db_snes.lua", "Super_Nintendo", MF_ROMS_DIR "/Nintendo - Super Nintendo Entertainment System",
      "Nintendo - Super Nintendo Entertainment System",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/SNES/Covers/",
      "https://raw.githubusercontent.com/libretro-thumbnails/Nintendo_-_Super_Nintendo_Entertainment_System/5c469e48755fec26b4b9d651b6962a2cdea3133d/Named_Snaps/",
      "missing_cover_snes.png", "icon_snes.png", "snes", NULL, {NULL}, 0 },
    { 7,  "nes_table", "db_nes.lua", "Nintendo_Entertainment_System", MF_ROMS_DIR "/Nintendo - Nintendo Entertainment System",
      "Nintendo - Nintendo Entertainment System",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/NES/Covers/",
      "https://raw.githubusercontent.com/libretro-thumbnails/Nintendo_-_Nintendo_Entertainment_System/f4415b21a256bcbe7b30a9d71a571d6ba4815c71/Named_Snaps/",
      "missing_cover_nes.png", "icon_nes.png", "nes", NULL, {NULL}, 0 },
    { 8,  "gba_table", "db_gba.lua", "Game_Boy_Advance", MF_ROMS_DIR "/Nintendo - Game Boy Advance",
      "Nintendo - Game Boy Advance",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/GBA/Covers/",
      "https://raw.githubusercontent.com/libretro-thumbnails/Nintendo_-_Game_Boy_Advance/fd58a8fae1cec5857393c0405c3d0514c7fdf6cf/Named_Snaps/",
      "missing_cover_gba.png", "icon_gba.png", "gba", NULL, {NULL}, 0 },
    { 9,  "gbc_table", "db_gbc.lua", "Game_Boy_Color", MF_ROMS_DIR "/Nintendo - Game Boy Color",
      "Nintendo - Game Boy Color",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/GBC/Covers/",
      "https://raw.githubusercontent.com/libretro-thumbnails/Nintendo_-_Game_Boy_Color/a0cc546d2b4e2eebefdcf91b90ae3601c377c3ce/Named_Snaps/",
      "missing_cover_gbc.png", "icon_gbc.png", "gbc", NULL, {NULL}, 0 },
    { 10, "gb_table", "db_gb.lua", "Game_Boy", MF_ROMS_DIR "/Nintendo - Game Boy",
      "Nintendo - Game Boy",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/GB/Covers/",
      "https://raw.githubusercontent.com/libretro-thumbnails/Nintendo_-_Game_Boy/d5ad94ba8c5159381d7f618ec987e609d23ae203/Named_Snaps/",
      "missing_cover_gb.png", "icon_gb.png", "gb", NULL, {NULL}, 0 },
    { 11, "dreamcast_table", "db_dreamcast.lua", "Sega_Dreamcast", MF_ROMS_DIR "/Sega - Dreamcast",
      "Sega - Dreamcast",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/DC/Covers/",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/DC/Named_Snaps/",
      "missing_cover_dreamcast_eur.png", "icon_dreamcast_eur.png", NULL, NULL,
      {".cdi", ".gdi", ".chd", NULL}, 1 },
    { 12, "sega_cd_table", "db_sega_cd.lua", "Sega_CD", MF_ROMS_DIR "/Sega - Mega-CD - Sega CD",
      "Sega - Mega-CD - Sega CD",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/SEGA_CD/Covers/",
      "https://raw.githubusercontent.com/libretro-thumbnails/Sega_-_Mega-CD_-_Sega_CD/a8737a2a394645f27415f7346ac2ceb0cfcd0942/Named_Snaps/",
      "missing_cover_sega_cd.png", "icon_sega_cd.png", NULL, NULL,
      {".chd", ".cue", NULL}, 1 },
    { 13, "s32x_table", "db_32x.lua", "Sega_32X", MF_ROMS_DIR "/Sega - 32X",
      "Sega - 32X",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/32X/Covers/",
      "https://raw.githubusercontent.com/libretro-thumbnails/Sega_-_32X/4deb45e651e29506a7bfc440408b3343f0e1a3ae/Named_Snaps/",
      "missing_cover_32x.png", "icon_32x.png", "32x", NULL, {NULL}, 0 },
    { 14, "md_table", "db_md.lua", "Sega_Mega_Drive", MF_ROMS_DIR "/Sega - Mega Drive - Genesis",
      "Sega - Mega Drive - Genesis",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/MD/Covers/",
      "https://raw.githubusercontent.com/libretro-thumbnails/Sega_-_Mega_Drive_-_Genesis/6ac232741f979a6f0aa54d077ff392fe170f4725/Named_Snaps/",
      "missing_cover_md.png", "icon_md.png", "md", NULL, {NULL}, 0 },
    { 15, "sms_table", "db_sms.lua", "Sega_Master_System", MF_ROMS_DIR "/Sega - Master System - Mark III",
      "Sega - Master System - Mark III",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/SMS/Covers/",
      "https://raw.githubusercontent.com/libretro-thumbnails/Sega_-_Master_System_-_Mark_III/02f8c7f989db6124475b7e0978c27af8534655eb/Named_Snaps/",
      "missing_cover_sms.png", "icon_sms.png", "sms", NULL, {NULL}, 0 },
    { 16, "gg_table", "db_gg.lua", "Sega_Game_Gear", MF_ROMS_DIR "/Sega - Game Gear",
      "Sega - Game Gear",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/GG/Covers/",
      "https://raw.githubusercontent.com/libretro-thumbnails/Sega_-_Game_Gear/b99b424d2adcf5ccd45c372db2c15f01653f2b92/Named_Snaps/",
      "missing_cover_gg.png", "icon_gg.png", "gg", NULL, {NULL}, 0 },
    { 17, "tg16_table", "db_tg16.lua", "TurboGrafx_16", MF_ROMS_DIR "/NEC - TurboGrafx 16",
      "NEC - TurboGrafx 16",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/TG16/Covers/",
      "https://raw.githubusercontent.com/libretro-thumbnails/NEC_-_PC_Engine_-_TurboGrafx_16/d0d6e27f84d757416799e432154e0adcadb154c9/Named_Snaps/",
      "missing_cover_tg16.png", "icon_tg16.png", "pce_tg16", NULL, {NULL}, 0 },
    { 18, "tgcd_table", "db_tgcd.lua", "TurboGrafx_CD", MF_ROMS_DIR "/NEC - TurboGrafx CD",
      "NEC - TurboGrafx CD",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/TG_CD/Covers/",
      "https://raw.githubusercontent.com/libretro-thumbnails/NEC_-_PC_Engine_CD_-_TurboGrafx-CD/cd554a5cdca862f090e6c3f9510a3b1b6c2d5b38/Named_Snaps/",
      "missing_cover_tgcd.png", "icon_tgcd.png", NULL, NULL,
      {".chd", ".cue", NULL}, 1 },
    { 19, "pce_table", "db_pce.lua", "PC_Engine", MF_ROMS_DIR "/NEC - PC Engine",
      "NEC - PC Engine",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/PCE/Covers/",
      "https://raw.githubusercontent.com/libretro-thumbnails/NEC_-_PC_Engine_-_TurboGrafx_16/d0d6e27f84d757416799e432154e0adcadb154c9/Named_Snaps/",
      "missing_cover_pce.png", "icon_pce.png", "pce_tg16", NULL, {NULL}, 0 },
    { 20, "pcecd_table", "db_pcecd.lua", "PC_Engine_CD", MF_ROMS_DIR "/NEC - PC Engine CD",
      "NEC - PC Engine CD",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/PCE_CD/Covers/",
      "https://raw.githubusercontent.com/libretro-thumbnails/NEC_-_PC_Engine_CD_-_TurboGrafx-CD/cd554a5cdca862f090e6c3f9510a3b1b6c2d5b38/Named_Snaps/",
      "missing_cover_pcecd.png", "icon_pcecd.png", NULL, NULL,
      {".chd", ".cue", NULL}, 1 },
    { 21, "amiga_table", "db_amiga.lua", "Amiga", MF_ROMS_DIR "/Commodore - Amiga",
      "Commodore - Amiga",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/AMIGA/Covers/",
      "https://raw.githubusercontent.com/libretro-thumbnails/Commodore_-_Amiga/b6446e83b3dc93446371a5dbfb0f24574eb56461/Named_Snaps/",
      "missing_cover_amiga.png", "icon_amiga.png", NULL, "amiga.db", {NULL}, 0 },
    { 22, "c64_table", "db_c64.lua", "Commodore_64", MF_ROMS_DIR "/Commodore - 64",
      "Commodore - 64",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/C64/Covers/",
      "https://raw.githubusercontent.com/libretro-thumbnails/Commodore_-_64/df90042ef9823d1b0b9d3ec303051f555dca2246/Named_Snaps/",
      "missing_cover_c64.png", "icon_c64.png", NULL, NULL, {NULL}, 0 },
    { 23, "wswan_col_table", "db_wswan_col.lua", "WonderSwan_Color", MF_ROMS_DIR "/Bandai - WonderSwan Color",
      "Bandai - WonderSwan Color",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/WSWAN_COL/Covers/",
      "https://raw.githubusercontent.com/libretro-thumbnails/Bandai_-_WonderSwan_Color/5b57a78fafa4acb8590444c15c116998fcea9dce/Named_Snaps/",
      "missing_cover_wswan_col.png", "icon_wswan_col.png", "wswan_col", NULL, {NULL}, 0 },
    { 24, "wswan_table", "db_wswan.lua", "WonderSwan", MF_ROMS_DIR "/Bandai - WonderSwan",
      "Bandai - WonderSwan",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/WSWAN/Covers/",
      "https://raw.githubusercontent.com/libretro-thumbnails/Bandai_-_WonderSwan/3913706e173ec5f8c0cdeebd225b16f4dc3dd6c6/Named_Snaps/",
      "missing_cover_wswan.png", "icon_wswan.png", "wswan", NULL, {NULL}, 0 },
    { 25, "msx2_table", "db_msx2.lua", "MSX2", MF_ROMS_DIR "/Microsoft - MSX2",
      "Microsoft - MSX2",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/MSX2/Covers/",
      "https://raw.githubusercontent.com/libretro-thumbnails/Microsoft_-_MSX2/12d7e10728cc4c3314b8b14b5a9b1892a886d2ab/Named_Snaps/",
      "missing_cover_msx2.png", "icon_msx2.png", "msx2", NULL, {NULL}, 0 },
    { 26, "msx1_table", "db_msx1.lua", "MSX", MF_ROMS_DIR "/Microsoft - MSX",
      "Microsoft - MSX",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/MSX/Covers/",
      "https://raw.githubusercontent.com/libretro-thumbnails/Microsoft_-_MSX/ed54675a51597fd5bf66a45318a273f330b7662f/Named_Snaps/",
      "missing_cover_msx1.png", "icon_msx1.png", "msx1", NULL, {NULL}, 0 },
    { 27, "zxs_table", "db_zxs.lua", "ZX_Spectrum", MF_ROMS_DIR "/Sinclair - ZX Spectrum",
      "Sinclair - ZX Spectrum",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/ZXS/Covers/",
      "https://raw.githubusercontent.com/libretro-thumbnails/Sinclair_-_ZX_Spectrum/d23c953dc9853983fb2fce2b8e96a1ccc08b70e8/Named_Snaps/",
      "missing_cover_zxs.png", "icon_zxs.png", NULL, NULL, {NULL}, 0 },
    { 28, "atari_7800_table", "db_atari_7800.lua", "Atari_7800", MF_ROMS_DIR "/Atari - 7800",
      "Atari - 7800",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/ATARI_7800/Covers/",
      "https://raw.githubusercontent.com/libretro-thumbnails/Atari_-_7800/eff4d49a71a62764dd66d414b1bf7a843f85f7ae/Named_Snaps/",
      "missing_cover_atari_7800.png", "icon_atari_7800.png", "atari_7800", NULL, {NULL}, 0 },
    { 29, "atari_5200_table", "db_atari_5200.lua", "Atari_5200", MF_ROMS_DIR "/Atari - 5200",
      "Atari - 5200",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/ATARI_5200/Covers/",
      "https://raw.githubusercontent.com/libretro-thumbnails/Atari_-_5200/793489381646954046dd1767a1af0fa4f6b86c24/Named_Snaps/",
      "missing_cover_atari_5200.png", "icon_atari_5200.png", "atari_5200", NULL, {NULL}, 0 },
    { 30, "atari_2600_table", "db_atari_2600.lua", "Atari_2600", MF_ROMS_DIR "/Atari - 2600",
      "Atari - 2600",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/ATARI_2600/Covers/",
      "https://raw.githubusercontent.com/libretro-thumbnails/Atari_-_2600/ea2ba38f9bace8e85539d12e2f65e31c797c6585/Named_Snaps/",
      "missing_cover_atari_2600.png", "icon_atari_2600.png", "atari_2600", NULL, {NULL}, 0 },
    { 31, "atari_lynx_table", "db_atari_lynx.lua", "Atari_Lynx", MF_ROMS_DIR "/Atari - Lynx",
      "Atari - Lynx",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/ATARI_LYNX/Covers/",
      "https://raw.githubusercontent.com/libretro-thumbnails/Atari_-_Lynx/91278444136e9c19f89331421ffe84cce6f82fb9/Named_Snaps/",
      "missing_cover_atari_lynx.png", "icon_atari_lynx.png", "atari_lynx", NULL, {NULL}, 0 },
    { 32, "colecovision_table", "db_colecovision.lua", "ColecoVision", MF_ROMS_DIR "/Coleco - ColecoVision",
      "Coleco - ColecoVision",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/COLECOVISION/Covers/",
      "https://raw.githubusercontent.com/libretro-thumbnails/Coleco_-_ColecoVision/332c63436431ea5fceedf50b94447bb6e7a8e1f5/Named_Snaps/",
      "missing_cover_colecovision.png", "icon_colecovision.png", "colecovision", NULL, {NULL}, 0 },
    { 33, "vectrex_table", "db_vectrex.lua", "Vectrex", MF_ROMS_DIR "/GCE - Vectrex",
      "GCE - Vectrex",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/VECTREX/Covers/",
      "https://raw.githubusercontent.com/libretro-thumbnails/GCE_-_Vectrex/ed03e5d1214399d2f4429109874b2ad3d8a18709/Named_Snaps/",
      "missing_cover_vectrex.png", "icon_vectrex.png", "vectrex", NULL, {NULL}, 0 },
    { 34, "fba_table", "db_fba.lua", "FBA_2012", MF_ROMS_DIR "/FBA 2012",
      "FBA 2012",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/MAME/Covers/",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/MAME/Named_Snaps/",
      "missing_cover_fba.png", "icon_fba.png", NULL, "fba_2012.db", {NULL}, 0 },
    { 35, "mame_2003_plus_table", "db_mame_2003_plus.lua", "MAME_2003Plus", MF_ROMS_DIR "/MAME 2003 Plus",
      "MAME 2003 Plus",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/MAME/Covers/",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/MAME/Named_Snaps/",
      "missing_cover_mame.png", "icon_mame.png", NULL, "mame_2003_plus.db", {NULL}, 0 },
    { 36, "mame_2000_table", "db_mame_2000.lua", "MAME_2000", MF_ROMS_DIR "/MAME 2000",
      "MAME 2000",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/MAME/Covers/",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/MAME/Named_Snaps/",
      "missing_cover_mame.png", "icon_mame.png", NULL, "mame_2000.db", {NULL}, 0 },
    { 37, "neogeo_table", "db_neogeo.lua", "Neo_Geo", MF_ROMS_DIR "/SNK - Neo Geo - FBA 2012",
      "SNK - Neo Geo - FBA 2012",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/NEOGEO/Covers/",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/NEOGEO/Named_Snaps/",
      "missing_cover_neogeo.png", "icon_neogeo.png", NULL, "neogeo.db", {NULL}, 0 },
    { 38, "ngpc_table", "db_ngpc.lua", "Neo_Geo_Pocket_Color", MF_ROMS_DIR "/SNK - Neo Geo Pocket Color",
      "SNK - Neo Geo Pocket Color",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/NEOGEO_PC/Covers/",
      "https://raw.githubusercontent.com/libretro-thumbnails/SNK_-_Neo_Geo_Pocket_Color/f940bd5da36105397897c093dda77ef06d51cbcf/Named_Snaps/",
      "missing_cover_ngpc.png", "icon_ngpc.png", "ngpc", NULL, {NULL}, 0 },
    { 39, "psm_table", "db_psm.lua", NULL, NULL,
      "Sony - PlayStation Mobile", "", "",
      "missing_cover_psm.png", "missing_cover_psm.png", NULL, NULL, {NULL}, 0 },
    { 40, "scummvm_table", "db_scummvm.lua", NULL, NULL,
      "ScummVM",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/SCUMMVM/Covers/",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/SCUMMVM/Named_Snaps/",
      "missing_cover_scummvm.png", "icon_scummvm.png", NULL, "scummvm_2026_03.db", {NULL}, 0 },
    { 41, "pico8_table", "db_pico8.lua", "Pico8", MF_ROMS_DIR "/Lexaloffle Games - Pico-8",
      "Lexaloffle Games - Pico-8", "", "",
      "missing_cover_pico8.png", "icon_pico8.png", NULL, NULL, {".png", NULL}, 1 },
    { 42, "sysapps_table", "db_sysapps.lua", NULL, NULL,
      "System apps", "", "",
      "icon_psv.png", "icon_psv.png", NULL, NULL, {NULL}, 0 },
    { 43, "nds_table", "db_nds.lua", "Nintendo_DS", "ux0:/data/dsvita",
      "Nintendo - Nintendo DS",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/NDS/Covers/",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/NDS/Named_Snaps/",
      "missing_cover_nds.png", "icon_nds.png", NULL, NULL, {".nds", NULL}, 0 },
    { 44, "atari_st_table", "db_atari_st.lua", "Atari_ST", MF_ROMS_DIR "/Atari - ST",
      "Atari - ST",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/ATARI_ST/Covers/",
      "https://raw.githubusercontent.com/libretro-thumbnails/Atari_-_ST/b1ca9b99122b10662c0483d83130526d96fcb557/Named_Snaps/",
      "missing_cover_atari_st.png", "icon_atari_st.png", NULL, NULL, {NULL}, 0 },
    { 45, "dos_table", "db_dos.lua", "DOS", MF_ROMS_DIR "/DOS",
      "DOS",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/DOS/Covers/",
      "https://raw.githubusercontent.com/libretro-thumbnails/DOS/ff04cf498ae5b9ee503747de77ca9c652ad3ad4d/Named_Snaps/",
      "missing_cover_dos.png", "icon_dos.png", NULL, NULL, {".zip", NULL}, 0 },
    { 46, "easyrpg_table", "db_easyrpg.lua", "EasyRPG", MF_ROMS_DIR "/EasyRPG",
      "EasyRPG",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/RPG_MAKER/Covers/",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/RPG_MAKER/Named_Snaps/",
      "missing_cover_easyrpg.png", "icon_easyrpg.png", NULL, NULL, {NULL}, 0 },
    { 47, "n3ds_table", "db_n3ds.lua", "Nintendo_3DS", "ux0:/data/azahar/roms",
      "Nintendo - Nintendo 3DS",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/3DS/Covers/",
      "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/Covers/Retro/3DS/Named_Snaps/",
      "missing_cover_3ds.png", "icon_3ds.png", NULL, NULL, {NULL}, 0 },
};
static const CategoryDef s_cat_defs[MF_MAX_CAT_DEFS] = {
    {  0, "All",                         LK_All,                         -1 },
    {  1, "PS_Vita",                     LK_PS_Vita,                      1 },
    {  2, "Homebrews",                   LK_Homebrews,                    0 },
    {  3, "PSP",                         LK_PSP,                          2 },
    {  4, "PlayStation",                 LK_PlayStation,                  3 },
    {  5, "Playstation_Mobile",          LK_Playstation_Mobile,          39 },
    {  6, "Nintendo_64",                 LK_Nintendo_64,                  5 },
    {  7, "Super_Nintendo",              LK_Super_Nintendo,               6 },
    {  8, "Nintendo_Entertainment_System", LK_Nintendo_Entertainment_System, 7 },
    {  9, "Nintendo_3DS",                LK_Nintendo_3DS,                47 },
    { 10, "Nintendo_DS",                 LK_Nintendo_DS,                 43 },
    { 11, "Game_Boy_Advance",            LK_Game_Boy_Advance,             8 },
    { 12, "Game_Boy_Color",              LK_Game_Boy_Color,               9 },
    { 13, "Game_Boy",                    LK_Game_Boy,                    10 },
    { 14, "Sega_Dreamcast",              LK_Sega_Dreamcast,              11 },
    { 15, "Sega_CD",                     LK_Sega_CD,                     12 },
    { 16, "Sega_32X",                    LK_Sega_32X,                    13 },
    { 17, "Sega_Mega_Drive",             LK_Sega_Mega_Drive,             14 },
    { 18, "Sega_Master_System",          LK_Sega_Master_System,          15 },
    { 19, "Sega_Game_Gear",              LK_Sega_Game_Gear,              16 },
    { 20, "TurboGrafx_16",               LK_TurboGrafx_16,               17 },
    { 21, "TurboGrafx_CD",               LK_TurboGrafx_CD,               18 },
    { 22, "PC_Engine",                   LK_PC_Engine,                   19 },
    { 23, "PC_Engine_CD",                LK_PC_Engine_CD,                20 },
    { 24, "Amiga",                       LK_Amiga,                       21 },
    { 25, "ScummVM",                     LK_ScummVM,                     40 },
    { 26, "EasyRPG",                     LK_EasyRPG,                     46 },
    { 27, "MS_DOS",                      LK_MS_DOS,                      45 },
    { 28, "Commodore_64",                LK_Commodore_64,                22 },
    { 29, "WonderSwan_Color",            LK_WonderSwan_Color,            23 },
    { 30, "WonderSwan",                  LK_WonderSwan,                  24 },
    { 31, "PICO8",                       LK_PICO8,                       41 },
    { 32, "MSX2",                        LK_MSX2,                        25 },
    { 33, "MSX",                         LK_MSX,                         26 },
    { 34, "ZX_Spectrum",                 LK_ZX_Spectrum,                 27 },
    { 35, "Atari_ST",                    LK_Atari_ST,                    44 },
    { 36, "Atari_7800",                  LK_Atari_7800,                  28 },
    { 37, "Atari_5200",                  LK_Atari_5200,                  29 },
    { 38, "Atari_2600",                  LK_Atari_2600,                  30 },
    { 39, "Atari_Lynx",                  LK_Atari_Lynx,                  31 },
    { 40, "ColecoVision",                LK_ColecoVision,                32 },
    { 41, "Vectrex",                     LK_Vectrex,                     33 },
    { 42, "FBA_2012",                    LK_FBA_2012,                    34 },
    { 43, "MAME_2003Plus",               LK_MAME_2003Plus,               35 },
    { 44, "MAME_2000",                   LK_MAME_2000,                   36 },
    { 45, "Neo_Geo",                     LK_Neo_Geo,                     37 },
    { 46, "Neo_Geo_Pocket_Color",        LK_Neo_Geo_Pocket_Color,        38 },
    { 47, "System_Apps",                 LK_System_Apps,                 42 },
    { 48, "Favorites",                   LK_Favorites,                   -1 },
    { 49, "Recently_Played",             LK_Recently_Played,             -1 },
};
typedef struct {
    char key[64];
    char path[1024];
} RomDirOverride;
#define MF_MAX_ROM_DIR_SLOTS (MF_MAX_SYSTEM_DEFS + 8)
static RomDirOverride s_rom_dirs[MF_MAX_ROM_DIR_SLOTS];
static int s_rom_dir_count = 0;
void systems_init(void) {
    sys_reset_rom_dirs();
    sys_load_rom_dirs();
}
const SystemDef *sys_def_by_apptype(int app_type) {
    for (int i = 0; i < MF_MAX_SYSTEM_DEFS; i++) {
        if (s_sys_defs[i].app_type == app_type) return &s_sys_defs[i];
    }
    return NULL;
}
int sys_def_count(void) {
    return MF_MAX_SYSTEM_DEFS;
}
const SystemDef *sys_def_at(int index) {
    if (index < 0 || index >= MF_MAX_SYSTEM_DEFS) return NULL;
    return &s_sys_defs[index];
}
void sys_reset_rom_dirs(void) {
    s_rom_dir_count = 0;
    for (int i = 0; i < MF_MAX_SYSTEM_DEFS; i++) {
        if (s_sys_defs[i].rom_dir_key && s_sys_defs[i].default_rom_dir) {
            snprintf(s_rom_dirs[s_rom_dir_count].key, 64, "%s", s_sys_defs[i].rom_dir_key);
            snprintf(s_rom_dirs[s_rom_dir_count].path, sizeof(s_rom_dirs[0].path), "%s", s_sys_defs[i].default_rom_dir);
            s_rom_dir_count++;
        }
    }
}
const char *sys_get_rom_dir(const char *rom_dir_key) {
    if (!rom_dir_key) return NULL;
    for (int i = 0; i < s_rom_dir_count; i++) {
        if (strcmp(s_rom_dirs[i].key, rom_dir_key) == 0) {
            return s_rom_dirs[i].path;
        }
    }
    return NULL;
}
void sys_set_rom_dir(const char *rom_dir_key, const char *path) {
    if (!rom_dir_key || !path) return;
    for (int i = 0; i < s_rom_dir_count; i++) {
        if (strcmp(s_rom_dirs[i].key, rom_dir_key) == 0) {
            snprintf(s_rom_dirs[i].path, sizeof(s_rom_dirs[0].path), "%s", path);
            return;
        }
    }
    if (s_rom_dir_count < MF_MAX_ROM_DIR_SLOTS) {
        snprintf(s_rom_dirs[s_rom_dir_count].key, 64, "%s", rom_dir_key);
        snprintf(s_rom_dirs[s_rom_dir_count].path, sizeof(s_rom_dirs[0].path), "%s", path);
        s_rom_dir_count++;
    }
}
static void trim_rom_dir_slashes(char *p) {
    if (!p) return;
    size_t len = strlen(p);
    while (len > 0 && (p[len - 1] == ' ' || p[len - 1] == '\t' || p[len - 1] == '\r' || p[len - 1] == '\n')) {
        p[--len] = '\0';
    }
    while (len > 0 && p[len - 1] == '/') {
        if (len >= 2 && p[len - 2] == ':') break;
        p[--len] = '\0';
    }
}
static void join_rom_dirs(const char dirs[][512], int count, char *out, size_t out_sz) {
    if (!out || out_sz == 0) return;
    out[0] = '\0';
    size_t pos = 0;
    for (int i = 0; i < count; i++) {
        if (!dirs[i][0]) continue;
        int n = snprintf(out + pos, out_sz - pos, "%s%s", pos > 0 ? ";" : "", dirs[i]);
        if (n <= 0 || (size_t)n >= out_sz - pos) break;
        pos += (size_t)n;
    }
}
int sys_get_rom_dirs_list(const char *rom_dir_key, char out_dirs[][512], int max_dirs) {
    if (!rom_dir_key || !out_dirs || max_dirs <= 0) return 0;
    const char *raw = sys_get_rom_dir(rom_dir_key);
    if (!raw || !raw[0]) return 0;
    int cnt = 0;
    const char *p = raw;
    while (*p && cnt < max_dirs) {
        const char *semi = strchr(p, ';');
        size_t len = semi ? (size_t)(semi - p) : strlen(p);
        while (len > 0 && (*p == ' ' || *p == '\t')) { p++; len--; }
        if (len > 0) {
            char tmp[512];
            if (len >= sizeof(tmp)) len = sizeof(tmp) - 1;
            memcpy(tmp, p, len);
            tmp[len] = '\0';
            trim_rom_dir_slashes(tmp);
            if (tmp[0]) {
                bool dup = false;
                for (int k = 0; k < cnt; k++) {
                    if (strcasecmp(out_dirs[k], tmp) == 0) { dup = true; break; }
                }
                if (!dup) {
                    snprintf(out_dirs[cnt], 512, "%s", tmp);
                    cnt++;
                }
            }
        }
        if (!semi) break;
        p = semi + 1;
    }
    return cnt;
}
bool sys_add_rom_dir(const char *rom_dir_key, const char *path) {
    if (!rom_dir_key || !path || !path[0]) return false;
    char norm[512];
    snprintf(norm, sizeof(norm), "%s", path);
    trim_rom_dir_slashes(norm);
    if (!norm[0]) return false;
    char dirs[MF_MAX_DIRS_PER_SYS][512];
    int cnt = sys_get_rom_dirs_list(rom_dir_key, dirs, MF_MAX_DIRS_PER_SYS);
    for (int i = 0; i < cnt; i++) {
        if (strcasecmp(dirs[i], norm) == 0) return false;
    }
    if (cnt >= MF_MAX_DIRS_PER_SYS) return false;
    snprintf(dirs[cnt], 512, "%s", norm);
    cnt++;
    char joined[1024];
    join_rom_dirs(dirs, cnt, joined, sizeof(joined));
    sys_set_rom_dir(rom_dir_key, joined);
    return true;
}
bool sys_replace_rom_dir_at(const char *rom_dir_key, int idx, const char *new_path) {
    if (!rom_dir_key || !new_path || !new_path[0]) return false;
    char norm[512];
    snprintf(norm, sizeof(norm), "%s", new_path);
    trim_rom_dir_slashes(norm);
    if (!norm[0]) return false;
    char dirs[MF_MAX_DIRS_PER_SYS][512];
    int cnt = sys_get_rom_dirs_list(rom_dir_key, dirs, MF_MAX_DIRS_PER_SYS);
    if (idx < 0 || idx >= cnt) return false;
    int dup_idx = -1;
    for (int i = 0; i < cnt; i++) {
        if (i != idx && strcasecmp(dirs[i], norm) == 0) { dup_idx = i; break; }
    }
    if (dup_idx >= 0) {
        for (int i = idx; i + 1 < cnt; i++) memcpy(dirs[i], dirs[i + 1], 512);
        cnt--;
    } else {
        snprintf(dirs[idx], 512, "%s", norm);
    }
    char joined[1024];
    join_rom_dirs(dirs, cnt, joined, sizeof(joined));
    sys_set_rom_dir(rom_dir_key, joined);
    return true;
}
bool sys_remove_rom_dir_at(const char *rom_dir_key, int idx, char *removed_out, size_t removed_sz) {
    if (removed_out && removed_sz > 0) removed_out[0] = '\0';
    if (!rom_dir_key) return false;
    char dirs[MF_MAX_DIRS_PER_SYS][512];
    int cnt = sys_get_rom_dirs_list(rom_dir_key, dirs, MF_MAX_DIRS_PER_SYS);
    if (idx < 0 || idx >= cnt) return false;
    if (removed_out && removed_sz > 0) snprintf(removed_out, removed_sz, "%s", dirs[idx]);
    for (int i = idx; i + 1 < cnt; i++) memcpy(dirs[i], dirs[i + 1], 512);
    cnt--;
    char joined[1024];
    join_rom_dirs(dirs, cnt, joined, sizeof(joined));
    sys_set_rom_dir(rom_dir_key, joined);
    return true;
}
void sys_load_rom_dirs(void) {
    size_t sz = 0;
    char *txt = (char *)sys_read_file_all(MF_DATA_DIR "/rom_directories.lua", &sz);
    if (!txt) return;
    char *p = txt;
    while (*p) {
        char *eol = strchr(p, '\n');
        if (eol) *eol = '\0';
        char *kstart = strstr(p, "[\"");
        if (kstart) {
            kstart += 2;
            char *kend = strstr(kstart, "\"]");
            if (kend) {
                *kend = '\0';
                char *eq = strchr(kend + 2, '=');
                if (eq) {
                    char *vstart = strchr(eq, '"');
                    if (vstart) {
                        vstart++;
                        char *vend = strrchr(vstart, '"');
                        if (vend) {
                            *vend = '\0';
                            sys_set_rom_dir(kstart, vstart);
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
void sys_save_rom_dirs(void) {
    FILE *fp = fopen(MF_DATA_DIR "/rom_directories.lua", "w");
    if (!fp) return;
    fprintf(fp, "return\n{\n");
    for (int i = 0; i < s_rom_dir_count; i++) {
        fprintf(fp, "\t[\"%s\"] = \"%s\",\n", s_rom_dirs[i].key, s_rom_dirs[i].path);
    }
    fprintf(fp, "}\n");
    fclose(fp);
}
const CategoryDef *cat_def_by_showcat(int showcat) {
    for (int i = 0; i < MF_MAX_CAT_DEFS; i++) {
        if (s_cat_defs[i].showcat == showcat) return &s_cat_defs[i];
    }
    return NULL;
}
int apptype_to_showcat(int app_type) {
    for (int i = 0; i < MF_MAX_CAT_DEFS; i++) {
        if (s_cat_defs[i].app_type == app_type) return s_cat_defs[i].showcat;
    }
    return 1;
}
const char *cat_get_label(int showcat) {
    if (showcat == MF_CAT_HIDDEN) return "Hidden Games";
    if (showcat >= 51) {
        int cidx = showcat - 51;
        if (cidx >= 0 && cidx < g_app.collection_count) {
            return g_app.collections[cidx].display_name;
        }
    }
    const CategoryDef *d = cat_def_by_showcat(showcat);
    if (d) {
        const char *lbl = lang_get(d->label_key);
        if (lbl && lbl[0]) return lbl;
        return d->key;
    }
    return lang_get(LK_PS_Vita);
}
