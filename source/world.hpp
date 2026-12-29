#ifndef HCHAT_WORLD_HPP
#define HCHAT_WORLD_HPP

#include <nds.h>
#include "avatar_data.hpp"

void world_init();
void world_enter(int bg2Id);
void world_exit();
bool world_is_active();

void world_clear_players();
void world_set_self(int x100, int z100);
void world_upsert_player(const char* user, int x100, int z100, u32 rgb24);
void world_move_player(const char* user, int x100, int z100);
void world_remove_player(const char* user);
void world_set_avatar(const char* targetUser, const AvatarConfig& cfg);

void world_update(u32 keysDownMask, u32 keysHeldMask, int bg2Id, PrintConsole* topCon);
void world_render_3d();

#endif
