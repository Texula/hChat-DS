#ifndef HCHAT_PLAZA_DATA_HPP
#define HCHAT_PLAZA_DATA_HPP

#include <nds.h>

enum PlazaTerrainTexId {
    TEX_PLAZA_GROUND  = 0,
    TEX_AURORA_GROUND = 1,
    TEX_CAVE_GROUND   = 2,
    TEX_MEADOW_GROUND = 3,
    TEX_WATER_LAGOON  = 4,
    TEX_WATER_COVE    = 5,
    TEX_WATER_AURORA  = 6,
    TEX_PIER_WOOD     = 7,
    TEX_TERRAIN_COUNT = 8
};

enum PlazaLandmarkId {
    LM_FOUNTAIN = 0,
    LM_FOUNTAIN_FINIAL = 1,
    LM_BENCH = 2,
    LM_QUANTUM_BASE = 3,
    LM_QUANTUM_RING1 = 4,
    LM_QUANTUM_RING2 = 5,
    LM_QUANTUM_RING3 = 6,
    LM_QUANTUM_CORE = 7,
    LM_HOME_PORTAL = 8,
    LM_PORTAL_RING = 9,
    LM_SMITHY = 10,
    LM_SHOP_STALL = 11,
    LM_QUEST_BOARD = 12,
    LM_TRADE_POST = 13,
    LM_WATERFALL_CLIFF = 14,
    LM_GATE_RIFT = 15,
    LM_GATE_AURORA = 16,
    LM_GATE_BLOSSOM = 17,
    LM_TREE_PINE = 18,
    LM_TREE_BLOSSOM = 19,
    LM_LAMP = 20,
    LM_LILY_LOTUS = 21,
    LM_SHORE_ROCK = 22,
    LM_PIER_DETAILS = 23,
    LM_ARCTIC_PINE = 24,
    LM_AURORA_CRYSTAL_TEAL = 25,
    LM_AURORA_CRYSTAL_VIOLET = 26,
    LM_MOCHI_STALL = 27,
    LM_AURORA_DOCK_DETAILS = 28,
    LM_GATE_RETURN_PLAZA = 29,
    LM_CAVE_CRYSTAL_AMETHYST = 30,
    LM_CAVE_CRYSTAL_CYAN = 31,
    LM_CAVE_CRYSTAL_SAPPHIRE = 32,
    LM_CAVE_CRYSTAL_MAGENTA = 33,
    LM_CAVE_CRYSTAL_AMBER = 34,
    LM_CAVE_BOULDER = 35,
    LM_IRON_VEIN_READY = 36,
    LM_IRON_VEIN_DEPLETED = 37,
    LM_CAVE_WEST_GATE = 38,
    LM_CAVE_RETURN_GATE = 39,
    LM_CAVE_BOSS_ARCH = 40,
    LM_CAVE_DOCK_DETAILS = 41,
    LM_VAEL_STALL = 42,
    LM_FLORA_STALL = 43,
    LM_MEADOW_FLOWER_A = 44,
    LM_MEADOW_FLOWER_B = 45,
    LM_GATE_RETURN_MEADOW = 46,
    LM_GATE_MAPLEWOOD_SOUTH = 47,
    LM_COUNT = 48
};

struct PlazaTerrainDef {
    u32 texOffset;
    u32 texSize;
    u32 palOffset;
    u16 palCount;
    u16 w, h;
    u8 fmt;
    u8 c0;
};

struct PlazaPartDraw {
    u32 dlOffset;
    u16 dlWords;
    u16 rgb15;
    u8  unlit;
    u8  cullBack;
    u8  alpha;
    u8  pad;
};

struct PlazaLandmarkDef {
    u16 firstPart;
    u16 partCount;
};

static const int PLAZA_LAKE_SEGS = 24;

struct PlazaLakeContour {
    float cx, cz;
    float px[PLAZA_LAKE_SEGS];
    float pz[PLAZA_LAKE_SEGS];
};

extern const u8               PLAZA_TER_TEX_BLOB[264192];
extern const u16              PLAZA_TER_PAL_BLOB[1088];
extern const PlazaTerrainDef  PLAZA_TERRAINS[TEX_TERRAIN_COUNT];

extern const u32              PLAZA_LM_DL_BLOB[35921];
extern const PlazaPartDraw    PLAZA_LM_PARTS[136];
extern const PlazaLandmarkDef PLAZA_LANDMARKS[LM_COUNT];

extern const PlazaLakeContour PLAZA_LAKE_CONTOURS[4];

#endif
