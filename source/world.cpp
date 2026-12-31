#include "world.hpp"
#include "avatar_data.hpp"
#include "plaza_data.hpp"
#include "net.hpp"
#include "sdui.hpp"
#include "sfx.hpp"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const float M2U = 1.35f; // hreniuc.net meters -> DS 3D units
static const int NUM_NPCS = 5;
static const int MAX_REMOTES = 12;
static const int MAX_CHARS = 1 + NUM_NPCS + MAX_REMOTES; // 0=self, 1..5=NPCs, 6..17=remotes

// Miniature 3D avatar scale (total height ~1.62 3D units on DS)
static const float AV_SCALE = 0.74f;
static const float AV_HEAD_CHIBI = 1.18f;

// Platinum-inspired telephoto perspective camera (~56 deg pitch)
static const float CAM_EYE_Y = 27.5f;
static const float CAM_EYE_DZ = 18.6f;
static const float CAM_TGT_Y = 0.45f;
static const float CAM_FOVY_DEG = 16.2f;
static const float CAM_ASPECT = 256.0f / 192.0f;

struct PlazaNpcDef {
    const char* name;
    float x, z;
    u8 color;
    const char* dialogue;
    s16 defaultYaw;
    AvatarConfig avatar;
};

static const PlazaNpcDef PLAZA_NPCS[NUM_NPCS] = {
    {
        "Barnaby",  9.5f, -5.8f, 3, "Barnaby: Shop open!", -3200,
        { 0xf3d5b5, 0x4a3222, 0x2563eb, 0xfacc15,
          AV_HAIR_MALE_POMPADOUR, AV_EYE_HAPPY, AV_MOUTH_GRIN, AV_BROW_SOFT, AV_CHEEK_BLUSH,
          AV_HAT_TOPHAT, AV_GLASS_NONE, AV_BEARD_MUSTACHE, AV_EAR_NONE, 102, 108 }
    },
    {
        "Lyra",    -9.5f,  5.8f, 5, "Lyra: Daily quests!", 5200,
        { 0xffe0bd, 0x7e22ce, 0xa855f7, 0xc084fc,
          AV_HAIR_LONG_FLOW, AV_EYE_SPARKLE, AV_MOUTH_SMILE, AV_BROW_ARCHED, AV_CHEEK_BLUSH,
          AV_HAT_CROWN, AV_GLASS_STAR_SHADES, AV_BEARD_NONE, AV_EAR_STAR_DROPS, 100, 94 }
    },
    {
        "Orin",     9.5f,  5.8f, 6, "Orin: Fish Market & Contest!", -5200,
        { 0xe6be98, 0x2b2420, 0x0f766e, 0x2dd4bf,
          AV_HAIR_MALE_CURTAINS, AV_EYE_CLASSIC, AV_MOUTH_SMIRK, AV_BROW_THICK, AV_CHEEK_NONE,
          AV_HAT_NONE, AV_GLASS_ROUND_GLASSES, AV_BEARD_GOATEE, AV_EAR_GOLD_HOOPS, 105, 102 }
    },
    {
        "Pip",      3.8f,  3.4f, 4, "Pip: Plaza Leaderboards!", -2200,
        { 0xf7e1c8, 0xd97706, 0x0284c7, 0x38bdf8,
          AV_HAIR_MALE_FLUFFY, AV_EYE_ANIME, AV_MOUTH_CAT, AV_BROW_SOFT, AV_CHEEK_FRECKLES,
          AV_HAT_CAP, AV_GLASS_NONE, AV_BEARD_NONE, AV_EAR_NONE, 92, 94 }
    },
    {
        "Garrick", -9.4f,  2.8f, 3, "Garrick: Plaza Forge!", 8192,
        { 0xe2b894, 0x2b2420, 0x451a03, 0xfb923c,
          AV_HAIR_BUZZ_CUT, AV_EYE_DETERMINED, AV_MOUTH_SMIRK, AV_BROW_THICK, AV_CHEEK_NONE,
          AV_HAT_NONE, AV_GLASS_NONE, AV_BEARD_FULL_BEARD, AV_EAR_NONE, 106, 114 }
    },
};

struct LandmarkInstance {
    u8 lmId;
    float xm, zm; // hreniuc.net meters
    float y;      // world meters vertical offset
    s16 rotY;     // 15-bit DS angle (32768 = 2*PI)
    float scale;  // multiplier on meters (landmarks compiled at inv_scale = 1/4, so 4 * M2U = 5.4)
};

// Exact Hreniuc Plaza landmark placements matching public/chat/world.js addGrandLobbyBackdrop()
static const LandmarkInstance PLAZA_LM_INSTS[] = {
    // Central Fountain (0, 0) + 4 Central Benches + 2 Lakeside Benches
    { LM_FOUNTAIN,         0.00f,   0.00f,  0.00f,      0, 1.00f },
    { LM_BENCH,            2.51f,   2.51f,  0.00f,   4096, 1.00f }, // +PI/4  -> rotY +PI/4
    { LM_BENCH,           -2.51f,   2.51f,  0.00f,  -4096, 1.00f }, // +3PI/4 -> rotY -PI/4
    { LM_BENCH,           -2.51f,  -2.51f,  0.00f, -12288, 1.00f }, // +5PI/4 -> rotY -3PI/4
    { LM_BENCH,            2.51f,  -2.51f,  0.00f,  12288, 1.00f }, // +7PI/4 -> rotY +3PI/4
    { LM_BENCH,           -6.75f,  -7.05f,  0.00f,  -4068, 1.00f }, // NW Lagoon bench (rotY -0.78)
    { LM_BENCH,            7.55f,   1.50f,  0.00f,   8192, 1.00f }, // East Cove bench (rotY +PI/2)

    // Quantum Engine (4.8, -6.2)
    { LM_QUANTUM_BASE,     4.80f,  -6.20f,  0.00f,      0, 1.00f },

    // North Home Room Portal (0, -8.8)
    { LM_HOME_PORTAL,      0.00f,  -8.80f,  0.00f,      0, 1.00f },

    // West Garrick's Blacksmith Workshop & Forge (-11.0, 2.8)
    { LM_SMITHY,         -11.00f,   2.80f,  0.00f,      0, 1.00f },

    // NE Barnaby's Market Stall (10.8, -7.2, rotY = -0.58)
    { LM_SHOP_STALL,      10.80f,  -7.20f,  0.00f,  -3025, 1.00f },

    // SW Lyra's Quest Notice Board (-10.8, 6.8, rotY = +0.65)
    { LM_QUEST_BOARD,    -10.80f,   6.80f,  0.00f,   3390, 1.00f },

    // SE Orin's Trade Post (10.8, 6.8, rotY = -0.68)
    { LM_TRADE_POST,      10.80f,   6.80f,  0.00f,  -3546, 1.00f },

    // East Crystal Waterfall Cliff (12.55, 1.5)
    { LM_WATERFALL_CLIFF, 12.55f,   1.50f,  0.00f,      0, 1.00f },

    // Three Mystic Fog Trails (East Rift, West Aurora, South Blossom)
    { LM_GATE_RIFT,       13.55f,  -2.20f,  0.00f,  -8192, 1.00f },
    { LM_GATE_AURORA,    -13.45f,  -2.85f,  0.00f,   8192, 1.00f },
    { LM_GATE_BLOSSOM,     0.00f,   9.25f,  0.00f,      0, 1.00f },

    // 12 Twilight Pine & Blossom Trees (exact treeCoords from world.js)
    { LM_TREE_PINE,      -13.40f,  -9.20f,  0.00f,      0, 1.05f },
    { LM_TREE_BLOSSOM,    -8.80f,  -9.50f,  0.00f,   2048, 1.12f },
    { LM_TREE_PINE,       -4.60f,  -9.50f,  0.00f,      0, 0.92f },
    { LM_TREE_PINE,        4.60f,  -9.50f,  0.00f,      0, 0.96f },
    { LM_TREE_BLOSSOM,     8.80f,  -9.50f,  0.00f,  -2048, 1.10f },
    { LM_TREE_PINE,       13.40f,  -9.20f,  0.00f,      0, 1.02f },
    { LM_TREE_BLOSSOM,   -13.70f,  -5.60f,  0.00f,   4096, 0.96f },
    { LM_TREE_PINE,      -13.40f,   9.20f,  0.00f,      0, 1.05f },
    { LM_TREE_BLOSSOM,    -5.20f,   9.50f,  0.00f,   1200, 0.88f },
    { LM_TREE_PINE,        5.20f,   9.50f,  0.00f,      0, 0.90f },
    { LM_TREE_BLOSSOM,    13.40f,   9.20f,  0.00f,  -3000, 1.04f },
    { LM_TREE_PINE,       13.70f,   3.60f,  0.00f,      0, 0.94f },

    // 8 Warm Wrought-Iron Lampposts (exact lampCoords from world.js)
    { LM_LAMP,            -6.40f,  -8.80f,  0.00f,      0, 1.00f },
    { LM_LAMP,             6.40f,  -8.80f,  0.00f,      0, 1.00f },
    { LM_LAMP,           -12.80f,  -0.50f,  0.00f,      0, 1.00f },
    { LM_LAMP,            12.80f,  -5.80f,  0.00f,      0, 1.00f },
    { LM_LAMP,           -12.80f,   5.30f,  0.00f,      0, 1.00f },
    { LM_LAMP,            12.90f,   4.20f,  0.00f,      0, 1.00f },
    { LM_LAMP,            -4.40f,   8.80f,  0.00f,      0, 1.00f },
    { LM_LAMP,             4.40f,   8.80f,  0.00f,      0, 1.00f },

    // NW Lagoon Floating Lily Pads & Lotus Blooms (water level y = -0.11m)
    { LM_LILY_LOTUS,     -12.10f,  -6.90f, -0.11f,      0, 1.00f },
    { LM_LILY_LOTUS,     -11.50f,  -5.00f, -0.11f,   3200, 0.90f },
    { LM_LILY_LOTUS,      -9.60f,  -7.40f, -0.11f,   7400, 1.00f },
    { LM_LILY_LOTUS,     -12.50f,  -5.60f, -0.11f,  -5200, 0.85f },

    // Natural Shoreline Stones framing both organic lakes
    { LM_SHORE_ROCK,     -13.20f,  -6.40f,  0.00f,   1200, 1.05f },
    { LM_SHORE_ROCK,     -11.40f,  -8.45f,  0.00f,   5100, 0.95f },
    { LM_SHORE_ROCK,      -7.80f,  -7.70f,  0.00f,  -2800, 0.90f },
    { LM_SHORE_ROCK,     -12.40f,  -3.95f,  0.00f,   8400, 0.95f },
    { LM_SHORE_ROCK,       9.60f,  -0.55f,  0.00f,   2100, 0.95f },
    { LM_SHORE_ROCK,       8.45f,   2.45f,  0.00f,  -4100, 0.90f },
    { LM_SHORE_ROCK,      10.90f,   3.60f,  0.00f,   6300, 1.00f },
};

static const int NUM_LM_INSTS = (int)(sizeof(PLAZA_LM_INSTS) / sizeof(PLAZA_LM_INSTS[0]));

// Exact Aurora Lake landmark placements matching public/chat/world.js addAuroraLakeBackdrop()
static const LandmarkInstance AURORA_LM_INSTS[] = {
    // 5 Glowing Teal & Violet Aurora Crystals around the shoreline
    { LM_AURORA_CRYSTAL_TEAL,   -7.40f, -3.40f, 0.00f,   1200, 0.65f },
    { LM_AURORA_CRYSTAL_VIOLET, -8.20f,  0.60f, 0.00f,  -1500, 0.82f },
    { LM_AURORA_CRYSTAL_TEAL,   -6.80f,  4.20f, 0.00f,  -2400, 0.68f },
    { LM_AURORA_CRYSTAL_VIOLET, -1.80f, -5.20f, 0.00f,   4200, 0.56f },
    { LM_AURORA_CRYSTAL_TEAL,    1.60f,  4.80f, 0.00f,   3100, 0.58f },

    // 2 Lakeside Park Benches overlooking Aurora Lake
    { LM_BENCH,                  5.40f, -4.20f, 0.00f,  -5425, 1.00f },
    { LM_BENCH,                  5.40f,  4.20f, 0.00f, -10953, 1.00f },

    // Mochi's Lakeside Stall (NE shoreline)
    { LM_MOCHI_STALL,            6.80f, -5.60f, 0.00f,  -3755, 1.00f },

    // East Return Fog Gate back to Hreniuc Plaza
    { LM_GATE_RETURN_PLAZA,     11.35f,  0.00f, 0.00f,  -8192, 1.00f },

    // West Crystal Cave Entrance on Aurora Lake's left shoreline (-10.15, 0)
    { LM_CAVE_WEST_GATE,       -10.15f,  0.00f, 0.00f,      0, 1.00f },

    // 8 Frosted Arctic Pines framing the island perimeter
    { LM_ARCTIC_PINE,          -10.40f, -7.20f, 0.00f,      0, 1.08f },
    { LM_ARCTIC_PINE,           -5.20f, -7.80f, 0.00f,   2048, 1.15f },
    { LM_ARCTIC_PINE,            1.80f, -7.80f, 0.00f,  -1500, 0.98f },
    { LM_ARCTIC_PINE,            8.60f, -7.40f, 0.00f,   4096, 1.05f },
    { LM_ARCTIC_PINE,          -10.20f,  7.20f, 0.00f,  -3200, 1.12f },
    { LM_ARCTIC_PINE,           -4.40f,  7.80f, 0.00f,   1200, 0.96f },
    { LM_ARCTIC_PINE,            2.40f,  7.80f, 0.00f,  -2100, 1.04f },
    { LM_ARCTIC_PINE,            8.80f,  7.20f, 0.00f,   3000, 1.08f },

    // Frosted shoreline boulders framing the organic lake rim
    { LM_SHORE_ROCK,            -7.10f, -1.60f, 0.00f,   1800, 1.00f },
    { LM_SHORE_ROCK,            -5.60f,  3.30f, 0.00f,  -3400, 0.95f },
    { LM_SHORE_ROCK,             0.40f, -3.95f, 0.00f,   5200, 0.90f },
    { LM_SHORE_ROCK,            -0.80f,  4.15f, 0.00f,  -1900, 0.95f },
};

static const int NUM_AURORA_LM_INSTS = (int)(sizeof(AURORA_LM_INSTS) / sizeof(AURORA_LM_INSTS[0]));

// Mochi the Cat Trader NPC at Aurora Lake (exact world.js position 7.45, -6.15)
static const PlazaNpcDef MOCHI_NPC = {
    "Mochi", 7.45f, -6.15f, 6, "Mochi: Fish Stall & Daily Quest!", -3755,
    { 0xfff1dc, 0xd97706, 0x0d9488, 0x5eead4,
      AV_HAIR_NONE, AV_EYE_ANIME, AV_MOUTH_CAT, AV_BROW_NONE, AV_CHEEK_BLUSH,
      AV_HAT_CAT_EARS, AV_GLASS_NONE, AV_BEARD_NONE, AV_EAR_NONE, 88, 96 }
};

// Vael the Crystal Cave Trader NPC beside Crystal Lake Dock (exact crystal_cave.js position 26.9, 7.7)
static const PlazaNpcDef VAEL_NPC = {
    "Vael", 26.90f, 7.70f, 5, "Vael: Crystal Apothecary & Trades!", -3546,
    { 0xf3dac4, 0x7c8ca3, 0xf43f5e, 0xfb7185,
      AV_HAIR_MALE_CURTAINS, AV_EYE_CLASSIC, AV_MOUTH_SMIRK, AV_BROW_THICK, AV_CHEEK_NONE,
      AV_HAT_NONE, AV_GLASS_ROUND_GLASSES, AV_BEARD_GOATEE, AV_EAR_NONE, 103, 98 }
};

// Flora the Blossom Meadow Butterfly Trader & Bait NPC (exact world.js position 5.4, -4.2)
static const PlazaNpcDef FLORA_NPC = {
    "Flora", 5.40f, -4.20f, 5, "Flora: Butterfly Shop & Bait!", -3546,
    { 0xffe5d4, 0xd97706, 0x16a34a, 0xf472b6,
      AV_HAIR_SIDE_BRAID, AV_EYE_SPARKLE, AV_MOUTH_SMILE, AV_BROW_SOFT, AV_CHEEK_FRECKLES,
      AV_HAT_NONE, AV_GLASS_ROUND_GLASSES, AV_BEARD_NONE, AV_EAR_PEARL_STUDS, 98, 94 }
};

// Exact Blossom Meadow landmark placements matching public/chat/world.js addBlossomMeadowBackdrop()
static const LandmarkInstance MEADOW_LM_INSTS[] = {
    // Flora's Butterfly & Bait Apothecary Stall (6.2, -5.0, rotY = -0.68)
    { LM_FLORA_STALL,           6.20f, -5.00f, 0.00f,  -3546, 1.00f },

    // Two Sittable Meadow Benches
    { LM_BENCH,                -4.80f, -2.80f, 0.00f,   3234, 1.00f },
    { LM_BENCH,                 4.60f,  3.20f, 0.00f, -12622, 1.00f },

    // 8 Cherry Blossom Trees around the perimeter
    { LM_TREE_BLOSSOM,        -10.40f, -7.20f, 0.00f,      0, 1.10f },
    { LM_TREE_BLOSSOM,        -10.60f,  1.20f, 0.00f,   2048, 1.05f },
    { LM_TREE_BLOSSOM,         -9.80f,  7.20f, 0.00f,  -1500, 1.12f },
    { LM_TREE_BLOSSOM,         10.40f, -7.00f, 0.00f,   3100, 1.08f },
    { LM_TREE_BLOSSOM,         10.40f,  1.60f, 0.00f,  -2600, 1.02f },
    { LM_TREE_BLOSSOM,          9.80f,  7.20f, 0.00f,   1200, 1.10f },
    { LM_TREE_BLOSSOM,         -4.80f,  7.80f, 0.00f,  -3400, 0.96f },
    { LM_TREE_BLOSSOM,          4.80f,  7.80f, 0.00f,   4096, 0.98f },

    // 15 Wildflower Clusters matching exact flowerCoords from world.js
    { LM_MEADOW_FLOWER_A,      -8.40f, -5.60f, 0.00f,      0, 1.00f },
    { LM_MEADOW_FLOWER_B,      -6.80f, -1.20f, 0.00f,   1500, 1.00f },
    { LM_MEADOW_FLOWER_A,      -8.80f,  3.40f, 0.00f,   3200, 1.00f },
    { LM_MEADOW_FLOWER_B,      -4.20f,  5.60f, 0.00f,  -1800, 1.00f },
    { LM_MEADOW_FLOWER_A,      -1.60f,  4.80f, 0.00f,   2400, 1.00f },
    { LM_MEADOW_FLOWER_B,       2.40f,  5.80f, 0.00f,  -3100, 1.00f },
    { LM_MEADOW_FLOWER_A,       7.80f,  4.40f, 0.00f,   4100, 1.00f },
    { LM_MEADOW_FLOWER_B,       8.60f,  0.40f, 0.00f,  -2200, 1.00f },
    { LM_MEADOW_FLOWER_A,       8.20f, -5.40f, 0.00f,   1900, 1.00f },
    { LM_MEADOW_FLOWER_B,      -3.40f, -5.80f, 0.00f,  -1400, 1.00f },
    { LM_MEADOW_FLOWER_A,      -7.40f,  0.80f, 0.00f,   5200, 1.00f },
    { LM_MEADOW_FLOWER_B,       3.20f, -1.80f, 0.00f,  -4200, 1.00f },
    { LM_MEADOW_FLOWER_A,      -2.20f,  1.40f, 0.00f,   3600, 1.00f },
    { LM_MEADOW_FLOWER_B,       6.40f,  1.20f, 0.00f,   1100, 1.00f },
    { LM_MEADOW_FLOWER_A,      -6.20f,  5.20f, 0.00f,  -2700, 1.00f },

    // North Return Fog Gate back to Hreniuc Plaza & South Maplewood Gate
    { LM_GATE_RETURN_MEADOW,    0.00f, -8.35f, 0.00f,      0, 1.00f },
    { LM_GATE_MAPLEWOOD_SOUTH,  0.00f,  8.35f, 0.00f,      0, 1.00f },
};

static const int NUM_MEADOW_LM_INSTS = (int)(sizeof(MEADOW_LM_INSTS) / sizeof(MEADOW_LM_INSTS[0]));

// Exact Crystal Cave landmark placements matching public/chat/crystal_cave.js build()
static const LandmarkInstance CAVE_LM_INSTS[] = {
    // 24 Colossal Hero Crystal Monoliths framing every cave region
    { LM_CAVE_CRYSTAL_CYAN,      29.5f, -26.5f, 0.0f,   400, 1.50f },
    { LM_CAVE_CRYSTAL_AMETHYST,  22.5f, -13.5f, 0.0f,  2100, 1.35f },
    { LM_CAVE_CRYSTAL_AMETHYST,  10.5f, -27.5f, 0.0f, -1800, 1.75f },
    { LM_CAVE_CRYSTAL_CYAN,      -3.5f, -27.8f, 0.0f,  3200, 1.65f },
    { LM_CAVE_CRYSTAL_AMETHYST,   3.5f, -11.5f, 0.0f, -4100, 1.55f },
    { LM_CAVE_CRYSTAL_CYAN,     -11.5f, -11.8f, 0.0f,  1500, 1.45f },
    { LM_CAVE_CRYSTAL_MAGENTA,  -38.0f, -16.2f, 0.0f,  5200, 1.85f },
    { LM_CAVE_CRYSTAL_MAGENTA,  -38.5f, -10.0f, 0.0f, -2900, 2.05f },
    { LM_CAVE_CRYSTAL_AMETHYST, -38.0f,  -3.8f, 0.0f,  6400, 1.80f },
    { LM_CAVE_CRYSTAL_MAGENTA,  -20.5f, -10.0f, 0.0f, -1200, 1.75f },
    { LM_CAVE_CRYSTAL_CYAN,      -3.5f,  -9.5f, 0.0f,  2700, 1.70f },
    { LM_CAVE_CRYSTAL_SAPPHIRE,   5.5f,   9.8f, 0.0f, -3600, 1.60f },
    { LM_CAVE_CRYSTAL_CYAN,      -8.5f,   9.6f, 0.0f,  4900, 1.55f },
    { LM_CAVE_CRYSTAL_CYAN,      11.4f,  10.0f, 0.0f, -5100, 1.90f },
    { LM_CAVE_CRYSTAL_SAPPHIRE,  12.6f,   5.4f, 0.0f,  1100, 1.40f },
    { LM_CAVE_CRYSTAL_SAPPHIRE,  12.6f,  14.6f, 0.0f, -2200, 1.40f },
    { LM_CAVE_CRYSTAL_CYAN,      37.8f,   4.0f, 0.0f,  3800, 1.65f },
    { LM_CAVE_CRYSTAL_AMBER,     38.2f,  10.0f, 0.0f, -4500, 1.75f },
    { LM_CAVE_CRYSTAL_SAPPHIRE,  37.8f,  16.0f, 0.0f,  1900, 1.60f },
    { LM_CAVE_CRYSTAL_MAGENTA,    2.5f,  11.2f, 0.0f, -3100, 1.60f },
    { LM_CAVE_CRYSTAL_AMETHYST, -13.5f,  11.4f, 0.0f,  2400, 1.65f },
    { LM_CAVE_CRYSTAL_MAGENTA,   -2.0f,  27.6f, 0.0f, -1400, 1.40f },
    { LM_CAVE_CRYSTAL_MAGENTA,  -33.5f,  13.8f, 0.0f,  4300, 1.85f },
    { LM_CAVE_CRYSTAL_AMETHYST, -33.5f,  26.2f, 0.0f, -2600, 1.45f },

    // Dividing ridge & perimeter dark obsidian cavern boulders framing the S-path walls
    { LM_CAVE_BOULDER,           16.0f, -11.5f, 0.0f,   900, 1.45f },
    { LM_CAVE_BOULDER,            9.5f, -10.5f, 0.0f, -2100, 1.55f },
    { LM_CAVE_BOULDER,          -16.5f, -10.2f, 0.0f,  3400, 1.60f },
    { LM_CAVE_BOULDER,          -21.0f,  10.0f, 0.0f, -4200, 1.65f },
    { LM_CAVE_BOULDER,          -15.5f,  10.4f, 0.0f,  1800, 1.50f },
    { LM_CAVE_BOULDER,           -2.0f,  10.2f, 0.0f, -1600, 1.45f },
    { LM_CAVE_BOULDER,           27.5f, -11.2f, 0.0f,  2900, 1.55f },
    { LM_CAVE_BOULDER,           35.5f, -10.5f, 0.0f, -3300, 1.65f },
    { LM_CAVE_BOULDER,          -28.5f,  10.2f, 0.0f,  4700, 1.55f },
    { LM_CAVE_BOULDER,           18.0f, -27.2f, 0.0f, -2500, 1.40f },
    { LM_CAVE_BOULDER,          -16.0f, -27.0f, 0.0f,  1300, 1.50f },
    { LM_CAVE_BOULDER,           20.0f,  26.5f, 0.0f, -3800, 1.45f },
    { LM_CAVE_BOULDER,          -18.0f,  26.8f, 0.0f,  2200, 1.50f },

    // East Return Fog Portal back to Aurora Lake (35.4, -20.0)
    { LM_CAVE_RETURN_GATE,       35.4f, -20.0f, 0.0f,     0, 1.00f },

    // Far West Boss Sanctum Archway (-35.5, 20.0, facing East +X)
    { LM_CAVE_BOSS_ARCH,        -35.5f,  20.0f, 0.0f,  8192, 1.00f },

    // SE Cozy Chill Terrace Benches & Vael's Apothecary Stall
    { LM_BENCH,                  28.8f,   5.2f, 0.0f, -5840, 1.00f },
    { LM_BENCH,                  28.8f,  14.8f, 0.0f,-10536, 1.00f },
    { LM_VAEL_STALL,             28.05f,  7.15f, 0.0f, -3546, 1.00f },
};

static const int NUM_CAVE_LM_INSTS = (int)(sizeof(CAVE_LM_INSTS) / sizeof(CAVE_LM_INSTS[0]));

// Exact 3 harvestable Iron Ore Veins from server.js / crystal_cave.js
struct IronVeinDef {
    const char* id;
    float x, z;
    s16 rotY;
};

static const int NUM_IRON_VEINS = 3;
static const IronVeinDef IRON_VEINS[NUM_IRON_VEINS] = {
    { "iron_vein_1",  19.0f, -23.7f,   730 }, // NE entry corridor
    { "iron_vein_2",  -6.0f,  -5.6f,  -939 }, // Middle cavern corridor
    { "iron_vein_3", -24.0f,  16.0f,  1147 }, // SW southern approach
};

// Exact 29-node Crystal Cave S-Path spine from public/chat/crystal_cave.js
struct CavePathNode {
    float x, z, r;
};

static const int NUM_CAVE_NODES = 29;
static const CavePathNode CAVE_S_PATH[NUM_CAVE_NODES] = {
    {  35.4f, -20.0f, 3.4f }, {  30.8f, -20.0f, 4.2f }, {  22.5f, -20.0f, 3.6f },
    {  11.5f, -20.0f, 5.2f }, {   3.5f, -20.0f, 6.4f }, {  -4.5f, -20.0f, 6.2f }, { -13.0f, -20.0f, 4.5f },
    { -21.8f, -19.2f, 4.9f }, { -28.6f, -15.2f, 6.1f }, { -31.2f, -10.0f, 6.6f }, { -28.6f,  -4.8f, 6.1f }, { -21.8f,  -0.8f, 4.9f },
    { -12.5f,   0.0f, 4.8f }, {  -3.5f,   0.0f, 6.4f }, {   4.5f,   0.0f, 6.2f }, {  11.5f,   0.2f, 4.2f },
    {  18.2f,   0.9f, 4.5f }, {  25.0f,   2.6f, 5.5f }, {  30.2f,   7.2f, 6.4f }, {  30.2f,  12.8f, 6.4f },
    {  25.0f,  17.4f, 5.5f }, {  18.2f,  19.1f, 4.5f }, {  11.5f,  19.8f, 4.0f },
    {   5.0f,  20.0f, 6.0f }, {  -2.0f,  20.0f, 6.4f }, {  -9.5f,  20.0f, 5.6f }, { -19.5f,  20.0f, 3.9f },
    { -28.8f,  20.0f, 4.9f }, { -33.2f,  20.0f, 3.0f },
};

// Exact Crystal Lake Fishing Dock bounds from public/chat/crystal_cave.js CRYSTAL_LAKE_DOCK
static const float CDOCK_MIN_X  = 21.8f;
static const float CDOCK_MAX_X  = 26.2f;
static const float CDOCK_MIN_Z  =  8.9f;
static const float CDOCK_MAX_Z  = 11.1f;
static const float CDOCK_CX     = 24.0f;
static const float CDOCK_CZ     = 10.0f;
static const float CDOCK_HALF_X =  2.2f;
static const float CDOCK_HALF_Z =  1.1f;

// Exact Quantum Engine world position & interact radius from public/chat/world.js
static const float QE_X = 4.80f;
static const float QE_Z = -6.20f;
static const float QE_INTERACT_RADIUS = 3.40f;

// Exact NW Timber Pier configuration from public/chat/world.js LOBBY_PIER_CFG
static const float PIER_X = -8.70f;
static const float PIER_Z = -5.00f;
static const float PIER_HALF_X = 1.72f;
static const float PIER_HALF_Z = 0.92f;
static const float PIER_COS = 0.85770868f;  // cos(-0.54)
static const float PIER_SIN = -0.51413599f; // sin(-0.54)
static const s16   PIER_ROTY_15 = -2816;    // -0.54 * 16384 / PI

// Exact Aurora Lake Timber Fishing Dock configuration from public/chat/world.js AURORA_LAKE_DOCK_CFG
static const float ADOCK_MIN_X = 1.55f;
static const float ADOCK_MAX_X = 5.55f;
static const float ADOCK_MIN_Z = -1.02f;
static const float ADOCK_MAX_Z = 1.02f;
static const float ADOCK_CX    = 3.55f;
static const float ADOCK_CZ    = 0.00f;
static const float ADOCK_HALF_X = 2.00f;
static const float ADOCK_HALF_Z = 1.02f;

struct RemotePlayer {
    bool active;
    char user[24];
    float x, z;
    float tx, tz;
    s16 yaw;
    s16 targetYaw;
    u16 walkPhase;
    bool moving;
    AvatarConfig avatar;
    bool hasCustomAvatar;
};

static bool g_inited = false;
static bool g_active = false;
static int g_zone = ZONE_PLAZA;
static int g_zoneCooldown = 0;
static bool g_zoneTransitionPending = false;
static u8 g_veinsReadyMask = 0x07; // bit 0..2 = iron_vein_1..3 ready state

// Preloaded GL texture IDs (live VRAM_D = 64KB ground + 2KB small + 9.2KB faces = 76.8KB / 128KB)
static int g_groundTexId = 0;
static int g_smallTexIds[4]; // [0]=LAGOON, [1]=COVE, [2]=AURORA water, [3]=PIER_WOOD
static int g_charFaceTexIds[MAX_CHARS];

static float g_selfX = 0.0f;
static float g_selfZ = 5.2f;
static s16 g_selfYaw = 0;
static s16 g_selfTargetYaw = 0;
static u16 g_selfWalkPhase = 0;
static bool g_selfMoving = false;
static bool g_wasMoving = false;
static bool g_selfFishing = false;
static int g_selfIdleFrames = 99;
static bool g_selfSpawnedOnce = false;
static int g_moveSendTimer = 0;
static int g_waterTick = 0;
static u16 g_idlePhase = 0;

static AvatarConfig g_selfAvatar = {
    0xf7f7fa, 0x2b2420, 0x15151d, 0xbb86fc,
    AV_HAIR_MALE_FLUFFY, AV_EYE_CLASSIC, AV_MOUTH_SMILE, AV_BROW_SOFT, AV_CHEEK_NONE,
    AV_HAT_NONE, AV_GLASS_NONE, AV_BEARD_NONE, AV_EAR_NONE, 100, 100
};

static s16 g_npcYaw[NUM_NPCS];
static s16 g_mochiYaw = -3755;
static s16 g_vaelYaw = -3546;
static s16 g_floraYaw = -3546;

static float g_camX = 0.0f;
static float g_camZ = 5.2f * M2U;

static RemotePlayer g_remotes[MAX_REMOTES];

// Precomputed integer/fixed-point ground grid, round lake vertices & landmark caches (zero per-frame float divides)
static const int MAX_GROUND_SUB = 8; // 4x4 for Plaza/Aurora, 8x8 for 80x60 Crystal Cave
static int g_groundSub = 4;
static v16 g_groundVx[MAX_GROUND_SUB + 1];
static v16 g_groundVz[MAX_GROUND_SUB + 1];
static t16 g_groundU[MAX_GROUND_SUB + 1];
static t16 g_groundV[MAX_GROUND_SUB + 1];

struct CachedLake {
    v16 cx, cz;
    v16 px[PLAZA_LAKE_SEGS];
    v16 pz[PLAZA_LAKE_SEGS];
    t16 cu, cv;
    t16 pu[PLAZA_LAKE_SEGS];
    t16 pv[PLAZA_LAKE_SEGS];
};
static CachedLake g_cachedLakes[4]; // 0=NW Lagoon, 1=East Cove, 2=Aurora Lake, 3=Crystal Lake

struct CachedLm {
    u8 lmId;
    s16 rotY;
    s32 x3f, y3f, z3f, sf;
};
static CachedLm g_cachedLms[NUM_LM_INSTS];
static CachedLm g_cachedAuroraLms[NUM_AURORA_LM_INSTS];
static CachedLm g_cachedCaveLms[NUM_CAVE_LM_INSTS];
static CachedLm g_cachedMeadowLms[NUM_MEADOW_LM_INSTS];

static s32 g_pierXF32 = 0;
static s32 g_pierZF32 = 0;
static s32 g_adockXF32 = 0;
static s32 g_adockZF32 = 0;
static s32 g_cdockXF32 = 0;
static s32 g_cdockZF32 = 0;
static s32 g_lmBaseScaleF = 0;

// Camera basis cache for floating nametag projection
static float g_camFwdY = 0.0f, g_camFwdZ = -1.0f;
static float g_camUpY = 1.0f, g_camUpZ = 0.0f;
static float g_tanHalfFovY = 0.14232f;

// -----------------------------------------------------------------------------
// Color & Utility Helpers
// -----------------------------------------------------------------------------

static inline u16 rgb24_to_rgb15(u32 rgb) {
    u32 r = (rgb >> 16) & 0xFFu;
    u32 g = (rgb >> 8) & 0xFFu;
    u32 b = rgb & 0xFFu;
    return (u16)((r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10));
}

static inline u16 rgb_blend_rgb15(u32 cA, u32 cB, int pctB) {
    int pA = 100 - pctB;
    int r = (int)(((cA >> 16) & 0xFFu) * pA + ((cB >> 16) & 0xFFu) * pctB) / 100;
    int g = (int)(((cA >> 8) & 0xFFu) * pA + ((cB >> 8) & 0xFFu) * pctB) / 100;
    int b = (int)((cA & 0xFFu) * pA + (cB & 0xFFu) * pctB) / 100;
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    return (u16)((r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10));
}

static inline u16 rgb_scale_rgb15(u32 rgb, int pct) {
    int r = (int)(((rgb >> 16) & 0xFFu) * pct) / 100;
    int g = (int)(((rgb >> 8) & 0xFFu) * pct) / 100;
    int b = (int)((rgb & 0xFFu) * pct) / 100;
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    return (u16)((r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10));
}

static inline u16 hair_band_rgb15(u32 hairRgb) {
    int r = (int)((hairRgb >> 16) & 0xFFu) + 55;
    int g = (int)((hairRgb >> 8) & 0xFFu) + 45;
    int b = (int)(hairRgb & 0xFFu) + 65;
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    return (u16)((r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10));
}

static u32 hash_username(const char* s) {
    u32 h = 2166136261u;
    if (!s) return h;
    for (const char* p = s; *p; p++) {
        unsigned char c = (unsigned char)*p;
        if (c >= 'A' && c <= 'Z') c = (unsigned char)(c + 32);
        h ^= c;
        h *= 16777619u;
    }
    return h;
}

static AvatarConfig make_fallback_avatar(const char* user, u32 accentRgb) {
    static const u32 SKINS[5] = { 0xf7e1c8, 0xffe0bd, 0xe6be98, 0xf3d5b5, 0xc68642 };
    static const u32 HAIRS[6] = { 0x2b2420, 0x4a3222, 0xd97706, 0x7e22ce, 0x1e3a8a, 0xb91c1c };
    static const u8 HSTYLES[8] = {
        AV_HAIR_MALE_CURTAINS, AV_HAIR_MALE_FLUFFY, AV_HAIR_MALE_SPIKY, AV_HAIR_BOB_CUT,
        AV_HAIR_LONG_FLOW, AV_HAIR_FEMALE_PONYTAIL, AV_HAIR_MALE_POMPADOUR, AV_HAIR_FEMALE_BUNS
    };
    u32 h = hash_username(user);
    AvatarConfig c;
    c.skinRgb = SKINS[h % 5];
    c.hairRgb = HAIRS[(h >> 3) % 6];
    c.eyeRgb = 0x15151d;
    c.accentRgb = accentRgb ? (accentRgb & 0xFFFFFFu) : 0xbb86fcu;
    c.hairStyle = HSTYLES[(h >> 6) & 7];
    c.eyeStyle = (u8)(((h >> 9) % 4) == 0 ? AV_EYE_ANIME : ((h >> 9) % 4 == 1 ? AV_EYE_SPARKLE : AV_EYE_CLASSIC));
    c.mouthStyle = (u8)((h >> 11) % 3);
    c.browStyle = AV_BROW_SOFT;
    c.cheekStyle = (u8)(((h >> 13) & 1) ? AV_CHEEK_BLUSH : AV_CHEEK_NONE);
    c.hatStyle = AV_HAT_NONE;
    c.glassesStyle = AV_GLASS_NONE;
    c.beardStyle = AV_BEARD_NONE;
    c.earringStyle = AV_EAR_NONE;
    c.bodyHeight100 = 100;
    c.bodyWidth100 = 100;
    return c;
}

// -----------------------------------------------------------------------------
// Dynamic 32x32 4bpp 3D Face Texture Painter (all 13 eyes, 8 mouths, 6 brows, 4 cheeks)
// -----------------------------------------------------------------------------

static inline void fpx(u8 pix[32][32], int x, int y, u8 col) {
    if (x >= 4 && x <= 27 && y >= 4 && y <= 27) pix[y][x] = col;
}

static void frect(u8 pix[32][32], int x0, int y0, int x1, int y1, u8 col) {
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            fpx(pix, x, y, col);
        }
    }
}

static void rebuild_face_texture(int slot, const AvatarConfig& cfg) {
    if (!g_inited || slot < 0 || slot >= MAX_CHARS) return;

    u16 pal[16];
    pal[0]  = rgb24_to_rgb15(cfg.skinRgb);
    pal[1]  = pal[0];                                    // Skin (also sampled at UV 1.5,1.5 for body/hands/back of head)
    pal[2]  = rgb_scale_rgb15(cfg.skinRgb, 62);          // Freckles / deep skin shadow
    pal[3]  = rgb24_to_rgb15(cfg.eyeRgb);                // Iris / eye color
    pal[4]  = rgb24_to_rgb15(0x15151du);                 // Ink
    pal[5]  = rgb24_to_rgb15(0xffffffu);                 // White highlight / teeth / sclera
    pal[6]  = rgb24_to_rgb15(0xff7a9cu);                 // Pink tongue / inner mouth
    pal[7]  = rgb_scale_rgb15(cfg.hairRgb, 75);          // Brows
    pal[8]  = rgb_blend_rgb15(cfg.skinRgb, 0xff6f91u, 45); // Blush
    pal[9]  = rgb24_to_rgb15(0xff4d94u);                 // Heart eyes / face paint A
    pal[10] = rgb24_to_rgb15(0x03dac6u);                 // Face paint B
    pal[11] = rgb_blend_rgb15(cfg.eyeRgb, 0xffffffu, 35); // Brightened iris highlight
    pal[12] = rgb24_to_rgb15(0x2a0f18u);                 // Open mouth dark cavity
    pal[13] = rgb24_to_rgb15(0x2a2a38u);                 // Dark glasses frame / shades
    pal[14] = rgb_blend_rgb15(cfg.skinRgb, 0xcfe8ffu, 28); // Glasses lens tint
    pal[15] = pal[0];

    u8 pix[32][32];
    memset(pix, 1, sizeof(pix)); // Keep outer border strictly pal[1] skin

    // 1. Cheeks
    if (cfg.cheekStyle == AV_CHEEK_BLUSH) {
        frect(pix, 6, 18, 9, 19, 8);
        frect(pix, 22, 18, 25, 19, 8);
    } else if (cfg.cheekStyle == AV_CHEEK_FRECKLES) {
        fpx(pix, 7, 18, 2); fpx(pix, 9, 19, 2); fpx(pix, 8, 20, 2);
        fpx(pix, 24, 18, 2); fpx(pix, 22, 19, 2); fpx(pix, 23, 20, 2);
    } else if (cfg.cheekStyle == AV_CHEEK_FACE_PAINT) {
        frect(pix, 6, 18, 9, 18, 9);
        frect(pix, 6, 19, 9, 19, 10);
        frect(pix, 22, 18, 25, 18, 9);
        frect(pix, 22, 19, 25, 19, 10);
    }

    // 2. Eyebrows
    if (cfg.browStyle == AV_BROW_SOFT) {
        frect(pix, 8, 10, 12, 10, 7);
        frect(pix, 19, 10, 23, 10, 7);
    } else if (cfg.browStyle == AV_BROW_THICK) {
        frect(pix, 8, 9, 12, 10, 7);
        frect(pix, 19, 9, 23, 10, 7);
    } else if (cfg.browStyle == AV_BROW_ARCHED) {
        fpx(pix, 8, 11, 7); frect(pix, 9, 10, 11, 10, 7); fpx(pix, 12, 11, 7);
        fpx(pix, 19, 11, 7); frect(pix, 20, 10, 22, 10, 7); fpx(pix, 23, 11, 7);
    } else if (cfg.browStyle == AV_BROW_ANGRY) {
        fpx(pix, 8, 9, 7); fpx(pix, 9, 9, 7); fpx(pix, 10, 10, 7); fpx(pix, 11, 10, 7); fpx(pix, 12, 11, 7);
        fpx(pix, 19, 11, 7); fpx(pix, 20, 10, 7); fpx(pix, 21, 10, 7); fpx(pix, 22, 9, 7); fpx(pix, 23, 9, 7);
    } else if (cfg.browStyle == AV_BROW_WORRIED) {
        fpx(pix, 8, 11, 7); fpx(pix, 9, 11, 7); fpx(pix, 10, 10, 7); fpx(pix, 11, 10, 7); fpx(pix, 12, 9, 7);
        fpx(pix, 19, 9, 7); fpx(pix, 20, 10, 7); fpx(pix, 21, 10, 7); fpx(pix, 22, 11, 7); fpx(pix, 23, 11, 7);
    }

    // 3. Eyes (centers at x=10 and x=21, y=14..15)
    auto drawHappyArc = [&](int cx) {
        fpx(pix, cx - 2, 15, 4); fpx(pix, cx - 1, 14, 4); fpx(pix, cx, 13, 4);
        fpx(pix, cx + 1, 14, 4); fpx(pix, cx + 2, 15, 4);
        fpx(pix, cx - 1, 13, 4); fpx(pix, cx + 1, 13, 4);
    };
    auto drawClassicEye = [&](int cx) {
        frect(pix, cx - 1, 13, cx + 1, 16, 3);
        fpx(pix, cx, 14, 4);
        fpx(pix, cx - 1, 13, 5);
    };

    switch (cfg.eyeStyle) {
        case AV_EYE_CLASSIC:
            drawClassicEye(10);
            drawClassicEye(21);
            break;
        case AV_EYE_SPARKLE:
            for (int c = 0; c < 2; c++) {
                int cx = c ? 21 : 10;
                frect(pix, cx - 1, 12, cx + 1, 16, 3);
                frect(pix, cx - 2, 13, cx + 2, 15, 3);
                frect(pix, cx - 1, 14, cx + 1, 15, 4);
                fpx(pix, cx - 1, 13, 5); fpx(pix, cx, 13, 5);
                fpx(pix, cx + 1, 15, 5);
            }
            break;
        case AV_EYE_HAPPY:
            drawHappyArc(10);
            drawHappyArc(21);
            break;
        case AV_EYE_SLEEPY:
            for (int c = 0; c < 2; c++) {
                int cx = c ? 21 : 10;
                frect(pix, cx - 2, 14, cx + 2, 14, 4);
                frect(pix, cx - 1, 15, cx + 1, 16, 3);
            }
            break;
        case AV_EYE_WINK:
            drawClassicEye(10);
            drawHappyArc(21);
            break;
        case AV_EYE_COOL:
            frect(pix, 7, 13, 13, 16, 13);
            frect(pix, 18, 13, 24, 16, 13);
            frect(pix, 14, 13, 17, 14, 4);
            fpx(pix, 8, 14, 5); fpx(pix, 9, 13, 5);
            fpx(pix, 19, 14, 5); fpx(pix, 20, 13, 5);
            break;
        case AV_EYE_ROUND:
            for (int c = 0; c < 2; c++) {
                int cx = c ? 21 : 10;
                frect(pix, cx - 2, 12, cx + 2, 16, 5);
                frect(pix, cx - 1, 13, cx + 1, 16, 3);
                fpx(pix, cx, 14, 4);
                fpx(pix, cx - 1, 13, 5);
            }
            break;
        case AV_EYE_ANIME:
            for (int c = 0; c < 2; c++) {
                int cx = c ? 21 : 10;
                frect(pix, cx - 2, 12, cx + 2, 12, 4);
                frect(pix, cx - 2, 13, cx + 2, 16, 3);
                frect(pix, cx - 1, 14, cx + 1, 15, 4);
                frect(pix, cx - 1, 16, cx + 1, 16, 11);
                fpx(pix, cx - 1, 13, 5); fpx(pix, cx + 1, 16, 5);
            }
            fpx(pix, 7, 11, 4);
            fpx(pix, 24, 11, 4);
            break;
        case AV_EYE_LASHES:
            drawClassicEye(10);
            drawClassicEye(21);
            fpx(pix, 7, 12, 4); fpx(pix, 8, 12, 4); fpx(pix, 7, 13, 4);
            fpx(pix, 23, 12, 4); fpx(pix, 24, 12, 4); fpx(pix, 24, 13, 4);
            break;
        case AV_EYE_HEARTS: {
            u8 hcol = (cfg.eyeRgb == 0x15151du) ? 9 : 3;
            for (int c = 0; c < 2; c++) {
                int cx = c ? 21 : 10;
                fpx(pix, cx - 1, 13, hcol); fpx(pix, cx + 1, 13, hcol);
                frect(pix, cx - 2, 14, cx + 2, 14, hcol);
                frect(pix, cx - 1, 15, cx + 1, 15, hcol);
                fpx(pix, cx, 16, hcol);
                fpx(pix, cx - 1, 13, 5);
            }
            break;
        }
        case AV_EYE_DETERMINED:
            for (int c = 0; c < 2; c++) {
                int cx = c ? 21 : 10;
                frect(pix, cx - 1, 14, cx + 1, 16, 3);
                fpx(pix, cx, 15, 4);
                fpx(pix, cx - 1, 14, 5);
            }
            frect(pix, 8, 12, 10, 12, 4); frect(pix, 10, 13, 12, 13, 4);
            frect(pix, 19, 13, 21, 13, 4); frect(pix, 21, 12, 23, 12, 4);
            break;
        case AV_EYE_GLASSES:
            for (int c = 0; c < 2; c++) {
                int cx = c ? 21 : 10;
                frect(pix, cx - 3, 12, cx + 3, 12, 13);
                frect(pix, cx - 3, 17, cx + 3, 17, 13);
                frect(pix, cx - 3, 13, cx - 3, 16, 13);
                frect(pix, cx + 3, 13, cx + 3, 16, 13);
                frect(pix, cx - 2, 13, cx + 2, 16, 14);
                frect(pix, cx - 1, 14, cx + 1, 15, 3);
            }
            frect(pix, 14, 14, 17, 14, 13);
            break;
        case AV_EYE_KO:
            for (int c = 0; c < 2; c++) {
                int cx = c ? 21 : 10;
                fpx(pix, cx - 2, 12, 4); fpx(pix, cx - 1, 13, 4); fpx(pix, cx, 14, 4);
                fpx(pix, cx + 1, 15, 4); fpx(pix, cx + 2, 16, 4);
                fpx(pix, cx + 2, 12, 4); fpx(pix, cx + 1, 13, 4);
                fpx(pix, cx - 1, 15, 4); fpx(pix, cx - 2, 16, 4);
            }
            break;
    }

    // 4. Mouth (centered around x=15..16, y=20..22)
    switch (cfg.mouthStyle) {
        case AV_MOUTH_SMILE:
            fpx(pix, 13, 20, 4); fpx(pix, 18, 20, 4);
            frect(pix, 14, 21, 17, 21, 4);
            break;
        case AV_MOUTH_GRIN:
            frect(pix, 12, 19, 19, 20, 5);
            frect(pix, 13, 21, 18, 22, 12);
            frect(pix, 14, 22, 17, 22, 6);
            break;
        case AV_MOUTH_SMIRK:
            frect(pix, 14, 21, 17, 21, 4);
            fpx(pix, 18, 20, 4); fpx(pix, 19, 19, 4);
            break;
        case AV_MOUTH_CAT:
            fpx(pix, 12, 20, 4); fpx(pix, 13, 21, 4); fpx(pix, 14, 21, 4);
            fpx(pix, 15, 20, 4); fpx(pix, 16, 20, 4);
            fpx(pix, 17, 21, 4); fpx(pix, 18, 21, 4); fpx(pix, 19, 20, 4);
            break;
        case AV_MOUTH_TONGUE:
            fpx(pix, 13, 20, 4); fpx(pix, 18, 20, 4);
            frect(pix, 14, 21, 17, 21, 4);
            frect(pix, 15, 22, 17, 23, 6);
            break;
        case AV_MOUTH_FANGS:
            fpx(pix, 13, 20, 4); fpx(pix, 18, 20, 4);
            frect(pix, 14, 21, 17, 21, 4);
            fpx(pix, 14, 22, 5); fpx(pix, 17, 22, 5);
            break;
        case AV_MOUTH_FLAT:
            frect(pix, 13, 21, 18, 21, 4);
            break;
        case AV_MOUTH_TINY_O:
            frect(pix, 15, 20, 16, 22, 4);
            frect(pix, 15, 21, 16, 21, 12);
            break;
    }

    u8 raw[512];
    for (int y = 0; y < 32; y++) {
        for (int x = 0; x < 32; x += 2) {
            raw[y * 16 + (x >> 1)] = (u8)((pix[y][x] & 0xF) | ((pix[y][x + 1] & 0xF) << 4));
        }
    }

    glBindTexture(0, g_charFaceTexIds[slot]);
    glTexImage2D(0, 0, GL_RGB16, TEXTURE_SIZE_32, TEXTURE_SIZE_32, 0, TEXGEN_OFF, raw);
    glColorTableEXT(0, 0, 16, 0, 0, pal);
}

// -----------------------------------------------------------------------------
// Terrain & Collision Helpers
// -----------------------------------------------------------------------------

static GL_TEXTURE_TYPE_ENUM nitro_fmt_to_gl(u8 fmt) {
    switch (fmt) {
        case 1:  return GL_RGB32_A3;
        case 2:  return GL_RGB4;
        case 3:  return GL_RGB16;
        case 4:  return GL_RGB256;
        case 6:  return GL_RGB8_A5;
        case 7:  return GL_RGBA;
        default: return GL_RGB16;
    }
}

static int size_to_gl_enum(u16 px) {
    switch (px) {
        case 8:   return TEXTURE_SIZE_8;
        case 16:  return TEXTURE_SIZE_16;
        case 32:  return TEXTURE_SIZE_32;
        case 64:  return TEXTURE_SIZE_64;
        case 128: return TEXTURE_SIZE_128;
        case 256: return TEXTURE_SIZE_256;
        default:  return TEXTURE_SIZE_32;
    }
}

static void to_pier_local(float x, float z, float& lx, float& lz) {
    float dx = x - PIER_X;
    float dz = z - PIER_Z;
    lx = dx * PIER_COS - dz * PIER_SIN;
    lz = dx * PIER_SIN + dz * PIER_COS;
}

static void from_pier_local(float lx, float lz, float& x, float& z) {
    x = PIER_X + lx * PIER_COS + lz * PIER_SIN;
    z = PIER_Z - lx * PIER_SIN + lz * PIER_COS;
}

static bool is_on_pier(float x, float z) {
    float lx, lz;
    to_pier_local(x, z, lx, lz);
    return fabsf(lx) <= (PIER_HALF_X - 0.06f) && fabsf(lz) <= (PIER_HALF_Z - 0.08f);
}

static bool is_on_aurora_dock(float x, float z) {
    return x >= ADOCK_MIN_X && x <= ADOCK_MAX_X && z >= ADOCK_MIN_Z && z <= ADOCK_MAX_Z;
}

static bool is_on_cave_dock(float x, float z) {
    return x >= CDOCK_MIN_X && x <= CDOCK_MAX_X && z >= CDOCK_MIN_Z && z <= CDOCK_MAX_Z;
}

static float ground_y_at(float x, float z) {
    if (g_zone == ZONE_MEADOW) {
        return 0.01f;
    }
    if (g_zone == ZONE_CAVE) {
        return is_on_cave_dock(x, z) ? (0.12f * M2U) : 0.01f;
    }
    if (g_zone == ZONE_AURORA) {
        return is_on_aurora_dock(x, z) ? (0.12f * M2U) : 0.01f;
    }
    return is_on_pier(x, z) ? (0.12f * M2U) : 0.01f;
}

// 1-to-1 cross-platform collision resolver matching public/chat/world.js clampToRoom("blossom_meadow")
static void clamp_meadow_pos(float tx, float tz, float& outX, float& outZ) {
    float x = tx;
    float z = tz;
    if (x < -11.4f) x = -11.4f;
    if (x >  11.4f) x =  11.4f;
    if (z <  -8.3f) z =  -8.3f;
    if (z >   8.3f) z =   8.3f;
    outX = x;
    outZ = z;
}

// 1-to-1 cross-platform collision resolver matching public/chat/crystal_cave.js clampPosition()
static void clamp_cave_pos(float tx, float tz, float prevX, float prevZ, float& outX, float& outZ) {
    float x = tx;
    float z = tz;
    if (x < -38.8f) x = -38.8f;
    if (x >  38.8f) x =  38.8f;
    if (z < -28.8f) z = -28.8f;
    if (z >  28.8f) z =  28.8f;

    // 1. Free walking on the Crystal Lake fishing dock
    if (is_on_cave_dock(x, z)) {
        outX = x;
        outZ = z;
        return;
    }

    // 2. Keep out of recessed Crystal Lake (cx=19, cz=10, rx=5.4, rz=5.6)
    const float cx = 19.0f, cz = 10.0f, rx = 5.4f, rz = 5.6f;
    float ldx = x - cx;
    float ldz = z - cz;
    float lang = atan2f(ldz, ldx);
    float lm = 1.0f + 0.06f * sinf(lang * 2.0f + 0.4f) + 0.04f * cosf(lang * 3.0f - 0.5f);
    float erx = rx * lm + 0.34f;
    float erz = rz * lm + 0.34f;
    float lu = hypotf(ldx / erx, ldz / erz);
    if (lu < 1.0f) {
        if (is_on_cave_dock(prevX, prevZ)) {
            if (x < CDOCK_MIN_X + 0.08f) x = CDOCK_MIN_X + 0.08f;
            if (x > CDOCK_MAX_X)         x = CDOCK_MAX_X;
            if (z < CDOCK_MIN_Z + 0.10f) z = CDOCK_MIN_Z + 0.10f;
            if (z > CDOCK_MAX_Z - 0.10f) z = CDOCK_MAX_Z - 0.10f;
            outX = x;
            outZ = z;
            return;
        }
        if (lu < 0.001f) {
            x = cx + erx;
            z = cz;
        } else {
            x = cx + ldx / lu;
            z = cz + ldz / lu;
        }
    }

    // 3. Capsule-union S-path clamping across all 28 spine segments
    float bestSigned = 1e9f;
    float bestQx = 30.8f, bestQz = -20.0f, bestR = 3.5f;
    for (int i = 0; i < NUM_CAVE_NODES - 1; i++) {
        const CavePathNode& a = CAVE_S_PATH[i];
        const CavePathNode& b = CAVE_S_PATH[i + 1];
        float sdx = b.x - a.x;
        float sdz = b.z - a.z;
        float lenSq = sdx * sdx + sdz * sdz;
        float t = 0.0f;
        if (lenSq > 1e-6f) {
            t = ((x - a.x) * sdx + (z - a.z) * sdz) / lenSq;
            if (t < 0.0f) t = 0.0f;
            else if (t > 1.0f) t = 1.0f;
        }
        float qx = a.x + sdx * t;
        float qz = a.z + sdz * t;
        float r  = a.r + (b.r - a.r) * t;
        float signedD = hypotf(x - qx, z - qz) - r;
        if (signedD < bestSigned) {
            bestSigned = signedD;
            bestQx = qx;
            bestQz = qz;
            bestR = r;
        }
    }
    if (bestSigned > 0.0f) {
        float dx = x - bestQx;
        float dz = z - bestQz;
        float dist = hypotf(dx, dz);
        if (dist < 1e-5f) {
            x = bestQx;
            z = bestQz;
        } else {
            float clampedR = bestR - 0.04f;
            if (clampedR < 0.1f) clampedR = 0.1f;
            x = bestQx + (dx / dist) * clampedR;
            z = bestQz + (dz / dist) * clampedR;
        }
    }

    outX = x;
    outZ = z;
}

// 1-to-1 cross-platform collision resolver matching public/chat/world.js clampToRoom("aurora_lake")
static void clamp_aurora_pos(float tx, float tz, float prevX, float prevZ, float& outX, float& outZ) {
    float x = tx;
    float z = tz;
    if (x < -11.4f) x = -11.4f;
    if (x >  11.4f) x =  11.4f;
    if (z <  -8.3f) z =  -8.3f;
    if (z >   8.3f) z =   8.3f;

    const float cx = -1.8f, cz = 0.0f, rx = 5.15f, rz = 4.15f;
    float dx = x - cx;
    float dz = z - cz;
    float ang = atan2f(dz, dx);
    float m = 1.0f + 0.08f * sinf(ang * 2.0f + 0.5f) + 0.05f * cosf(ang * 3.0f);
    float erx = rx * m + 0.30f;
    float erz = rz * m + 0.30f;
    float u = hypotf(dx / erx, dz / erz);
    if (u < 1.0f) {
        if (is_on_aurora_dock(x, z)) {
            // Walkable Aurora Timber Fishing Dock
        } else if (is_on_aurora_dock(prevX, prevZ)) {
            if (x < ADOCK_MIN_X + 0.06f) x = ADOCK_MIN_X + 0.06f;
            if (x > ADOCK_MAX_X)         x = ADOCK_MAX_X;
            if (z < ADOCK_MIN_Z + 0.08f) z = ADOCK_MIN_Z + 0.08f;
            if (z > ADOCK_MAX_Z - 0.08f) z = ADOCK_MAX_Z - 0.08f;
        } else if (u < 0.001f) {
            x = cx + erx;
            z = cz;
        } else {
            x = cx + dx / u;
            z = cz + dz / u;
        }
    }

    if (x < -11.4f) x = -11.4f;
    if (x >  11.4f) x =  11.4f;
    if (z <  -8.3f) z =  -8.3f;
    if (z >   8.3f) z =   8.3f;
    outX = x;
    outZ = z;
}

// 1-to-1 cross-platform collision resolver matching public/chat/world.js clampToRoom("general")
static void clamp_plaza_pos(float tx, float tz, float prevX, float prevZ, float& outX, float& outZ) {
    float x = tx;
    float z = tz;
    if (x < -13.4f) x = -13.4f;
    if (x >  13.4f) x =  13.4f;
    if (z <  -9.3f) z =  -9.3f;
    if (z >   9.3f) z =   9.3f;

    // 1. Central Fountain basin (r = 2.75m, smooth radial push)
    float fDist = hypotf(x, z);
    if (fDist < 2.75f) {
        float ang = (fDist > 0.01f) ? atan2f(z, x) : 1.5707963f;
        x = cosf(ang) * 2.75f;
        z = sinf(ang) * 2.75f;
    }

    // 2. Recessed organic round lakes (NW Lagoon & East Crystal Cove) + NW Timber Pier
    bool wasOnPier = is_on_pier(prevX, prevZ);
    for (int i = 0; i < 2; i++) {
        float cx = (i == 0) ? -10.4f : 10.6f;
        float cz = (i == 0) ?  -6.0f :  1.5f;
        float rx = (i == 0) ?  2.85f : 2.15f;
        float rz = (i == 0) ?  2.28f : 2.00f;

        float dx = x - cx;
        float dz = z - cz;
        float ang = atan2f(dz, dx);
        float m = (i == 0)
            ? (1.0f + 0.11f * sinf(ang * 2.0f + 0.4f) + 0.06f * cosf(ang * 3.0f - 0.8f))
            : (1.0f + 0.10f * cosf(ang * 2.0f + 0.3f) + 0.06f * sinf(ang * 3.0f));
        float erx = rx * m + 0.30f;
        float erz = rz * m + 0.30f;
        float u = hypotf(dx / erx, dz / erz);
        if (u < 1.0f) {
            if (i == 0) {
                if (is_on_pier(x, z)) continue;
                if (wasOnPier) {
                    float lx, lz;
                    to_pier_local(x, z, lx, lz);
                    float maxLx = PIER_HALF_X - 0.08f;
                    float maxLz = PIER_HALF_Z - 0.10f;
                    if (lx < -maxLx) lx = -maxLx;
                    if (lx >  maxLx) lx =  maxLx;
                    if (lz < -maxLz) lz = -maxLz;
                    if (lz >  maxLz) lz =  maxLz;
                    from_pier_local(lx, lz, x, z);
                    continue;
                }
            }
            if (u < 0.001f) {
                x = cx + erx;
                z = cz;
            } else {
                x = cx + dx / u;
                z = cz + dz / u;
            }
        }
    }

    // 3. Garrick's hot Blacksmith Forge Hearth (x < -11.2, |z - 2.8| < 1.3)
    if (x < -11.2f && fabsf(z - 2.8f) < 1.3f) {
        if (prevX >= -11.2f) {
            x = -11.2f;
        } else if (fabsf(prevZ - 2.8f) >= 1.3f) {
            z = 2.8f + (prevZ >= 2.8f ? 1.3f : -1.3f);
        } else {
            float pushEast = -11.2f - x;
            float pushSide = 1.3f - fabsf(z - 2.8f);
            if (pushEast <= pushSide) x = -11.2f;
            else z = 2.8f + (z >= 2.8f ? 1.3f : -1.3f);
        }
    }

    if (x < -13.4f) x = -13.4f;
    if (x >  13.4f) x =  13.4f;
    if (z <  -9.3f) z =  -9.3f;
    if (z >   9.3f) z =   9.3f;
    outX = x;
    outZ = z;
}

static void clamp_active_zone_pos(float tx, float tz, float prevX, float prevZ, float& outX, float& outZ) {
    if (g_zone == ZONE_MEADOW) {
        clamp_meadow_pos(tx, tz, outX, outZ);
    } else if (g_zone == ZONE_CAVE) {
        clamp_cave_pos(tx, tz, prevX, prevZ, outX, outZ);
    } else if (g_zone == ZONE_AURORA) {
        clamp_aurora_pos(tx, tz, prevX, prevZ, outX, outZ);
    } else {
        clamp_plaza_pos(tx, tz, prevX, prevZ, outX, outZ);
    }
}

static s16 yaw_from_vec(float dx, float dz) {
    return (s16)(atan2f(dx, dz) * (16384.0f / 3.14159265f));
}

static inline s16 step_angle_15(s16 cur, s16 target, int shift) {
    int d = (target - cur) & 0x7FFF;
    if (d >= 16384) d -= 32768;
    int step = d >> shift;
    if (step == 0 && d != 0) step = (d > 0) ? 1 : -1;
    return (s16)((cur + step) & 0x7FFF);
}

static void send_self_move(bool isFinal) {
    if (g_zoneTransitionPending) return;
    int x100 = (int)lroundf(g_selfX * 100.0f);
    int z100 = (int)lroundf(g_selfZ * 100.0f);
    net_send_line("WMOVE|%d|%d|%d|%d", x100, z100, isFinal ? 1 : 0, g_zone);
}

static void update_camera_basis() {
    float fy = CAM_TGT_Y - CAM_EYE_Y;
    float fz = -CAM_EYE_DZ;
    float fl = hypotf(fy, fz);
    g_camFwdY = fy / fl;
    g_camFwdZ = fz / fl;
    g_camUpY = -g_camFwdZ;
    g_camUpZ = g_camFwdY;
    g_tanHalfFovY = tanf(CAM_FOVY_DEG * 0.5f * 3.14159265f / 180.0f);
}

static bool project_to_screen(float x3d, float y3d, float z3d, int& sx, int& sy) {
    float dx = x3d - g_camX;
    float dy = y3d - CAM_EYE_Y;
    float dz = z3d - (g_camZ + CAM_EYE_DZ);
    float depth = dy * g_camFwdY + dz * g_camFwdZ;
    if (depth < 2.0f || depth > 95.0f) return false;
    float vy = dy * g_camUpY + dz * g_camUpZ;
    float ndcX = dx / (depth * g_tanHalfFovY * CAM_ASPECT);
    float ndcY = vy / (depth * g_tanHalfFovY);
    sx = (int)((ndcX * 0.5f + 0.5f) * 256.0f);
    sy = (int)((0.5f - ndcY * 0.5f) * 192.0f);
    return sx >= -16 && sx <= 272 && sy >= 0 && sy <= 192;
}

static void con_put_tag_char(PrintConsole* con, int x, int y, char c, u8 pal) {
    if (!con || !con->fontBgMap || x < 0 || x >= 32 || y < 1 || y > 20) return;
    unsigned char uc = (unsigned char)c;
    if (uc < 32 || uc > 126) uc = ' ';
    u16 tile = (u16)(uc + con->fontCharOffset - con->font.asciiOffset);
    volatile u16* map = con->fontBgMap;
    map[y * 32 + x] = (u16)(((pal & 0xF) << 12) | (tile & 0x3FF));
}

static void clear_top_playfield_text(PrintConsole* con) {
    if (!con || !con->fontBgMap) return;
    u16 blank = (u16)((15 << 12) | ((' ' + con->fontCharOffset - con->font.asciiOffset) & 0x3FF));
    volatile u16* map = con->fontBgMap;
    for (int y = 1; y <= 20; y++) {
        for (int x = 0; x < 32; x++) {
            map[y * 32 + x] = blank;
        }
    }
}

static void draw_nametag(PrintConsole* con, int sx, int sy, const char* text, u8 ansiColor) {
    if (!con || !text || !text[0]) return;
    int row = (sy - 6) / 8;
    if (row < 1 || row > 20) return;
    int len = (int)strlen(text);
    if (len > 12) len = 12;
    int startX = (sx / 8) - (len / 2);
    if (startX < 0) startX = 0;
    if (startX + len > 32) startX = 32 - len;
    u8 pal = (ansiColor == 7) ? 15 : ansiColor;
    for (int i = 0; i < len; i++) {
        con_put_tag_char(con, startX + i, row, text[i], pal);
    }
}

static void rebuild_ground_grid_for_zone() {
    float hw = 14.2f, hd = 10.2f;
    int sub = 4;
    if (g_zone == ZONE_CAVE) {
        hw = 40.0f;
        hd = 30.0f;
        sub = 8; // 8x8 subdivided grid across 80x60 cavern (all v16 coords in [-6.75, +6.75])
    } else if (g_zone == ZONE_AURORA || g_zone == ZONE_MEADOW) {
        hw = 12.0f;
        hd = 9.0f;
        sub = 4;
    }
    g_groundSub = sub;
    for (int i = 0; i <= sub; i++) {
        float fx = (-hw + (2.0f * hw * i) / sub) * M2U;
        float fz = (-hd + (2.0f * hd * i) / sub) * M2U;
        g_groundVx[i] = floattov16(fx / 8.0f);
        g_groundVz[i] = floattov16(fz / 8.0f);
        int uv = (i == sub) ? 255 : (i * (256 / sub));
        g_groundU[i] = inttot16(uv);
        g_groundV[i] = inttot16(uv);
    }
}

static void apply_zone_graphics() {
    if (!g_inited) return;
    // Swap single 64KB 256x256 ground texture slot in VRAM_D between all 4 zones
    int texIdx = TEX_PLAZA_GROUND;
    if (g_zone == ZONE_MEADOW) texIdx = TEX_MEADOW_GROUND;
    else if (g_zone == ZONE_CAVE) texIdx = TEX_CAVE_GROUND;
    else if (g_zone == ZONE_AURORA) texIdx = TEX_AURORA_GROUND;

    const PlazaTerrainDef& gt = PLAZA_TERRAINS[texIdx];
    int param = TEXGEN_OFF | (gt.c0 ? GL_TEXTURE_COLOR0_TRANSPARENT : 0);
    glBindTexture(0, g_groundTexId);
    glTexImage2D(0, 0, nitro_fmt_to_gl(gt.fmt), size_to_gl_enum(gt.w), size_to_gl_enum(gt.h), 0, param,
                 PLAZA_TER_TEX_BLOB + gt.texOffset);
    glColorTableEXT(0, 0, gt.palCount, 0, 0, PLAZA_TER_PAL_BLOB + gt.palOffset);

    if (g_zone == ZONE_MEADOW) {
        glClearColor(19, 26, 30, 31); // Sunlit sky blue (#9bd6f0) matching Blossom Meadow
        glLight(0, RGB15(31, 29, 25), floattov10(-0.35f), floattov10(-0.82f), floattov10(-0.45f));
        glLight(1, RGB15(24, 23, 21), floattov10(0.30f),  floattov10(-0.60f), floattov10(0.74f));
        rebuild_face_texture(1, FLORA_NPC.avatar);
    } else if (g_zone == ZONE_CAVE) {
        glClearColor(1, 0, 2, 31); // Subterranean indigo-black cave sky (#05030d)
        glLight(0, RGB15(21, 20, 29), floattov10(-0.35f), floattov10(-0.82f), floattov10(-0.45f));
        glLight(1, RGB15(13, 12, 20), floattov10(0.30f),  floattov10(-0.60f), floattov10(0.74f));
        rebuild_face_texture(1, VAEL_NPC.avatar);
    } else if (g_zone == ZONE_AURORA) {
        glClearColor(1, 4, 7, 31); // Arctic midnight-teal aurora sky
        glLight(0, RGB15(26, 29, 30), floattov10(-0.35f), floattov10(-0.82f), floattov10(-0.45f));
        glLight(1, RGB15(13, 18, 21), floattov10(0.30f),  floattov10(-0.60f), floattov10(0.74f));
        rebuild_face_texture(1, MOCHI_NPC.avatar);
    } else {
        glClearColor(3, 3, 7, 31); // Deep twilight indigo sky (#181838)
        glLight(0, RGB15(30, 30, 28), floattov10(-0.35f), floattov10(-0.82f), floattov10(-0.45f));
        glLight(1, RGB15(15, 16, 19), floattov10(0.30f),  floattov10(-0.60f), floattov10(0.74f));
        rebuild_face_texture(1, PLAZA_NPCS[0].avatar);
    }
    rebuild_ground_grid_for_zone();
}

static void upload_all_3d_textures() {
    // 1. Single shared 256x256 8bpp ground texture (64KB in VRAM_D; swapped per zone)
    glGenTextures(1, &g_groundTexId);
    {
        const PlazaTerrainDef& gt = PLAZA_TERRAINS[TEX_PLAZA_GROUND];
        int param = TEXGEN_OFF | (gt.c0 ? GL_TEXTURE_COLOR0_TRANSPARENT : 0);
        glBindTexture(0, g_groundTexId);
        glTexImage2D(0, 0, nitro_fmt_to_gl(gt.fmt), size_to_gl_enum(gt.w), size_to_gl_enum(gt.h), 0, param,
                     PLAZA_TER_TEX_BLOB + gt.texOffset);
        glColorTableEXT(0, 0, gt.palCount, 0, 0, PLAZA_TER_PAL_BLOB + gt.palOffset);
    }

    // 2. Permanent 32x32 4bpp repeating water & pier textures (2,048 B in VRAM_D)
    static const int SMALL_TEX_IDS[4] = {
        TEX_WATER_LAGOON, TEX_WATER_COVE, TEX_WATER_AURORA, TEX_PIER_WOOD
    };
    glGenTextures(4, g_smallTexIds);
    for (int i = 0; i < 4; i++) {
        const PlazaTerrainDef& t = PLAZA_TERRAINS[SMALL_TEX_IDS[i]];
        int param = TEXGEN_OFF | GL_TEXTURE_WRAP_S | GL_TEXTURE_WRAP_T;
        if (t.c0) param |= GL_TEXTURE_COLOR0_TRANSPARENT;
        glBindTexture(0, g_smallTexIds[i]);
        glTexImage2D(0, 0, nitro_fmt_to_gl(t.fmt), size_to_gl_enum(t.w), size_to_gl_enum(t.h), 0, param,
                     PLAZA_TER_TEX_BLOB + t.texOffset);
        glColorTableEXT(0, 0, t.palCount, 0, 0, PLAZA_TER_PAL_BLOB + t.palOffset);
    }

    // 3. Allocate 18 dynamic 32x32 4bpp face textures (9,216 B in VRAM_D)
    glGenTextures(MAX_CHARS, g_charFaceTexIds);
}

static void init_scene_caches() {
    rebuild_ground_grid_for_zone();

    // Precompute 24-segment organic round lake fans & basin walls (scaled / 8) for all 4 lakes
    for (int l = 0; l < 4; l++) {
        const PlazaLakeContour& src = PLAZA_LAKE_CONTOURS[l];
        CachedLake& dst = g_cachedLakes[l];
        dst.cx = floattov16((src.cx * M2U) / 8.0f);
        dst.cz = floattov16((src.cz * M2U) / 8.0f);
        dst.cu = inttot16(16);
        dst.cv = inttot16(16);
        float uvScale = (l >= 2) ? 5.2f : 7.5f;
        for (int i = 0; i < PLAZA_LAKE_SEGS; i++) {
            float dx = src.px[i] - src.cx;
            float dz = src.pz[i] - src.cz;
            dst.px[i] = floattov16((src.px[i] * M2U) / 8.0f);
            dst.pz[i] = floattov16((src.pz[i] * M2U) / 8.0f);
            dst.pu[i] = inttot16((int)lroundf(16.0f + dx * uvScale));
            dst.pv[i] = inttot16((int)lroundf(16.0f + dz * uvScale));
        }
    }

    // Precompute fixed-point landmark transforms (landmarks compiled with inv_scale = 1/4)
    g_lmBaseScaleF = floattof32(4.0f * M2U);
    for (int i = 0; i < NUM_LM_INSTS; i++) {
        const LandmarkInstance& inst = PLAZA_LM_INSTS[i];
        CachedLm& cl = g_cachedLms[i];
        cl.lmId = inst.lmId;
        cl.rotY = inst.rotY;
        cl.x3f = floattof32(inst.xm * M2U);
        cl.y3f = floattof32(inst.y * M2U);
        cl.z3f = floattof32(inst.zm * M2U);
        cl.sf  = floattof32(4.0f * M2U * inst.scale);
    }
    for (int i = 0; i < NUM_AURORA_LM_INSTS; i++) {
        const LandmarkInstance& inst = AURORA_LM_INSTS[i];
        CachedLm& cl = g_cachedAuroraLms[i];
        cl.lmId = inst.lmId;
        cl.rotY = inst.rotY;
        cl.x3f = floattof32(inst.xm * M2U);
        cl.y3f = floattof32(inst.y * M2U);
        cl.z3f = floattof32(inst.zm * M2U);
        cl.sf  = floattof32(4.0f * M2U * inst.scale);
    }
    for (int i = 0; i < NUM_CAVE_LM_INSTS; i++) {
        const LandmarkInstance& inst = CAVE_LM_INSTS[i];
        CachedLm& cl = g_cachedCaveLms[i];
        cl.lmId = inst.lmId;
        cl.rotY = inst.rotY;
        cl.x3f = floattof32(inst.xm * M2U);
        cl.y3f = floattof32(inst.y * M2U);
        cl.z3f = floattof32(inst.zm * M2U);
        cl.sf  = floattof32(4.0f * M2U * inst.scale);
    }
    for (int i = 0; i < NUM_MEADOW_LM_INSTS; i++) {
        const LandmarkInstance& inst = MEADOW_LM_INSTS[i];
        CachedLm& cl = g_cachedMeadowLms[i];
        cl.lmId = inst.lmId;
        cl.rotY = inst.rotY;
        cl.x3f = floattof32(inst.xm * M2U);
        cl.y3f = floattof32(inst.y * M2U);
        cl.z3f = floattof32(inst.zm * M2U);
        cl.sf  = floattof32(4.0f * M2U * inst.scale);
    }

    g_pierXF32 = floattof32(PIER_X * M2U);
    g_pierZF32 = floattof32(PIER_Z * M2U);
    g_adockXF32 = floattof32(ADOCK_CX * M2U);
    g_adockZF32 = floattof32(ADOCK_CZ * M2U);
    g_cdockXF32 = floattof32(CDOCK_CX * M2U);
    g_cdockZF32 = floattof32(CDOCK_CZ * M2U);
}

void world_init() {
    if (g_inited) return;
    vramSetBankD(VRAM_D_TEXTURE); // VRAM_D_TEXTURE_SLOT3 (matches libnds glTexImage2D 0x06860000 -> Slot 3)
    vramSetBankE(VRAM_E_TEX_PALETTE);

    glInit();
    glEnable(GL_TEXTURE_2D);
    glEnable(GL_ANTIALIAS);
    glEnable(GL_BLEND);

    glClearColor(3, 3, 7, 31); // Deep twilight indigo sky (#181838) matching hreniuc.net Plaza
    glClearPolyID(63);
    glClearDepth(0x7FFF);
    glViewport(0, 0, 255, 191);

    glLight(0, RGB15(30, 30, 28), floattov10(-0.35f), floattov10(-0.82f), floattov10(-0.45f));
    glLight(1, RGB15(15, 16, 19), floattov10(0.30f),  floattov10(-0.60f), floattov10(0.74f));
    glLight(2, RGB15(29, 26, 18), floattov10(0.0f),   floattov10(-0.50f), floattov10(-0.86f));
    glLight(3, RGB15(29, 26, 18), floattov10(0.0f),   floattov10(-0.50f), floattov10(-0.86f));

    upload_all_3d_textures();
    update_camera_basis();
    init_scene_caches();

    memset(g_remotes, 0, sizeof(g_remotes));
    g_camX = g_selfX * M2U;
    g_camZ = g_selfZ * M2U;
    g_inited = true;

    // Upload initial face textures for self + all 5 Plaza NPCs + blank fallback remotes
    rebuild_face_texture(0, g_selfAvatar);
    for (int i = 0; i < NUM_NPCS; i++) {
        g_npcYaw[i] = PLAZA_NPCS[i].defaultYaw;
        rebuild_face_texture(1 + i, PLAZA_NPCS[i].avatar);
    }
    AvatarConfig blank = g_selfAvatar;
    for (int i = 0; i < MAX_REMOTES; i++) {
        rebuild_face_texture(1 + NUM_NPCS + i, blank);
    }

    REG_DISPCNT &= ~DISPLAY_BG0_ACTIVE;
}

void world_enter(int bg2Id) {
    (void)bg2Id;
    if (!g_inited) world_init();
    g_active = true;
    REG_BG0CNT = (REG_BG0CNT & ~3) | BG_PRIORITY_2;
    REG_DISPCNT |= DISPLAY_BG0_ACTIVE;
}

void world_exit() {
    if (!g_active) return;
    g_active = false;
    REG_DISPCNT &= ~DISPLAY_BG0_ACTIVE;
}

bool world_is_active() {
    return g_active;
}

void world_set_zone(int zoneId) {
    int nextZone = ZONE_PLAZA;
    if (zoneId == ZONE_MEADOW) nextZone = ZONE_MEADOW;
    else if (zoneId == ZONE_CAVE) nextZone = ZONE_CAVE;
    else if (zoneId == ZONE_AURORA) nextZone = ZONE_AURORA;

    bool changed = (nextZone != g_zone);
    g_zone = nextZone;
    g_zoneCooldown = 90;
    g_zoneTransitionPending = false;
    if (changed) {
        g_selfFishing = false;
        g_selfSpawnedOnce = false;
        g_wasMoving = false;
        world_clear_players();
        apply_zone_graphics();
    }
}

void world_set_veins_mask(u8 readyMask) {
    g_veinsReadyMask = readyMask & 0x07u;
}

void world_clear_players() {
    for (int i = 0; i < MAX_REMOTES; i++) {
        g_remotes[i].active = false;
        g_remotes[i].user[0] = '\0';
        g_remotes[i].hasCustomAvatar = false;
    }
}

void world_set_self(int x100, int z100, bool force) {
    if (force) g_zoneTransitionPending = false;
    if (!force && g_selfSpawnedOnce && g_selfIdleFrames < 20) return;
    float nx = x100 / 100.0f;
    float nz = z100 / 100.0f;
    clamp_active_zone_pos(nx, nz, nx, nz, g_selfX, g_selfZ);
    if (!g_selfSpawnedOnce || force) {
        g_camX = g_selfX * M2U;
        g_camZ = g_selfZ * M2U;
    }
    g_selfSpawnedOnce = true;
}

static int find_remote(const char* user) {
    if (!user || !user[0]) return -1;
    for (int i = 0; i < MAX_REMOTES; i++) {
        if (g_remotes[i].active && strcasecmp(g_remotes[i].user, user) == 0) {
            return i;
        }
    }
    return -1;
}

void world_upsert_player(const char* user, int x100, int z100, u32 rgb24) {
    if (!user || !user[0]) return;
    int idx = find_remote(user);
    if (idx < 0) {
        for (int i = 0; i < MAX_REMOTES; i++) {
            if (!g_remotes[i].active) { idx = i; break; }
        }
        if (idx < 0) return;
        RemotePlayer& rp = g_remotes[idx];
        memset(&rp, 0, sizeof(RemotePlayer));
        rp.active = true;
        strncpy(rp.user, user, sizeof(rp.user) - 1);
        rp.x = rp.tx = x100 / 100.0f;
        rp.z = rp.tz = z100 / 100.0f;
        rp.yaw = rp.targetYaw = 0;
        rp.avatar = make_fallback_avatar(user, rgb24);
        rp.hasCustomAvatar = false;
        rebuild_face_texture(1 + NUM_NPCS + idx, rp.avatar);
    } else {
        RemotePlayer& rp = g_remotes[idx];
        rp.tx = x100 / 100.0f;
        rp.tz = z100 / 100.0f;
        if (rgb24) rp.avatar.accentRgb = rgb24 & 0xFFFFFFu;
    }
}

void world_move_player(const char* user, int x100, int z100) {
    int idx = find_remote(user);
    if (idx < 0) {
        world_upsert_player(user, x100, z100, 0xbb86fc);
        return;
    }
    g_remotes[idx].tx = x100 / 100.0f;
    g_remotes[idx].tz = z100 / 100.0f;
}

void world_remove_player(const char* user) {
    int idx = find_remote(user);
    if (idx >= 0) {
        g_remotes[idx].active = false;
        g_remotes[idx].user[0] = '\0';
        g_remotes[idx].hasCustomAvatar = false;
    }
}

void world_set_avatar(const char* targetUser, const AvatarConfig& cfg) {
    if (!targetUser || !targetUser[0]) return;
    if (strcmp(targetUser, "*self*") == 0) {
        g_selfAvatar = cfg;
        rebuild_face_texture(0, g_selfAvatar);
        return;
    }
    int idx = find_remote(targetUser);
    if (idx >= 0) {
        g_remotes[idx].avatar = cfg;
        g_remotes[idx].hasCustomAvatar = true;
        rebuild_face_texture(1 + NUM_NPCS + idx, g_remotes[idx].avatar);
    }
}

void world_set_fishing(bool active, int yaw1000) {
    g_selfFishing = active;
    if (active && yaw1000 != 0) {
        g_selfTargetYaw = (s16)((int)lroundf((yaw1000 / 1000.0f) * (16384.0f / 3.14159265f)) & 0x7FFF);
    }
}

static void interact_nearest() {
    const char* msg = NULL;
    const char* actKey = NULL;
    u8 col = 6;

    if (g_zone == ZONE_MEADOW) {
        if (hypotf(g_selfX - FLORA_NPC.x, g_selfZ - FLORA_NPC.z) < 3.4f) {
            msg = FLORA_NPC.dialogue;
            actKey = FLORA_NPC.name;
            col = FLORA_NPC.color;
        } else if (fabsf(g_selfX) <= 2.2f && g_selfZ <= -6.8f) {
            msg = "North Fog: Return to Plaza";
            col = 6;
        } else if (fabsf(g_selfX) <= 2.2f && g_selfZ >= 6.8f) {
            msg = "South Gate: Maplewood (Soon)";
            col = 3;
        }
    } else if (g_zone == ZONE_CAVE) {
        // 1. Check the 3 harvestable Iron Ore Veins (exact server.js radius <= 4.2m; prompt at 3.8m)
        float bestVeinDist = 3.8f;
        for (int i = 0; i < NUM_IRON_VEINS; i++) {
            float d = hypotf(g_selfX - IRON_VEINS[i].x, g_selfZ - IRON_VEINS[i].z);
            if (d < bestVeinDist) {
                bestVeinDist = d;
                bool ready = (g_veinsReadyMask & (1u << i)) != 0;
                msg = ready ? "Mining Iron Vein..." : "Iron Vein depleted (60m cd)";
                actKey = IRON_VEINS[i].id;
                col = ready ? 2 : 3;
            }
        }
        // 2. Check Vael lakeside NPC / dock / portals
        if (!msg) {
            if (hypotf(g_selfX - VAEL_NPC.x, g_selfZ - VAEL_NPC.z) < 3.6f) {
                msg = VAEL_NPC.dialogue;
                actKey = VAEL_NPC.name;
                col = VAEL_NPC.color;
            } else if (is_on_cave_dock(g_selfX, g_selfZ)) {
                msg = "Crystal Dock: Cast Rod to fish!";
                col = 6;
            } else if (g_selfX >= 32.0f && fabsf(g_selfZ + 20.0f) <= 3.0f) {
                msg = "East Fog: Walk east to Aurora";
                col = 6;
            } else if (g_selfX <= -30.5f && fabsf(g_selfZ - 20.0f) <= 3.2f) {
                msg = "Crystal Sanctum Arch (Sealed)";
                col = 5;
            }
        }
    } else if (g_zone == ZONE_AURORA) {
        // 1. Check Mochi at (7.45, -6.15) within 3.2m
        if (hypotf(g_selfX - MOCHI_NPC.x, g_selfZ - MOCHI_NPC.z) < 3.2f) {
            msg = MOCHI_NPC.dialogue;
            actKey = MOCHI_NPC.name;
            col = MOCHI_NPC.color;
        } else if (g_selfX <= -8.6f && fabsf(g_selfZ) <= 2.2f) {
            msg = "West Cave: Walk west to Cave";
            col = 5;
        } else if (g_selfX >= 9.6f && fabsf(g_selfZ) <= 2.2f) {
            msg = "East Fog: Walk east to Plaza";
            col = 6;
        } else if (is_on_aurora_dock(g_selfX, g_selfZ)) {
            msg = "Aurora Dock: Cast Rod (+15%!)";
            col = 6;
        }
    } else {
        float bestDist = 3.4f;
        // 1. Check Quantum Engine at (4.8, -6.2) within exact web radius 3.4m
        float qeDist = hypotf(g_selfX - QE_X, g_selfZ - QE_Z);
        if (qeDist < QE_INTERACT_RADIUS && qeDist < bestDist) {
            bestDist = qeDist;
            msg = "Quantum Engine: Merge Eggs!";
            actKey = "quantum_engine";
            col = 5;
        }

        // 2. Check Plaza NPCs (within 2.9m)
        for (int i = 0; i < NUM_NPCS; i++) {
            float dist = hypotf(g_selfX - PLAZA_NPCS[i].x, g_selfZ - PLAZA_NPCS[i].z);
            if (dist < 2.9f && dist < bestDist) {
                bestDist = dist;
                msg = PLAZA_NPCS[i].dialogue;
                actKey = PLAZA_NPCS[i].name;
                col = PLAZA_NPCS[i].color;
            }
        }
        if (!msg) {
            if (g_selfX <= -11.5f && fabsf(g_selfZ + 2.85f) <= 2.0f) { msg = "West Fog: Aurora Lake (Lv20)"; col = 6; }
            else if (fabsf(g_selfX) <= 2.2f && g_selfZ >= 7.2f) { msg = "South Fog: Blossom Meadow (Lv5)"; col = 5; }
            else if (hypotf(g_selfX, g_selfZ + 7.6f) < 2.8f) { msg = "North Gate: Home Portal"; col = 5; }
            else if (is_on_pier(g_selfX, g_selfZ)) { msg = "NW Pier: Use Rod to fish!"; col = 6; }
            else if (hypotf(g_selfX, g_selfZ) < 3.4f) { msg = "Hreniuc Plaza Fountain"; col = 4; }
        }
    }
    if (msg) {
        sfx_play("CLICK");
        sdui_set_status_line(msg, col);
        if (actKey) {
            net_send_line("WACT|%s", actKey);
        }
    }
}

void world_update(u32 keysDownMask, u32 keysHeldMask, int bg2Id, PrintConsole* topCon) {
    (void)bg2Id;
    if (!g_active) return;

    if (g_zoneCooldown > 0) {
        g_zoneCooldown--;
        if (g_zoneCooldown == 0) g_zoneTransitionPending = false;
    }

    float speed = (keysHeldMask & KEY_B) ? 0.125f : 0.075f;
    float dx = 0.0f, dz = 0.0f;
    if (keysHeldMask & KEY_LEFT)  dx -= speed;
    if (keysHeldMask & KEY_RIGHT) dx += speed;
    if (keysHeldMask & KEY_UP)    dz -= speed;
    if (keysHeldMask & KEY_DOWN)  dz += speed;

    if (dx != 0.0f && dz != 0.0f) {
        dx *= 0.7071f;
        dz *= 0.7071f;
    }

    g_selfMoving = (dx != 0.0f || dz != 0.0f);
    if (g_selfMoving) {
        bool cancelFish = g_selfFishing;
        if (g_selfFishing) g_selfFishing = false;

        g_selfIdleFrames = 0;
        g_selfTargetYaw = yaw_from_vec(dx, dz);
        clamp_active_zone_pos(g_selfX + dx, g_selfZ + dz, g_selfX, g_selfZ, g_selfX, g_selfZ);

        // Exact web walk-through Fog Trail triggers (world.js + crystal_cave.js)
        if (g_zoneCooldown == 0 && !g_zoneTransitionPending) {
            if (g_zone == ZONE_PLAZA && g_selfX <= -12.65f && fabsf(g_selfZ + 2.85f) <= 1.45f) {
                g_zoneCooldown = 90;
                g_zoneTransitionPending = true;
                sfx_play("CLICK");
                net_send_line("WZONE|aurora_lake|960|0");
            } else if (g_zone == ZONE_AURORA && g_selfX >= 10.65f && fabsf(g_selfZ) <= 1.55f) {
                g_zoneCooldown = 90;
                g_zoneTransitionPending = true;
                sfx_play("CLICK");
                net_send_line("WZONE|general|-1140|-285");
            } else if (g_zone == ZONE_AURORA && g_selfX <= -9.85f && fabsf(g_selfZ) <= 1.55f) {
                g_zoneCooldown = 90;
                g_zoneTransitionPending = true;
                sfx_play("CLICK");
                net_send_line("WZONE|crystal_cave|3280|-2000");
            } else if (g_zone == ZONE_CAVE && g_selfX >= 33.8f && fabsf(g_selfZ + 20.0f) <= 2.5f) {
                g_zoneCooldown = 90;
                g_zoneTransitionPending = true;
                sfx_play("CLICK");
                net_send_line("WZONE|aurora_lake|-950|0");
            } else if (g_zone == ZONE_PLAZA && fabsf(g_selfX) <= 1.65f && g_selfZ >= 8.55f) {
                g_zoneCooldown = 90;
                g_zoneTransitionPending = true;
                sfx_play("CLICK");
                net_send_line("WZONE|blossom_meadow|0|-680");
            } else if (g_zone == ZONE_MEADOW && fabsf(g_selfX) <= 1.65f && g_selfZ <= -7.65f) {
                g_zoneCooldown = 90;
                g_zoneTransitionPending = true;
                sfx_play("CLICK");
                net_send_line("WZONE|general|0|760");
            }
        }

        g_selfWalkPhase = (u16)(g_selfWalkPhase + ((keysHeldMask & KEY_B) ? 1450 : 1050));
        if (cancelFish || ++g_moveSendTimer >= 7) {
            g_moveSendTimer = 0;
            send_self_move(false);
        }
    } else {
        if (g_selfIdleFrames < 1000) g_selfIdleFrames++;
        g_selfWalkPhase = (u16)(g_selfWalkPhase - (s16)g_selfWalkPhase / 4);
        if (g_wasMoving) {
            send_self_move(true);
            g_moveSendTimer = 0;
        }
    }
    g_selfYaw = step_angle_15(g_selfYaw, g_selfTargetYaw, 2);
    g_wasMoving = g_selfMoving;

    if (keysDownMask & KEY_A) {
        interact_nearest();
    }

    // Smooth NPC gaze toward player when close
    if (g_zone == ZONE_MEADOW) {
        float ndx = g_selfX - FLORA_NPC.x;
        float ndz = g_selfZ - FLORA_NPC.z;
        s16 target = (hypotf(ndx, ndz) < 3.6f) ? yaw_from_vec(ndx, ndz) : FLORA_NPC.defaultYaw;
        g_floraYaw = step_angle_15(g_floraYaw, target, 3);
    } else if (g_zone == ZONE_CAVE) {
        float ndx = g_selfX - VAEL_NPC.x;
        float ndz = g_selfZ - VAEL_NPC.z;
        s16 target = (hypotf(ndx, ndz) < 3.8f) ? yaw_from_vec(ndx, ndz) : VAEL_NPC.defaultYaw;
        g_vaelYaw = step_angle_15(g_vaelYaw, target, 3);
    } else if (g_zone == ZONE_AURORA) {
        float ndx = g_selfX - MOCHI_NPC.x;
        float ndz = g_selfZ - MOCHI_NPC.z;
        s16 target = (hypotf(ndx, ndz) < 3.6f) ? yaw_from_vec(ndx, ndz) : MOCHI_NPC.defaultYaw;
        g_mochiYaw = step_angle_15(g_mochiYaw, target, 3);
    } else {
        for (int i = 0; i < NUM_NPCS; i++) {
            float ndx = g_selfX - PLAZA_NPCS[i].x;
            float ndz = g_selfZ - PLAZA_NPCS[i].z;
            s16 target = (hypotf(ndx, ndz) < 3.4f) ? yaw_from_vec(ndx, ndz) : PLAZA_NPCS[i].defaultYaw;
            g_npcYaw[i] = step_angle_15(g_npcYaw[i], target, 3);
        }
    }

    // Smooth remote player interpolation + yaw
    for (int i = 0; i < MAX_REMOTES; i++) {
        RemotePlayer& rp = g_remotes[i];
        if (!rp.active) continue;
        float rdx = rp.tx - rp.x;
        float rdz = rp.tz - rp.z;
        float dist = hypotf(rdx, rdz);
        if (dist > 0.04f) {
            rp.moving = true;
            float step = (dist > 3.5f) ? dist : (dist * 0.22f);
            if (step < 0.04f) step = 0.04f;
            if (step > dist) step = dist;
            rp.x += (rdx / dist) * step;
            rp.z += (rdz / dist) * step;
            rp.targetYaw = yaw_from_vec(rdx, rdz);
            rp.walkPhase = (u16)(rp.walkPhase + 1050);
        } else {
            rp.moving = false;
            rp.x = rp.tx;
            rp.z = rp.tz;
            rp.walkPhase = (u16)(rp.walkPhase - (s16)rp.walkPhase / 4);
        }
        rp.yaw = step_angle_15(rp.yaw, rp.targetYaw, 2);
    }

    // Smooth camera follow framed for active island/cavern perimeter
    float camLimX = (g_zone == ZONE_CAVE) ? 48.0f : ((g_zone == ZONE_AURORA || g_zone == ZONE_MEADOW) ? 9.5f : 12.2f);
    float camLimZ = (g_zone == ZONE_CAVE) ? 35.0f : ((g_zone == ZONE_AURORA || g_zone == ZONE_MEADOW) ? 6.5f :  7.8f);
    float targetCamX = g_selfX * M2U;
    float targetCamZ = g_selfZ * M2U;
    if (targetCamX < -camLimX) targetCamX = -camLimX;
    if (targetCamX >  camLimX) targetCamX =  camLimX;
    if (targetCamZ < -camLimZ) targetCamZ = -camLimZ;
    if (targetCamZ >  camLimZ) targetCamZ =  camLimZ;
    g_camX += (targetCamX - g_camX) * 0.22f;
    g_camZ += (targetCamZ - g_camZ) * 0.22f;

    g_waterTick++;
    g_idlePhase = (u16)(g_idlePhase + 280);

    // Project & render floating nametags on BG3 (rows 1..20)
    clear_top_playfield_text(topCon);
    if (g_zone == ZONE_MEADOW) {
        int sx = 0, sy = 0;
        float bodyH = FLORA_NPC.avatar.bodyHeight100 / 100.0f;
        float x3 = FLORA_NPC.x * M2U;
        float z3 = FLORA_NPC.z * M2U;
        float y3 = ground_y_at(FLORA_NPC.x, FLORA_NPC.z) + (1.15f * bodyH + 1.08f) * AV_SCALE;
        if (project_to_screen(x3, y3, z3 - 0.35f, sx, sy)) {
            draw_nametag(topCon, sx, sy, FLORA_NPC.name, FLORA_NPC.color);
        }
        if (project_to_screen(0.0f, 2.35f * M2U, -8.35f * M2U - 0.35f, sx, sy)) {
            draw_nametag(topCon, sx, sy, "To Plaza", 6);
        }
    } else if (g_zone == ZONE_CAVE) {
        int sx = 0, sy = 0;
        for (int i = 0; i < NUM_IRON_VEINS; i++) {
            bool ready = (g_veinsReadyMask & (1u << i)) != 0;
            if (project_to_screen(IRON_VEINS[i].x * M2U, 2.15f * M2U, IRON_VEINS[i].z * M2U - 0.35f, sx, sy)) {
                draw_nametag(topCon, sx, sy, ready ? "Iron Vein" : "Depleted", ready ? 2 : 0);
            }
        }
        float bodyH = VAEL_NPC.avatar.bodyHeight100 / 100.0f;
        if (project_to_screen(VAEL_NPC.x * M2U, ground_y_at(VAEL_NPC.x, VAEL_NPC.z) + (1.15f * bodyH + 1.08f) * AV_SCALE, VAEL_NPC.z * M2U - 0.35f, sx, sy)) {
            draw_nametag(topCon, sx, sy, VAEL_NPC.name, VAEL_NPC.color);
        }
        if (project_to_screen(35.4f * M2U, 2.55f * M2U, -20.0f * M2U - 0.35f, sx, sy)) {
            draw_nametag(topCon, sx, sy, "To Aurora", 6);
        }
        if (project_to_screen(-35.5f * M2U, 3.20f * M2U, 20.0f * M2U - 0.35f, sx, sy)) {
            draw_nametag(topCon, sx, sy, "Sanctum", 5);
        }
    } else if (g_zone == ZONE_AURORA) {
        int sx = 0, sy = 0;
        float bodyH = MOCHI_NPC.avatar.bodyHeight100 / 100.0f;
        float x3 = MOCHI_NPC.x * M2U;
        float z3 = MOCHI_NPC.z * M2U;
        float y3 = ground_y_at(MOCHI_NPC.x, MOCHI_NPC.z) + (1.15f * bodyH + 1.08f) * AV_SCALE;
        if (project_to_screen(x3, y3, z3 - 0.35f, sx, sy)) {
            draw_nametag(topCon, sx, sy, MOCHI_NPC.name, MOCHI_NPC.color);
        }
        if (project_to_screen(11.35f * M2U, 2.35f * M2U, -0.35f, sx, sy)) {
            draw_nametag(topCon, sx, sy, "To Plaza", 6);
        }
        if (project_to_screen(-10.15f * M2U, 2.45f * M2U, -0.35f, sx, sy)) {
            draw_nametag(topCon, sx, sy, "Cave", 5);
        }
    } else {
        int sx = 0, sy = 0;
        if (project_to_screen(QE_X * M2U, 2.55f * M2U, QE_Z * M2U - 0.35f, sx, sy)) {
            draw_nametag(topCon, sx, sy, "Quantum", 5);
        }
        if (project_to_screen(-13.45f * M2U, 2.35f * M2U, -2.85f * M2U - 0.35f, sx, sy)) {
            draw_nametag(topCon, sx, sy, "Aurora", 6);
        }
        if (project_to_screen(0.0f, 2.35f * M2U, 9.25f * M2U - 0.35f, sx, sy)) {
            draw_nametag(topCon, sx, sy, "Blossom", 5);
        }
        for (int i = 0; i < NUM_NPCS; i++) {
            float bodyH = PLAZA_NPCS[i].avatar.bodyHeight100 / 100.0f;
            float x3 = PLAZA_NPCS[i].x * M2U;
            float z3 = PLAZA_NPCS[i].z * M2U;
            float y3 = ground_y_at(PLAZA_NPCS[i].x, PLAZA_NPCS[i].z) + (1.15f * bodyH + 1.08f) * AV_SCALE;
            if (project_to_screen(x3, y3, z3 - 0.35f, sx, sy)) {
                draw_nametag(topCon, sx, sy, PLAZA_NPCS[i].name, PLAZA_NPCS[i].color);
            }
        }
    }
    for (int i = 0; i < MAX_REMOTES; i++) {
        if (!g_remotes[i].active) continue;
        int sx = 0, sy = 0;
        float bodyH = g_remotes[i].avatar.bodyHeight100 / 100.0f;
        float x3 = g_remotes[i].x * M2U;
        float z3 = g_remotes[i].z * M2U;
        float y3 = ground_y_at(g_remotes[i].x, g_remotes[i].z) + (1.15f * bodyH + 1.08f) * AV_SCALE;
        if (project_to_screen(x3, y3, z3 - 0.35f, sx, sy)) {
            draw_nametag(topCon, sx, sy, g_remotes[i].user, 6);
        }
    }
}

// -----------------------------------------------------------------------------
// Hardware 3D Rendering
// -----------------------------------------------------------------------------

static inline void emit_avatar_dl(const AvatarPartDraw& pd) {
    const u32* words = AVATAR_DL_BLOB + pd.dlOffset;
    for (u16 w = 0; w < pd.dlWords; w++) {
        GFX_FIFO = words[w];
    }
}

static inline u16 resolve_part_rgb15(const AvatarPartDraw& pd, const AvatarConfig& cfg) {
    switch (pd.colorSrc) {
        case AVCOL_SKIN:      return rgb24_to_rgb15(cfg.skinRgb);
        case AVCOL_HAIR:      return rgb24_to_rgb15(cfg.hairRgb);
        case AVCOL_HAIR_BAND: return hair_band_rgb15(cfg.hairRgb);
        case AVCOL_ACCENT:    return rgb24_to_rgb15(cfg.accentRgb);
        default:              return pd.rgb15;
    }
}

static inline void set_avatar_lit_color(u16 rgb15) {
    u32 r = rgb15 & 31u;
    u32 g = (rgb15 >> 5) & 31u;
    u32 b = (rgb15 >> 10) & 31u;
    u32 diff = ((r * 22u) >> 5) | (((g * 22u) >> 5) << 5) | (((b * 22u) >> 5) << 10);
    u32 amb  = ((r * 15u) >> 5) | (((g * 15u) >> 5) << 5) | (((b * 15u) >> 5) << 10);
    u32 emi  = ((r * 4u)  >> 5) | (((g * 4u)  >> 5) << 5) | (((b * 4u)  >> 5) << 10);
    GFX_DIFFUSE_AMBIENT = diff | 0x8000u | (amb << 16);
    GFX_SPECULAR_EMISSION = (emi << 16);
}

static void emit_avatar_group(const AvatarGroupDef& grp, const AvatarConfig& cfg) {
    for (u16 i = 0; i < grp.drawCount; i++) {
        const AvatarPartDraw& pd = AVATAR_PART_DRAWS[grp.firstDraw + i];
        u32 cull = pd.cullBack ? POLY_CULL_BACK : POLY_CULL_NONE;
        glPolyFmt(POLY_ALPHA(31) | cull | POLY_FORMAT_LIGHT0 | POLY_FORMAT_LIGHT1 | POLY_ID(0));
        set_avatar_lit_color(resolve_part_rgb15(pd, cfg));
        emit_avatar_dl(pd);
    }
}

static bool is_full_dome_hat(u8 hat) {
    return hat == AV_HAT_CAP || hat == AV_HAT_BEANIE || hat == AV_HAT_WIZARD_HAT || hat == AV_HAT_VIKING_HELM;
}

static u8 effective_hair_under_hat(u8 hair, u8 hat) {
    if (!is_full_dome_hat(hat)) return hair;
    if (hair == AV_HAIR_AFRO || hair == AV_HAIR_MOHAWK || hair == AV_HAIR_LIBERTY_SPIKES) {
        return AV_HAIR_BUZZ_CUT;
    }
    return hair;
}

static void draw_one_avatar_opaque(int slot, float xm, float zm, s16 yaw, u16 walkPhase, bool moving, const AvatarConfig& cfg) {
    const s32 x3f = floattof32(xm * M2U);
    const s32 z3f = floattof32(zm * M2U);
    const s32 camXf = floattof32(g_camX);
    const s32 camZf = floattof32(g_camZ);
    if (abs(x3f - camXf) > floattof32(15.0f) || abs(z3f - camZf) > floattof32(13.0f)) return;

    const s32 baseYf = floattof32(ground_y_at(xm, zm));
    const s32 avScaleF = floattof32(AV_SCALE);
    const s32 hMulF = (inttof32(cfg.bodyHeight100) / 100);
    const s32 wMulF = (inttof32(cfg.bodyWidth100) / 100);

    // Fixed-point walk/idle animation matching world.js
    s32 waddle = moving ? sinLerp(walkPhase) : 0; // -4096..+4096
    s32 hop = (waddle < 0) ? -waddle : waddle;
    s32 rigYf = moving ? (s32)(((s64)hop * floattof32(0.18f)) >> 12) : 0;
    s16 bodyTilt = moving ? (s16)((waddle * 750) >> 12) : 0;
    s32 stretchF = inttof32(1) + (moving ? (((hop - 1400) * 450) >> 12) : 0);
    s32 squashF = inttof32(1) - (moving ? (((hop - 1400) * 220) >> 12) : 0);

    s32 idleSin = sinLerp((u16)(g_idlePhase + slot * 4100));
    s32 idleBobF = (s32)(((s64)idleSin * floattof32(0.035f)) >> 12);

    s32 headBaseYF = (s32)(((s64)floattof32(1.15f) * hMulF) >> 12) + floattof32(0.56f);
    s32 headBobF = moving ? (s32)(((s64)sinLerp((u16)(walkPhase * 2)) * floattof32(0.05f)) >> 12) : idleBobF;
    s32 headYF = headBaseYF + headBobF;

    s32 handBaseXF = floattof32(0.74f) + (s32)(((s64)(wMulF - inttof32(1)) * floattof32(0.42f)) >> 12);
    s32 handBaseYF = (s32)(((s64)floattof32(0.66f) * hMulF) >> 12) + idleBobF;
    s32 handZSwing = moving ? (s32)(((s64)waddle * floattof32(0.26f)) >> 12) : 0;
    s32 lHandLift = (moving && waddle > 0) ? (s32)(((s64)waddle * floattof32(0.10f)) >> 12) : 0;
    s32 rHandLift = (moving && waddle < 0) ? (s32)(((s64)(-waddle) * floattof32(0.10f)) >> 12) : 0;

    s32 shadowScaleF = inttof32(1) + (s32)(((s64)(wMulF - inttof32(1)) * floattof32(0.60f)) >> 12);
    if (moving) shadowScaleF -= (s32)(((s64)hop * floattof32(0.18f)) >> 12);

    // 1. Floor accent ring (untextured, unlit via emission since NORMAL overwrites glColor)
    glBindTexture(0, 0);
    glPolyFmt(POLY_ALPHA(31) | POLY_CULL_NONE | POLY_ID(0));
    GFX_DIFFUSE_AMBIENT = 0;
    GFX_SPECULAR_EMISSION = ((u32)rgb24_to_rgb15(cfg.accentRgb) << 16);
    glPushMatrix();
    glTranslatef32(x3f, baseYf + floattof32(0.016f), z3f);
    s32 ringSc = (s32)(((s64)avScaleF * shadowScaleF) >> 12);
    glScalef32(ringSc, avScaleF, ringSc);
    emit_avatar_dl(AV_BASE_PARTS[AV_BASE_RING]);
    glPopMatrix(1);

    // 2. Articulated character rig (body + hands + chibi head + hair + accessories)
    glPushMatrix();
    glTranslatef32(x3f, baseYf + (s32)(((s64)rigYf * avScaleF) >> 12), z3f);
    glRotateYi(yaw);
    if (bodyTilt) glRotateZi(bodyTilt);
    glScalef32(avScaleF, avScaleF, avScaleF);

    // Bind dynamic 32x32 4bpp face texture once for body, hands, and head
    glBindTexture(0, g_charFaceTexIds[slot]);
    glPolyFmt(POLY_ALPHA(31) | POLY_CULL_BACK | POLY_FORMAT_LIGHT0 | POLY_FORMAT_LIGHT1 | POLY_ID(0));
    set_avatar_lit_color(RGB15(31, 31, 31));

    // 2a. Pawn teardrop body
    glPushMatrix();
    s32 bSx = (s32)(((s64)wMulF * squashF) >> 12);
    s32 bSy = (s32)(((s64)hMulF * stretchF) >> 12);
    glScalef32(bSx, bSy, bSx);
    emit_avatar_dl(AV_BASE_PARTS[AV_BASE_BODY]);
    glPopMatrix(1);

    // 2b. Floating left hand
    glPushMatrix();
    glTranslatef32(-handBaseXF, handBaseYF + lHandLift, floattof32(0.06f) + handZSwing);
    emit_avatar_dl(AV_BASE_PARTS[AV_BASE_HAND]);
    glPopMatrix(1);

    // 2c. Floating right hand
    glPushMatrix();
    glTranslatef32(handBaseXF, handBaseYF + rHandLift, floattof32(0.06f) - handZSwing);
    emit_avatar_dl(AV_BASE_PARTS[AV_BASE_HAND]);

    // 2c+. In-world 3D fishing rod + line + bobbing float when actively fishing
    if (slot == 0 && g_selfFishing) {
        glBindTexture(0, 0);
        glPolyFmt(POLY_ALPHA(31) | POLY_CULL_NONE | POLY_ID(0));
        GFX_DIFFUSE_AMBIENT = 0;
        // Diagonal bamboo/wood rod shaft extending forward & upward from right hand
        GFX_SPECULAR_EMISSION = ((u32)RGB15(23, 16, 8) << 16);
        v16 rx0 = floattov16(-0.08f), ry0 = floattov16(-0.04f), rz0 = floattov16(0.0f);
        v16 rx1 = floattov16( 0.08f), ry1 = floattov16(-0.04f), rz1 = floattov16(0.0f);
        v16 tx0 = floattov16(-0.03f), ty0 = floattov16( 1.25f), tz0 = floattov16(1.95f);
        v16 tx1 = floattov16( 0.03f), ty1 = floattov16( 1.25f), tz1 = floattov16(1.95f);
        glBegin(GL_QUADS);
            glVertex3v16(rx0, ry0, rz0);
            glVertex3v16(rx1, ry1, rz1);
            glVertex3v16(tx1, ty1, tz1);
            glVertex3v16(tx0, ty0, tz0);
        glEnd();
        // Thin silver fishing line hanging straight down toward bobber
        s32 bobOffF = (s32)(((s64)sinLerp((u16)(g_idlePhase * 3)) * floattof32(0.08f)) >> 12);
        v16 bobY = (v16)(floattov16(-0.62f) + bobOffF);
        GFX_SPECULAR_EMISSION = ((u32)RGB15(26, 28, 30) << 16);
        glBegin(GL_QUADS);
            glVertex3v16(floattov16(-0.015f), ty0, tz0);
            glVertex3v16(floattov16( 0.015f), ty0, tz0);
            glVertex3v16(floattov16( 0.015f), bobY, tz0);
            glVertex3v16(floattov16(-0.015f), bobY, tz0);
        glEnd();
        // Red bobber cap
        v16 br = floattov16(0.14f);
        GFX_SPECULAR_EMISSION = ((u32)RGB15(30, 6, 8) << 16);
        glBegin(GL_QUADS);
            glVertex3v16(-br, bobY + br, tz0);
            glVertex3v16( br, bobY + br, tz0);
            glVertex3v16( br, bobY,      tz0);
            glVertex3v16(-br, bobY,      tz0);
        glEnd();
        // White bobber lower half
        GFX_SPECULAR_EMISSION = ((u32)RGB15(31, 31, 31) << 16);
        glBegin(GL_QUADS);
            glVertex3v16(-br, bobY,      tz0);
            glVertex3v16( br, bobY,      tz0);
            glVertex3v16( br, bobY - br, tz0);
            glVertex3v16(-br, bobY - br, tz0);
        glEnd();
        glBindTexture(0, g_charFaceTexIds[slot]);
        glPolyFmt(POLY_ALPHA(31) | POLY_CULL_BACK | POLY_FORMAT_LIGHT0 | POLY_FORMAT_LIGHT1 | POLY_ID(0));
        set_avatar_lit_color(RGB15(31, 31, 31));
    }
    glPopMatrix(1);

    // 2d. Floating chibi head group
    glPushMatrix();
    glTranslatef32(0, headYF, 0);
    if (bodyTilt) glRotateZi((s16)(-bodyTilt / 2));
    const s32 headSc = floattof32(AV_HEAD_CHIBI);
    glScalef32(headSc, headSc, headSc);
    emit_avatar_dl(AV_BASE_PARTS[AV_BASE_HEAD]);

    // 3. Untextured 3D Hair, Hats, Glasses, Beards, Earrings (inside headGroup transform!)
    glBindTexture(0, 0);
    u8 hairId = effective_hair_under_hat(cfg.hairStyle, cfg.hatStyle);
    if (hairId < AV_HAIR_COUNT) {
        if (is_full_dome_hat(cfg.hatStyle) &&
            (hairId == AV_HAIR_MALE_POMPADOUR || hairId == AV_HAIR_MALE_TOPKNOT || hairId == AV_HAIR_MESSY_BUN)) {
            glPushMatrix();
            glScalef32(inttof32(1), floattof32(0.72f), inttof32(1));
            emit_avatar_group(AV_HAIR_GROUPS[hairId], cfg);
            glPopMatrix(1);
        } else {
            emit_avatar_group(AV_HAIR_GROUPS[hairId], cfg);
        }
    }
    if (cfg.hatStyle < AV_HAT_COUNT)       emit_avatar_group(AV_HAT_GROUPS[cfg.hatStyle], cfg);
    if (cfg.glassesStyle < AV_GLASS_COUNT) emit_avatar_group(AV_GLASS_GROUPS[cfg.glassesStyle], cfg);
    if (cfg.beardStyle < AV_BEARD_COUNT)   emit_avatar_group(AV_BEARD_GROUPS[cfg.beardStyle], cfg);
    if (cfg.earringStyle < AV_EAR_COUNT)   emit_avatar_group(AV_EAR_GROUPS[cfg.earringStyle], cfg);

    glPopMatrix(1); // headGroup
    glPopMatrix(1); // rig
}

static void draw_one_avatar_shadow(float xm, float zm, u16 walkPhase, bool moving, const AvatarConfig& cfg) {
    const s32 x3f = floattof32(xm * M2U);
    const s32 z3f = floattof32(zm * M2U);
    if (abs(x3f - floattof32(g_camX)) > floattof32(15.0f) || abs(z3f - floattof32(g_camZ)) > floattof32(13.0f)) return;

    const s32 baseYf = floattof32(ground_y_at(xm, zm));
    const s32 avScaleF = floattof32(AV_SCALE);
    const s32 wMulF = (inttof32(cfg.bodyWidth100) / 100);
    s32 shadowScaleF = inttof32(1) + (s32)(((s64)(wMulF - inttof32(1)) * floattof32(0.60f)) >> 12);
    if (moving) {
        s32 waddle = sinLerp(walkPhase);
        s32 hop = (waddle < 0) ? -waddle : waddle;
        shadowScaleF -= (s32)(((s64)hop * floattof32(0.18f)) >> 12);
    }
    s32 sc = (s32)(((s64)avScaleF * shadowScaleF) >> 12);

    glPushMatrix();
    glTranslatef32(x3f, baseYf + floattof32(0.012f), z3f);
    glScalef32(sc, avScaleF, sc);
    emit_avatar_dl(AV_BASE_PARTS[AV_BASE_SHADOW]);
    glPopMatrix(1);
}

static inline void emit_lm_part(const PlazaPartDraw& pd, u32 polyId) {
    u32 cull = pd.cullBack ? POLY_CULL_BACK : POLY_CULL_NONE;
    if (pd.unlit) {
        glPolyFmt(POLY_ALPHA(pd.alpha) | cull | POLY_ID(polyId));
        GFX_DIFFUSE_AMBIENT = 0;
        GFX_SPECULAR_EMISSION = ((u32)pd.rgb15 << 16);
    } else {
        glPolyFmt(POLY_ALPHA(pd.alpha) | cull | POLY_FORMAT_LIGHT0 | POLY_FORMAT_LIGHT1 | POLY_ID(polyId));
        set_avatar_lit_color(pd.rgb15);
    }
    const u32* words = PLAZA_LM_DL_BLOB + pd.dlOffset;
    for (u16 w = 0; w < pd.dlWords; w++) {
        GFX_FIFO = words[w];
    }
}

static void emit_lm_group(u8 lmId, bool wantTranslucent, u32 polyIdBase) {
    const PlazaLandmarkDef& def = PLAZA_LANDMARKS[lmId];
    for (u16 i = 0; i < def.partCount; i++) {
        const PlazaPartDraw& pd = PLAZA_LM_PARTS[def.firstPart + i];
        bool isTrans = (pd.alpha < 31);
        if (isTrans != wantTranslucent) continue;
        emit_lm_part(pd, isTrans ? (polyIdBase + (i & 7)) : 0);
    }
}

static void draw_terrain() {
    // 1. Active 256x256 8bpp ground plane (Plaza, Aurora Lake, or Crystal Cave!)
    glBindTexture(0, g_groundTexId);
    glPolyFmt(POLY_ALPHA(31) | POLY_CULL_NONE | POLY_ID(0));
    glColor3b(255, 255, 255);

    const int sub = g_groundSub;
    glPushMatrix();
    glScalef32(inttof32(8), inttof32(8), inttof32(8));
    glBegin(GL_QUADS);
    for (int iz = 0; iz < sub; iz++) {
        v16 vz0 = g_groundVz[iz];
        v16 vz1 = g_groundVz[iz + 1];
        t16 tv0 = g_groundV[iz];
        t16 tv1 = g_groundV[iz + 1];
        for (int ix = 0; ix < sub; ix++) {
            v16 vx0 = g_groundVx[ix];
            v16 vx1 = g_groundVx[ix + 1];
            t16 tu0 = g_groundU[ix];
            t16 tu1 = g_groundU[ix + 1];
            glTexCoord2t16(tu0, tv0); glVertex3v16(vx0, 0, vz0);
            glTexCoord2t16(tu0, tv1); glVertex3v16(vx0, 0, vz1);
            glTexCoord2t16(tu1, tv1); glVertex3v16(vx1, 0, vz1);
            glTexCoord2t16(tu1, tv0); glVertex3v16(vx1, 0, vz0);
        }
    }
    glEnd();

    // 2. Recessed 24-segment organic round lakes (animated caustic water at y = -0.18)
    const t16 wOffU = inttot16((g_waterTick >> 2) & 31);
    const t16 wOffV = inttot16((g_waterTick >> 3) & 31);
    const v16 vyWater = floattov16(-0.18f / 8.0f);
    int lakeStart = 0, lakeEnd = 2;
    if (g_zone == ZONE_MEADOW) { lakeStart = 0; lakeEnd = 0; }
    else if (g_zone == ZONE_CAVE) { lakeStart = 3; lakeEnd = 4; }
    else if (g_zone == ZONE_AURORA) { lakeStart = 2; lakeEnd = 3; }

    for (int l = lakeStart; l < lakeEnd; l++) {
        const CachedLake& lk = g_cachedLakes[l];
        glBindTexture(0, g_smallTexIds[l >= 2 ? 2 : l]); // 0=LAGOON, 1=COVE, 2=AURORA/CRYSTAL
        glColor3b(255, 255, 255);
        glBegin(GL_TRIANGLES);
        for (int i = 0; i < PLAZA_LAKE_SEGS; i++) {
            int j = (i + 1) % PLAZA_LAKE_SEGS;
            glTexCoord2t16(lk.cu + wOffU,    lk.cv + wOffV);    glVertex3v16(lk.cx,    vyWater, lk.cz);
            glTexCoord2t16(lk.pu[i] + wOffU, lk.pv[i] + wOffV); glVertex3v16(lk.px[i], vyWater, lk.pz[i]);
            glTexCoord2t16(lk.pu[j] + wOffU, lk.pv[j] + wOffV); glVertex3v16(lk.px[j], vyWater, lk.pz[j]);
        }
        glEnd();
    }

    // 3. Carved 3D recessed lake basin walls & floating platform edge skirt
    glBindTexture(0, 0);
    glPolyFmt(POLY_ALPHA(31) | POLY_CULL_NONE | POLY_ID(0));
    const v16 vyTop = floattov16( 0.005f / 8.0f);
    const v16 vyBot = floattov16(-0.32f  / 8.0f);
    glColor(g_zone == ZONE_CAVE ? RGB15(3, 6, 12) : (g_zone == ZONE_AURORA ? RGB15(4, 12, 14) : RGB15(6, 12, 9)));
    glBegin(GL_QUADS);
    for (int l = lakeStart; l < lakeEnd; l++) {
        const CachedLake& lk = g_cachedLakes[l];
        for (int i = 0; i < PLAZA_LAKE_SEGS; i++) {
            int j = (i + 1) % PLAZA_LAKE_SEGS;
            glVertex3v16(lk.px[i], vyTop, lk.pz[i]);
            glVertex3v16(lk.px[j], vyTop, lk.pz[j]);
            glVertex3v16(lk.px[j], vyBot, lk.pz[j]);
            glVertex3v16(lk.px[i], vyBot, lk.pz[i]);
        }
    }
    glEnd();

    // Outer floating platform edge skirt
    const v16 xMin = g_groundVx[0], xMax = g_groundVx[sub];
    const v16 zMin = g_groundVz[0], zMax = g_groundVz[sub];
    const v16 vySkirt = floattov16(-0.80f / 8.0f);
    glColor(g_zone == ZONE_MEADOW ? RGB15(15, 11, 8) : (g_zone == ZONE_CAVE ? RGB15(2, 2, 5) : (g_zone == ZONE_AURORA ? RGB15(3, 8, 12) : RGB15(7, 7, 10))));
    glBegin(GL_QUADS);
        glVertex3v16(xMin, 0, zMax); glVertex3v16(xMax, 0, zMax); glVertex3v16(xMax, vySkirt, zMax); glVertex3v16(xMin, vySkirt, zMax);
        glVertex3v16(xMax, 0, zMin); glVertex3v16(xMin, 0, zMin); glVertex3v16(xMin, vySkirt, zMin); glVertex3v16(xMax, vySkirt, zMin);
        glVertex3v16(xMin, 0, zMin); glVertex3v16(xMin, 0, zMax); glVertex3v16(xMin, vySkirt, zMax); glVertex3v16(xMin, vySkirt, zMin);
        glVertex3v16(xMax, 0, zMax); glVertex3v16(xMax, 0, zMin); glVertex3v16(xMax, vySkirt, zMin); glVertex3v16(xMax, vySkirt, zMax);
    glEnd();
    glPopMatrix(1);

    // 4. Timber Fishing Pier / Dock (Plaza NW Pier, Aurora Dock, or Crystal Cave Lake Dock)
    if (g_zone != ZONE_MEADOW) {
    const v16 pierY    = floattov16(0.12f * M2U);
    const v16 pierBotY = floattov16(0.03f * M2U);

    glPushMatrix();
    if (g_zone == ZONE_CAVE) {
        const v16 dockHX = floattov16(CDOCK_HALF_X * M2U);
        const v16 dockHZ = floattov16(CDOCK_HALF_Z * M2U);
        const v16 rampX  = floattov16((CDOCK_HALF_X + 0.40f) * M2U);
        glTranslatef32(g_cdockXF32, 0, g_cdockZF32);

        glBindTexture(0, g_smallTexIds[3]); // TEX_PIER_WOOD
        glPolyFmt(POLY_ALPHA(31) | POLY_CULL_NONE | POLY_ID(0));
        glColor3b(215, 200, 225); // Moody cavern lantern tint on timber planks
        glBegin(GL_QUADS);
            glTexCoord2t16(inttot16(0),  inttot16(0));  glVertex3v16(-dockHX, pierY, -dockHZ);
            glTexCoord2t16(inttot16(0),  inttot16(32)); glVertex3v16(-dockHX, pierY,  dockHZ);
            glTexCoord2t16(inttot16(64), inttot16(32)); glVertex3v16( dockHX, pierY,  dockHZ);
            glTexCoord2t16(inttot16(64), inttot16(0));  glVertex3v16( dockHX, pierY, -dockHZ);
            // Gentle shore entry ramp (+X end)
            glTexCoord2t16(inttot16(0),  inttot16(0));  glVertex3v16(dockHX, pierY, -dockHZ);
            glTexCoord2t16(inttot16(0),  inttot16(32)); glVertex3v16(dockHX, pierY,  dockHZ);
            glTexCoord2t16(inttot16(12), inttot16(32)); glVertex3v16(rampX,  0,      dockHZ);
            glTexCoord2t16(inttot16(12), inttot16(0));  glVertex3v16(rampX,  0,     -dockHZ);
        glEnd();
        glColor3b(120, 105, 110);
        glBegin(GL_QUADS);
            glTexCoord2t16(inttot16(0),  inttot16(0)); glVertex3v16(-dockHX, pierY,    dockHZ);
            glTexCoord2t16(inttot16(0),  inttot16(8)); glVertex3v16(-dockHX, pierBotY, dockHZ);
            glTexCoord2t16(inttot16(64), inttot16(8)); glVertex3v16( dockHX, pierBotY, dockHZ);
            glTexCoord2t16(inttot16(64), inttot16(0)); glVertex3v16( dockHX, pierY,    dockHZ);
            glTexCoord2t16(inttot16(0),  inttot16(0)); glVertex3v16(-dockHX, pierY,   -dockHZ);
            glTexCoord2t16(inttot16(0),  inttot16(8)); glVertex3v16(-dockHX, pierBotY,-dockHZ);
            glTexCoord2t16(inttot16(32), inttot16(8)); glVertex3v16(-dockHX, pierBotY, dockHZ);
            glTexCoord2t16(inttot16(32), inttot16(0)); glVertex3v16(-dockHX, pierY,    dockHZ);
        glEnd();
        glBindTexture(0, 0);
        glScalef32(g_lmBaseScaleF, g_lmBaseScaleF, g_lmBaseScaleF);
        emit_lm_group(LM_CAVE_DOCK_DETAILS, false, 0);
    } else if (g_zone == ZONE_AURORA) {
        const v16 dockHX = floattov16(ADOCK_HALF_X * M2U);
        const v16 dockHZ = floattov16(ADOCK_HALF_Z * M2U);
        const v16 rampX  = floattov16((ADOCK_HALF_X + 0.40f) * M2U);
        glTranslatef32(g_adockXF32, 0, g_adockZF32);

        glBindTexture(0, g_smallTexIds[3]); // TEX_PIER_WOOD
        glPolyFmt(POLY_ALPHA(31) | POLY_CULL_NONE | POLY_ID(0));
        glColor3b(235, 248, 255); // Slight frost tint on aurora planks
        glBegin(GL_QUADS);
            glTexCoord2t16(inttot16(0),  inttot16(0));  glVertex3v16(-dockHX, pierY, -dockHZ);
            glTexCoord2t16(inttot16(0),  inttot16(32)); glVertex3v16(-dockHX, pierY,  dockHZ);
            glTexCoord2t16(inttot16(64), inttot16(32)); glVertex3v16( dockHX, pierY,  dockHZ);
            glTexCoord2t16(inttot16(64), inttot16(0));  glVertex3v16( dockHX, pierY, -dockHZ);
            // Gentle shore entry ramp (+X end)
            glTexCoord2t16(inttot16(0),  inttot16(0));  glVertex3v16(dockHX, pierY, -dockHZ);
            glTexCoord2t16(inttot16(0),  inttot16(32)); glVertex3v16(dockHX, pierY,  dockHZ);
            glTexCoord2t16(inttot16(12), inttot16(32)); glVertex3v16(rampX,  0,      dockHZ);
            glTexCoord2t16(inttot16(12), inttot16(0));  glVertex3v16(rampX,  0,     -dockHZ);
        glEnd();
        glColor3b(145, 130, 115);
        glBegin(GL_QUADS);
            glTexCoord2t16(inttot16(0),  inttot16(0)); glVertex3v16(-dockHX, pierY,    dockHZ);
            glTexCoord2t16(inttot16(0),  inttot16(8)); glVertex3v16(-dockHX, pierBotY, dockHZ);
            glTexCoord2t16(inttot16(64), inttot16(8)); glVertex3v16( dockHX, pierBotY, dockHZ);
            glTexCoord2t16(inttot16(64), inttot16(0)); glVertex3v16( dockHX, pierY,    dockHZ);
            glTexCoord2t16(inttot16(0),  inttot16(0)); glVertex3v16(-dockHX, pierY,   -dockHZ);
            glTexCoord2t16(inttot16(0),  inttot16(8)); glVertex3v16(-dockHX, pierBotY,-dockHZ);
            glTexCoord2t16(inttot16(32), inttot16(8)); glVertex3v16(-dockHX, pierBotY, dockHZ);
            glTexCoord2t16(inttot16(32), inttot16(0)); glVertex3v16(-dockHX, pierY,    dockHZ);
        glEnd();
        glBindTexture(0, 0);
        glScalef32(g_lmBaseScaleF, g_lmBaseScaleF, g_lmBaseScaleF);
        emit_lm_group(LM_AURORA_DOCK_DETAILS, false, 0);
    } else {
        const v16 pierHX = floattov16(PIER_HALF_X * M2U);
        const v16 pierHZ = floattov16(PIER_HALF_Z * M2U);
        const v16 rampX  = floattov16((PIER_HALF_X + 0.36f) * M2U);
        glTranslatef32(g_pierXF32, 0, g_pierZF32);
        glRotateYi(PIER_ROTY_15);

        glBindTexture(0, g_smallTexIds[3]); // TEX_PIER_WOOD
        glPolyFmt(POLY_ALPHA(31) | POLY_CULL_NONE | POLY_ID(0));
        glColor3b(255, 255, 255);
        glBegin(GL_QUADS);
            glTexCoord2t16(inttot16(0),  inttot16(0));  glVertex3v16(-pierHX, pierY, -pierHZ);
            glTexCoord2t16(inttot16(0),  inttot16(32)); glVertex3v16(-pierHX, pierY,  pierHZ);
            glTexCoord2t16(inttot16(64), inttot16(32)); glVertex3v16( pierHX, pierY,  pierHZ);
            glTexCoord2t16(inttot16(64), inttot16(0));  glVertex3v16( pierHX, pierY, -pierHZ);
            glTexCoord2t16(inttot16(0),  inttot16(0));  glVertex3v16(pierHX, pierY, -pierHZ);
            glTexCoord2t16(inttot16(0),  inttot16(32)); glVertex3v16(pierHX, pierY,  pierHZ);
            glTexCoord2t16(inttot16(12), inttot16(32)); glVertex3v16(rampX,  0,      pierHZ);
            glTexCoord2t16(inttot16(12), inttot16(0));  glVertex3v16(rampX,  0,     -pierHZ);
        glEnd();
        glColor3b(165, 130, 100);
        glBegin(GL_QUADS);
            glTexCoord2t16(inttot16(0),  inttot16(0)); glVertex3v16(-pierHX, pierY,    pierHZ);
            glTexCoord2t16(inttot16(0),  inttot16(8)); glVertex3v16(-pierHX, pierBotY, pierHZ);
            glTexCoord2t16(inttot16(64), inttot16(8)); glVertex3v16( pierHX, pierBotY, pierHZ);
            glTexCoord2t16(inttot16(64), inttot16(0)); glVertex3v16( pierHX, pierY,    pierHZ);
            glTexCoord2t16(inttot16(0),  inttot16(0)); glVertex3v16(-pierHX, pierY,   -pierHZ);
            glTexCoord2t16(inttot16(0),  inttot16(8)); glVertex3v16(-pierHX, pierBotY,-pierHZ);
            glTexCoord2t16(inttot16(32), inttot16(8)); glVertex3v16(-pierHX, pierBotY, pierHZ);
            glTexCoord2t16(inttot16(32), inttot16(0)); glVertex3v16(-pierHX, pierY,    pierHZ);
        glEnd();
        glBindTexture(0, 0);
        glScalef32(g_lmBaseScaleF, g_lmBaseScaleF, g_lmBaseScaleF);
        emit_lm_group(LM_PIER_DETAILS, false, 0);
    }
    glPopMatrix(1);
    }
    glColor3b(255, 255, 255);
}

static void draw_prop_pass(bool wantTranslucent) {
    glBindTexture(0, 0);
    const s32 camXf = floattof32(g_camX);
    const s32 camZf = floattof32(g_camZ);
    const s32 CULL_X = floattof32(16.0f);
    const s32 CULL_Z = floattof32(14.0f);

    const CachedLm* list = g_cachedLms;
    int count = NUM_LM_INSTS;
    if (g_zone == ZONE_MEADOW) {
        list = g_cachedMeadowLms;
        count = NUM_MEADOW_LM_INSTS;
    } else if (g_zone == ZONE_CAVE) {
        list = g_cachedCaveLms;
        count = NUM_CAVE_LM_INSTS;
    } else if (g_zone == ZONE_AURORA) {
        list = g_cachedAuroraLms;
        count = NUM_AURORA_LM_INSTS;
    }
    for (int i = 0; i < count; i++) {
        const CachedLm& cl = list[i];
        if (abs(cl.x3f - camXf) > CULL_X || abs(cl.z3f - camZf) > CULL_Z) continue;

        glPushMatrix();
        glTranslatef32(cl.x3f, cl.y3f, cl.z3f);
        if (cl.rotY) glRotateYi(cl.rotY);
        glScalef32(cl.sf, cl.sf, cl.sf);
        emit_lm_group(cl.lmId, wantTranslucent, 32);
        glPopMatrix(1);
    }

    // Dynamic harvestable Iron Ore Veins in Crystal Cave (swap gleaming ready vs depleted crevices!)
    if (g_zone == ZONE_CAVE && !wantTranslucent) {
        for (int i = 0; i < NUM_IRON_VEINS; i++) {
            const s32 vx = floattof32(IRON_VEINS[i].x * M2U);
            const s32 vz = floattof32(IRON_VEINS[i].z * M2U);
            if (abs(vx - camXf) > CULL_X || abs(vz - camZf) > CULL_Z) continue;
            bool ready = (g_veinsReadyMask & (1u << i)) != 0;
            glPushMatrix();
            glTranslatef32(vx, 0, vz);
            if (IRON_VEINS[i].rotY) glRotateYi(IRON_VEINS[i].rotY);
            glScalef32(g_lmBaseScaleF, g_lmBaseScaleF, g_lmBaseScaleF);
            emit_lm_group(ready ? LM_IRON_VEIN_READY : LM_IRON_VEIN_DEPLETED, false, 0);
            glPopMatrix(1);
        }
    }

    if (g_zone == ZONE_PLAZA && !wantTranslucent) {
        // Animated spinning Fountain sky-crystal finial at (0, 2.28m, 0)
        if (abs(camXf) < CULL_X && abs(camZf) < CULL_Z) {
            glPushMatrix();
            glTranslatef32(0, floattof32(2.28f * M2U), 0);
            glRotateYi((s16)((g_waterTick * 120) & 0x7FFF));
            glScalef32(g_lmBaseScaleF, g_lmBaseScaleF, g_lmBaseScaleF);
            emit_lm_group(LM_FOUNTAIN_FINIAL, false, 0);
            glPopMatrix(1);
        }

        // Animated spinning Teal Portal Ring at North Home Portal (0, 1.85m, -8.76m)
        const s32 pZf = floattof32(-8.76f * M2U);
        if (abs(camXf) < CULL_X && abs(pZf - camZf) < CULL_Z) {
            glPushMatrix();
            glTranslatef32(0, floattof32(1.85f * M2U), pZf);
            glRotateZi((s16)((g_waterTick * 160) & 0x7FFF));
            glScalef32(g_lmBaseScaleF, g_lmBaseScaleF, g_lmBaseScaleF);
            emit_lm_group(LM_PORTAL_RING, false, 0);
            glPopMatrix(1);
        }

        // Animated Quantum Engine (4.8, -6.2): 3 counter-spinning glowing rings + bobbing prismatic core!
        const s32 qXf = floattof32(QE_X * M2U);
        const s32 qZf = floattof32(QE_Z * M2U);
        if (abs(qXf - camXf) < CULL_X && abs(qZf - camZf) < CULL_Z) {
            s32 bobF = (s32)(((s64)sinLerp((u16)(g_idlePhase * 2)) * floattof32(0.14f * M2U)) >> 12);
            s32 coreYf = floattof32(1.65f * M2U) + bobF;

            glPushMatrix();
            glTranslatef32(qXf, coreYf, qZf);

            // Outer Cyan Ring (Y spin)
            glPushMatrix();
            glRotateYi((s16)((g_waterTick * 150) & 0x7FFF));
            glScalef32(g_lmBaseScaleF, g_lmBaseScaleF, g_lmBaseScaleF);
            emit_lm_group(LM_QUANTUM_RING1, false, 0);
            glPopMatrix(1);

            // Middle Violet Ring (X spin)
            glPushMatrix();
            glRotateXi((s16)((-g_waterTick * 185) & 0x7FFF));
            glScalef32(g_lmBaseScaleF, g_lmBaseScaleF, g_lmBaseScaleF);
            emit_lm_group(LM_QUANTUM_RING2, false, 0);
            glPopMatrix(1);

            // Inner Gold Ring (Z spin)
            glPushMatrix();
            glRotateZi((s16)((g_waterTick * 225) & 0x7FFF));
            glScalef32(g_lmBaseScaleF, g_lmBaseScaleF, g_lmBaseScaleF);
            emit_lm_group(LM_QUANTUM_RING3, false, 0);
            glPopMatrix(1);

            // Levitating Prismatic Core (fast Y spin)
            glPushMatrix();
            glRotateYi((s16)((g_waterTick * 260) & 0x7FFF));
            glScalef32(g_lmBaseScaleF, g_lmBaseScaleF, g_lmBaseScaleF);
            emit_lm_group(LM_QUANTUM_CORE, false, 0);
            glPopMatrix(1);

            glPopMatrix(1);
        }
    }
}

static void draw_avatars_opaque() {
    draw_one_avatar_opaque(0, g_selfX, g_selfZ, g_selfYaw, g_selfWalkPhase, g_selfMoving, g_selfAvatar);
    if (g_zone == ZONE_MEADOW) {
        draw_one_avatar_opaque(1, FLORA_NPC.x, FLORA_NPC.z, g_floraYaw, 0, false, FLORA_NPC.avatar);
    } else if (g_zone == ZONE_CAVE) {
        draw_one_avatar_opaque(1, VAEL_NPC.x, VAEL_NPC.z, g_vaelYaw, 0, false, VAEL_NPC.avatar);
    } else if (g_zone == ZONE_AURORA) {
        draw_one_avatar_opaque(1, MOCHI_NPC.x, MOCHI_NPC.z, g_mochiYaw, 0, false, MOCHI_NPC.avatar);
    } else {
        for (int i = 0; i < NUM_NPCS; i++) {
            draw_one_avatar_opaque(1 + i, PLAZA_NPCS[i].x, PLAZA_NPCS[i].z, g_npcYaw[i], 0, false, PLAZA_NPCS[i].avatar);
        }
    }
    for (int i = 0; i < MAX_REMOTES; i++) {
        if (!g_remotes[i].active) continue;
        draw_one_avatar_opaque(1 + NUM_NPCS + i, g_remotes[i].x, g_remotes[i].z,
                               g_remotes[i].yaw, g_remotes[i].walkPhase, g_remotes[i].moving, g_remotes[i].avatar);
    }
}

static void draw_avatars_shadows() {
    glBindTexture(0, 0);
    glPolyFmt(POLY_ALPHA(10) | POLY_CULL_NONE | POLY_ID(48));
    GFX_DIFFUSE_AMBIENT = 0;
    GFX_SPECULAR_EMISSION = 0;

    draw_one_avatar_shadow(g_selfX, g_selfZ, g_selfWalkPhase, g_selfMoving, g_selfAvatar);
    if (g_zone == ZONE_MEADOW) {
        draw_one_avatar_shadow(FLORA_NPC.x, FLORA_NPC.z, 0, false, FLORA_NPC.avatar);
    } else if (g_zone == ZONE_CAVE) {
        draw_one_avatar_shadow(VAEL_NPC.x, VAEL_NPC.z, 0, false, VAEL_NPC.avatar);
    } else if (g_zone == ZONE_AURORA) {
        draw_one_avatar_shadow(MOCHI_NPC.x, MOCHI_NPC.z, 0, false, MOCHI_NPC.avatar);
    } else {
        for (int i = 0; i < NUM_NPCS; i++) {
            draw_one_avatar_shadow(PLAZA_NPCS[i].x, PLAZA_NPCS[i].z, 0, false, PLAZA_NPCS[i].avatar);
        }
    }
    for (int i = 0; i < MAX_REMOTES; i++) {
        if (!g_remotes[i].active) continue;
        draw_one_avatar_shadow(g_remotes[i].x, g_remotes[i].z,
                               g_remotes[i].walkPhase, g_remotes[i].moving, g_remotes[i].avatar);
    }
}

void world_render_3d() {
    if (!g_active) return;

    glMatrixMode(GL_TEXTURE);
    glLoadIdentity();

    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluPerspective(CAM_FOVY_DEG, CAM_ASPECT, 14.0f, 58.0f);

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    gluLookAt(
        g_camX, CAM_EYE_Y, g_camZ + CAM_EYE_DZ,
        g_camX, CAM_TGT_Y, g_camZ,
        0.0f, 1.0f, 0.0f
    );

    // Pass 1: Opaque terrain + opaque 3D Platinum models
    draw_terrain();
    draw_prop_pass(false);

    // Pass 2: Articulated miniature 3D hreniuc.net avatars
    draw_avatars_opaque();

    // Pass 3: Translucent prop shadows + fountain spray + avatar drop shadows
    draw_prop_pass(true);
    draw_avatars_shadows();

    glFlush(0);
}
