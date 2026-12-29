#ifndef HCHAT_WORLD_HPP
#define HCHAT_WORLD_HPP

#include <nds.h>

void world_init();
void world_enter(int bg2Id);
void world_exit();
bool world_is_active();

void world_clear_players();
void world_set_self(int x10, int z10);
void world_upsert_player(const char* user, int x10, int z10, u32 rgb24);
void world_move_player(const char* user, int x10, int z10);
void world_remove_player(const char* user);

void world_update(u32 keysDownMask, u32 keysHeldMask, int bg2Id, PrintConsole* topCon);

#endif
