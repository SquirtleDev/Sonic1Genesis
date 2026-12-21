/* RAM layout for Sonic 1 REV00, from the upstream title's game.toml
 * [ram_layout] / [widescreen] tables (addresses, not ROM data).
 * Replaces the recompiler-generated sonic_layout.c in the
 * interpreter-only build so CI needs no ROM. */
#ifdef SONIC_ENGINE_HEADERS
#include "game_layout.h"
const GameRamLayout g_game_layout = {
    .game_mode_addr = 0x00FFF600u,
    .vint_runcount_addr = 0x00FFFE0Cu,
    .vint_routine_addr = 0x00FFF62Au,
    .plc_pending_addr = 0x00FFF6F8u,
    .initial_ssp = 0x00FFFE00u,
    .vbla_stack = 0x00FFD000u,
    .intr_stack = 0x00FFD000u,
    .player_object_addr = 0x00FFD000u,
    .level_modes = {0x08u, 0x0Cu},
    .level_mode_count = 2,
    .ws_capable = 1,
    .ws_extra_ram_addr = 0u,
    .ws_max_extra_cells = 8,
    .ws_eligible_modes = {0x08u, 0x0Cu},
    .ws_eligible_mode_count = 2,
    .ws_level_started_addr = 0u,
    .ws_two_player_addr = 0u,
    .ws_redraw_flag_addr = 0u,
};
#else
/* Standalone CI syntax check only. */
const unsigned sonic_layout_stub_present = 1;
#endif
