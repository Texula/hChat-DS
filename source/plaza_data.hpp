#ifndef HCHAT_PLAZA_DATA_HPP
#define HCHAT_PLAZA_DATA_HPP

#include <nds.h>

enum PlazaPropId {
    PROP_TREE = 0,
    PROP_FOUNTAIN = 1,
    PROP_PC = 2,
    PROP_MART = 3,
    PROP_ROCK = 4,
    PROP_LAMP = 5,
    PROP_HOUSE_GREEN = 6,
    PROP_HOUSE_BLUE = 7,
    PROP_COUNT = 8
};

enum PlazaTerrainTexId {
    TEX_GRASS = 0,
    TEX_FLOWER = 1,
    TEX_FLAGSTONE = 2,
    TEX_BRICK = 3,
    TEX_CURB = 4,
    TEX_WATER = 5,
    TEX_BRIDGE = 6,
    TEX_TERRAIN_COUNT = 7
};

struct PlazaTexDef {
    u32 offset;
    u32 size;
    u16 w, h;
    u8 fmt;
    u8 c0;
};

struct PlazaPalDef {
    u32 offset;
    u16 count;
};

struct PlazaDlDef {
    u32 offset;
    u32 wordCount;
};

struct PlazaDrawCmd {
    u16 texId;
    u16 palId;
    u8 wrapBits;
    u8 translucent;
    u32 diffAmb;
    u32 specEmi;
    u32 polyAttr;
    u16 dlId;
};

struct PlazaModelDef {
    s32 scaleF32;
    u16 firstDraw;
    u16 drawCount;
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

extern const u8              PLAZA_PROP_TEX_BLOB[16720];
extern const PlazaTexDef     PLAZA_PROP_TEXS[14];
extern const u16             PLAZA_PROP_PAL_BLOB[216];
extern const PlazaPalDef     PLAZA_PROP_PALS[14];
extern const u32             PLAZA_DL_BLOB[4727];
extern const PlazaDlDef      PLAZA_DLS[23];
extern const PlazaDrawCmd    PLAZA_DRAWS[23];
extern const PlazaModelDef   PLAZA_MODELS[PROP_COUNT];

extern const u8              PLAZA_TER_TEX_BLOB[5440];
extern const u16             PLAZA_TER_PAL_BLOB[84];
extern const PlazaTerrainDef PLAZA_TERRAINS[TEX_TERRAIN_COUNT];

extern const u8  SPR_PLAYER_M_FRAMES[12][512];
extern const u16 SPR_PLAYER_M_PAL[16];
extern const u8  SPR_PLAYER_F_FRAMES[12][512];
extern const u16 SPR_PLAYER_F_PAL[16];
extern const u8  SPR_NPC_FRAMES[5][512];
extern const u16 SPR_NPC_PALS[5][16];

#endif
