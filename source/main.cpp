#include <nds.h>
#include <stdio.h>
#include <string.h>

#include "net.hpp"
#include "sdui.hpp"
#include "sfx.hpp"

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
        sfx_tick();
        int c = keyboardUpdate();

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

    if (useToken && sdui_get_saved_token()[0]) {
        net_send_line("TOKEN|%s", sdui_get_saved_token());
    } else {
        net_send_line("LOGIN|%s|%s", g_user, g_pass);
    }

    int timeoutFrames = 60 * 15; // 15s timeout
    while (timeoutFrames-- > 0 && net_is_connected()) {
        swiWaitForVBlank();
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

static void login_flow() {
    while (1) {
        sdui_show_boot_screen();
        printf("=== hChat-DS ===\n");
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
            sfx_tick();
            scanKeys();
            if (keysDown() & KEY_A) break;
        }
    }
}

int main(void) {
    sdui_init();
    sfx_init();

    sdui_select_top_console();
    printf("=== hChat-DS ===\n");
    printf("Connecting to WiFi...\n");

    if (!net_init_wifi()) {
        printf("\x1b[31mWiFi failed!\x1b[39m\nCheck DS WiFi settings.\n");
        while (1) {
            swiWaitForVBlank();
        }
    }

    login_flow();

    bool wasConnected = true;
    while (1) {
        swiWaitForVBlank();
        scanKeys();
        u32 down = keysDown();

        sfx_tick();
        sdui_tick();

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
