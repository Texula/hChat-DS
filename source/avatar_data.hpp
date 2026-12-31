#ifndef HCHAT_AVATAR_DATA_HPP
#define HCHAT_AVATAR_DATA_HPP

#include <nds.h>

enum AvBasePartId {
    AV_BASE_BODY = 0,
    AV_BASE_HEAD = 1,
    AV_BASE_HAND = 2,
    AV_BASE_RING = 3,
    AV_BASE_SHADOW = 4,
    AV_BASE_COUNT = 5
};

enum AvHairStyle {
    AV_HAIR_NONE = 0,
    AV_HAIR_MALE_CURTAINS = 1,
    AV_HAIR_MALE_POMPADOUR = 2,
    AV_HAIR_MALE_FLUFFY = 3,
    AV_HAIR_MALE_TOPKNOT = 4,
    AV_HAIR_MALE_SPIKY = 5,
    AV_HAIR_LIBERTY_SPIKES = 6,
    AV_HAIR_FEMALE_PONYTAIL = 7,
    AV_HAIR_FEMALE_BUNS = 8,
    AV_HAIR_FEMALE_PIGTAILS = 9,
    AV_HAIR_BUZZ_CUT = 10,
    AV_HAIR_BOB_CUT = 11,
    AV_HAIR_LONG_FLOW = 12,
    AV_HAIR_AFRO = 13,
    AV_HAIR_MOHAWK = 14,
    AV_HAIR_SIDE_BRAID = 15,
    AV_HAIR_MESSY_BUN = 16,
    AV_HAIR_COUNT = 17
};

enum AvEyeStyle {
    AV_EYE_CLASSIC = 0,
    AV_EYE_SPARKLE = 1,
    AV_EYE_HAPPY = 2,
    AV_EYE_SLEEPY = 3,
    AV_EYE_WINK = 4,
    AV_EYE_COOL = 5,
    AV_EYE_ROUND = 6,
    AV_EYE_ANIME = 7,
    AV_EYE_LASHES = 8,
    AV_EYE_HEARTS = 9,
    AV_EYE_DETERMINED = 10,
    AV_EYE_GLASSES = 11,
    AV_EYE_KO = 12,
    AV_EYE_COUNT = 13
};

enum AvMouthStyle {
    AV_MOUTH_SMILE = 0,
    AV_MOUTH_GRIN = 1,
    AV_MOUTH_SMIRK = 2,
    AV_MOUTH_CAT = 3,
    AV_MOUTH_TONGUE = 4,
    AV_MOUTH_FANGS = 5,
    AV_MOUTH_FLAT = 6,
    AV_MOUTH_TINY_O = 7,
    AV_MOUTH_COUNT = 8
};

enum AvBrowStyle {
    AV_BROW_NONE = 0,
    AV_BROW_SOFT = 1,
    AV_BROW_THICK = 2,
    AV_BROW_ARCHED = 3,
    AV_BROW_ANGRY = 4,
    AV_BROW_WORRIED = 5,
    AV_BROW_COUNT = 6
};

enum AvCheekStyle {
    AV_CHEEK_NONE = 0,
    AV_CHEEK_BLUSH = 1,
    AV_CHEEK_FRECKLES = 2,
    AV_CHEEK_FACE_PAINT = 3,
    AV_CHEEK_COUNT = 4
};

enum AvHatStyle {
    AV_HAT_NONE = 0,
    AV_HAT_CAP = 1,
    AV_HAT_BEANIE = 2,
    AV_HAT_TOPHAT = 3,
    AV_HAT_CROWN = 4,
    AV_HAT_DEVIL_HORNS = 5,
    AV_HAT_ANGEL_HALO = 6,
    AV_HAT_HEADPHONES = 7,
    AV_HAT_WIZARD_HAT = 8,
    AV_HAT_CAT_EARS = 9,
    AV_HAT_VIKING_HELM = 10,
    AV_HAT_CELESTIAL_TIARA = 11,
    AV_HAT_COUNT = 12
};

enum AvGlassesStyle {
    AV_GLASS_NONE = 0,
    AV_GLASS_SUNGLASSES = 1,
    AV_GLASS_ROUND_GLASSES = 2,
    AV_GLASS_RECT_GLASSES = 3,
    AV_GLASS_STAR_SHADES = 4,
    AV_GLASS_VISOR = 5,
    AV_GLASS_MONOCLE = 6,
    AV_GLASS_AURORA_GOGGLES = 7,
    AV_GLASS_COUNT = 8
};

enum AvBeardStyle {
    AV_BEARD_NONE = 0,
    AV_BEARD_MUSTACHE = 1,
    AV_BEARD_GOATEE = 2,
    AV_BEARD_FULL_BEARD = 3,
    AV_BEARD_COUNT = 4
};

enum AvEarringStyle {
    AV_EAR_NONE = 0,
    AV_EAR_GOLD_HOOPS = 1,
    AV_EAR_PEARL_STUDS = 2,
    AV_EAR_STAR_DROPS = 3,
    AV_EAR_CROSS_DROPS = 4,
    AV_EAR_CRYSTAL_SHARDS = 5,
    AV_EAR_COUNT = 6
};

enum AvatarColorSrc {
    AVCOL_FIXED_RGB15 = 0,
    AVCOL_SKIN = 1,
    AVCOL_HAIR = 2,
    AVCOL_HAIR_BAND = 3,
    AVCOL_ACCENT = 4
};

struct AvatarConfig {
    u32 skinRgb;
    u32 hairRgb;
    u32 eyeRgb;
    u32 accentRgb;
    u8  hairStyle;
    u8  eyeStyle;
    u8  mouthStyle;
    u8  browStyle;
    u8  cheekStyle;
    u8  hatStyle;
    u8  glassesStyle;
    u8  beardStyle;
    u8  earringStyle;
    u8  bodyHeight100;
    u8  bodyWidth100;
};

struct AvatarPartDraw {
    u32 dlOffset;
    u16 dlWords;
    u8  colorSrc;
    u8  cullBack;
    u16 rgb15;
};

struct AvatarGroupDef {
    u16 firstDraw;
    u16 drawCount;
};

extern const u32            AVATAR_DL_BLOB[26789];
extern const AvatarPartDraw AVATAR_PART_DRAWS[70];
extern const AvatarPartDraw AV_BASE_PARTS[AV_BASE_COUNT];
extern const AvatarGroupDef AV_HAIR_GROUPS[AV_HAIR_COUNT];
extern const AvatarGroupDef AV_HAT_GROUPS[AV_HAT_COUNT];
extern const AvatarGroupDef AV_GLASS_GROUPS[AV_GLASS_COUNT];
extern const AvatarGroupDef AV_BEARD_GROUPS[AV_BEARD_COUNT];
extern const AvatarGroupDef AV_EAR_GROUPS[AV_EAR_COUNT];

#endif
