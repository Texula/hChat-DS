#ifndef HCHAT_SPRITES_HPP
#define HCHAT_SPRITES_HPP

void sprites_init();
void sprites_clear_screen(bool topScreen);
void sprites_set(bool topScreen, int slot, int x, int y, const char* spriteId);
void sprites_store_dynamic(const char* spriteId, const char* palHex, const char* tilesHex);
void sprites_on_sfx(const char* cue);
void sprites_tick(const char* activeSceneId, bool isFishingScene);
void sprites_flush_oam();

#endif
