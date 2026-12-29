#include "storage.hpp"

#include <fat.h>
#include <stdio.h>
#include <string.h>

static const char* TOKEN_PATH = "/hchat_token.dat";
static bool g_fatReady = false;

bool storage_init() {
    g_fatReady = fatInitDefault();
    return g_fatReady;
}

bool storage_load_token(char* out, size_t maxLen) {
    if (!g_fatReady || !out || maxLen < 2) return false;
    out[0] = '\0';

    FILE* f = fopen(TOKEN_PATH, "rb");
    if (!f) return false;

    size_t n = fread(out, 1, maxLen - 1, f);
    fclose(f);
    out[n] = '\0';

    while (n > 0 && (out[n - 1] == '\r' || out[n - 1] == '\n' || out[n - 1] == ' ')) {
        out[--n] = '\0';
    }
    return n >= 8;
}

bool storage_save_token(const char* token) {
    if (!g_fatReady || !token || !token[0]) return false;

    FILE* f = fopen(TOKEN_PATH, "wb");
    if (!f) return false;

    size_t len = strlen(token);
    size_t written = fwrite(token, 1, len, f);
    fclose(f);
    return written == len;
}

void storage_clear_token() {
    if (!g_fatReady) return;
    remove(TOKEN_PATH);
}
