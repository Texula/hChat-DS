#include <nds.h>
#include <stdio.h>
#include <string.h>

#include "kbd.hpp"
#include "net.hpp"
#include "sdui.hpp"
#include "sfx.hpp"
#include "sprites.hpp"
#include "storage.hpp"
#include "world.hpp"

static char g_user[32] = {0};
static char g_pass[32] = {0};

static void get_user_input(const char* prompt, char* buffer, int maxLen, bool mask) {
    sdui_select_top_console();
    printf("\n%s\n> ", prompt);

    int index = 0;
    buffer[0] = '\0';
    sdui_draw_login_prompt(prompt, buffer, mask);
    while (1) {
        swiWaitForVBlank();
        sprites_flush_oam();
        sfx_tick();
        scanKeys();
        int c = kbd_update(keysDown(), keysHeld());

        if (c == '\n') {
            buffer[index] = '\0';
            printf("\n");
            sdui_draw_login_prompt("", "", false);
            break;
        } else if (c == '\b' && index > 0) {
            index--;
            buffer[index] = '\0';
            printf("\b \b");
            sdui_draw_login_prompt(prompt, buffer, mask);
        } else if (c >= 32 && c <= 126 && index < maxLen - 1) {
            buffer[index++] = (char)c;
            buffer[index] = '\0';
            printf("%c", mask ? '*' : (char)c);
            sdui_draw_login_prompt(prompt, buffer, mask);
        }
    }
}

static bool perform_auth_handshake(bool useToken) {
    sdui_clear_last_error();
    if (!net_connect()) {
        sdui_select_top_console();
        printf("\x1b[31mBridge offline!\x1b[39m\n");
        return false;
    }

    // Announce VER|5 capabilities (3-button top bar, 32x32 hotbar, scrollable inventory, in-world fishing)
    net_send_line("VER|5");

    if (useToken && sdui_get_saved_token()[0]) {
        net_send_line("TOKEN|%s", sdui_get_saved_token());
    } else {
        net_send_line("LOGIN|%s|%s", g_user, g_pass);
    }

    int timeoutFrames = 60 * 15;
    while (timeoutFrames-- > 0 && net_is_connected()) {
        swiWaitForVBlank();
        sprites_flush_oam();
        sfx_tick();
        net_poll(sdui_handle_line);

        if (sdui_is_authenticated()) {
            return true;
        }
        if (sdui_get_last_error()[0]) {
            return false;
        }
    }
    return false;
}

static void login_flow(bool allowAutoLogin) {
    if (allowAutoLogin) {
        char savedTok[96];
        if (storage_load_token(savedTok, sizeof(savedTok))) {
            sdui_select_top_console();
            printf("Auto-login via saved token...\n");
            sdui_set_saved_token(savedTok);
            if (perform_auth_handshake(true)) {
                return;
            }
            printf("\x1b[33mSaved session expired.\x1b[39m\n");
            storage_clear_token();
            sdui_set_saved_token("");
        }
    }

    while (1) {
        sdui_show_boot_screen();
        printf("=== hChat-DS v0.5 ===\n");
        printf("WiFi connected!\n");

        get_user_input("Enter Username:", g_user, sizeof(g_user), false);
        get_user_input("Enter Password:", g_pass, sizeof(g_pass), true);

        printf("\nUser: %s\nConnecting to bridge...\n", g_user);
        if (perform_auth_handshake(false)) {
            return;
        }

        const char* err = sdui_get_last_error();
        printf("\x1b[31m%s\x1b[39m\n", err[0] ? err : "Connection failed.");
        printf("Press A to retry.\n");
        while (1) {
            swiWaitForVBlank();
            sprites_flush_oam();
            sfx_tick();
            scanKeys();
            if (keysDown() & KEY_A) break;
        }
    }
}

int main(void) {
    sdui_init();
    sprites_init();
    world_init();
    sfx_init();
    storage_init();

    sdui_select_top_console();
    printf("=== hChat-DS v0.5 ===\n");
    printf("Connecting to WiFi...\n");

    if (!net_init_wifi()) {
        printf("\x1b[31mWiFi failed!\x1b[39m\nCheck DS WiFi settings.\n");
        while (1) {
            swiWaitForVBlank();
            sprites_flush_oam();
        }
    }

    scanKeys();
    bool skipAuto = (keysHeld() & KEY_SELECT) != 0;
    login_flow(!skipAuto);

    bool wasConnected = true;
    while (1) {
        if (world_is_active()) {
            world_render_3d();
        }
        swiWaitForVBlank();
        sprites_flush_oam();

        scanKeys();
        u32 down = keysDown();

        sfx_tick();
        sdui_tick();

        if (sdui_consume_logout_request()) {
            net_disconnect();
            sfx_set_bgm("OFF");
            storage_clear_token();
            sdui_set_saved_token("");
            g_pass[0] = '\0';
            sdui_reset_auth();
            login_flow(false);
            wasConnected = true;
            continue;
        }

        if (net_is_connected()) {
            wasConnected = true;
            net_poll(sdui_handle_line);
            sdui_update_input(down);
        } else {
            if (wasConnected) {
                wasConnected = false;
                sfx_play("ERR");
                sdui_set_status_line("Disconnected - Press A Reconnect", 1);
            }
            if (down & KEY_A) {
                sdui_set_status_line("Reconnecting...", 6);
                bool ok = false;
                if (sdui_get_saved_token()[0]) {
                    ok = perform_auth_handshake(true);
                }
                if (!ok && g_user[0] && g_pass[0]) {
                    sdui_reset_auth();
                    ok = perform_auth_handshake(false);
                }
                if (ok) {
                    wasConnected = true;
                    sdui_prepare_session_screen();
                    sdui_set_status_line("Reconnected!", 2);
                } else {
                    sdui_set_status_line("Reconnect failed - Press A", 1);
                }
            }
        }
    }

    return 0;
}
