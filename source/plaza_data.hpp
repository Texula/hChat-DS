#ifndef HCHAT_PLAZA_DATA_HPP
#define HCHAT_PLAZA_DATA_HPP

#include <nds.h>

static const int PLAZA_TILE_W = 64;
static const int PLAZA_TILE_H = 48;
static const int PLAZA_MAP_W  = 512;
static const int PLAZA_MAP_H  = 384;
static const u32 PLAZA_TILES_LEN = 8960;

extern const u8  PLAZA_TILES[8960];
extern const u16 PLAZA_MAP[4096];
extern const u16 PLAZA_PALS[4][16];
extern const u8  PLAZA_COLLISION[3072];

extern const u8  SPR_PLAYER_M_FRAMES[12][512];
extern const u16 SPR_PLAYER_M_PAL[16];
extern const u8  SPR_PLAYER_F_FRAMES[12][512];
extern const u16 SPR_PLAYER_F_PAL[16];

extern const u8  SPR_NPC_FRAMES[5][512];
extern const u16 SPR_NPC_PALS[5][16];

#endif
