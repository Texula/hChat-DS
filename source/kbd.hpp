#ifndef HCHAT_KBD_HPP
#define HCHAT_KBD_HPP

#include <nds.h>

static const int KBD_FIRST_ROW = 14; // y = 112..191 (5 rows x 16px)
static const int KBD_INPUT_ROW = 13; // y = 104..111 (directly above keyboard)

void kbd_init();
void kbd_show();
void kbd_hide();
bool kbd_is_visible();
int kbd_update(u32 keysDownMask, u32 keysHeldMask);

#endif
