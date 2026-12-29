#ifndef HCHAT_SDUI_HPP
#define HCHAT_SDUI_HPP

#include <nds.h>

void sdui_init();
void sdui_select_top_console();
void sdui_show_boot_screen();
void sdui_prepare_session_screen();

void sdui_reset_auth();
bool sdui_is_authenticated();
const char* sdui_get_saved_token();
void sdui_set_saved_token(const char* tok);
const char* sdui_get_last_error();
void sdui_clear_last_error();
bool sdui_consume_logout_request();

void sdui_set_kbd(bool show);
void sdui_draw_login_prompt(const char* prompt, const char* value, bool mask);
void sdui_set_status_line(const char* text, u8 color);
void sdui_handle_line(const char* rawLine);
void sdui_tick();
void sdui_update_input(u32 keysDownMask);

#endif
