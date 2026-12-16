#include "port_game.h"

const char *const port_game_pseudo_dlls[] = { "xinput9_1_0.dll" };
const size_t port_game_pseudo_dll_count =
    sizeof port_game_pseudo_dlls / sizeof port_game_pseudo_dlls[0];
const port_dll_alias port_game_dll_aliases[] = { { NULL, NULL } };
const size_t port_game_dll_alias_count = 0;
const port_reg_value port_game_registry[] = { { 0 } };
const size_t port_game_registry_count = 0;
const char *const port_game_registry_keys[] = { NULL };
const size_t port_game_registry_key_count = 0;
const port_text port_game_texts[] = { { 0 } };
const size_t port_game_text_count = 0;

const uint64_t d3d_shipped_pairs[][3] = { { 0, 0, 0 } };
const uint32_t d3d_shipped_pair_count = 0;

void port_game_frame(void) {}

int port_game_state(void)
{
    return PORT_STATE_UNKNOWN;
}

int port_game_hidden_file(const char *leaf)
{
    (void)leaf;
    return 0;
}
