#include "net.hpp"

#include <nds.h>
#include <dswifi9.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <sys/ioctl.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static int g_sock = -1;
static bool g_connected = false;
static char g_rxBuf[4096];
static int g_rxLen = 0;
static int g_pingFrames = 0;

static const int PING_INTERVAL_FRAMES = 1800; // ~30s at 60 FPS

bool net_init_wifi() {
    if (!Wifi_InitDefault(WFC_CONNECT)) {
        return false;
    }

    int maxWaitFrames = 60 * 30; // 30s safety cap
    while (maxWaitFrames-- > 0) {
        int status = Wifi_AssocStatus();
        if (status == ASSOCSTATUS_ASSOCIATED) {
            return true;
        }
        if (status == ASSOCSTATUS_CANNOTCONNECT) {
            return false;
        }
        swiWaitForVBlank();
    }
    return false;
}

void net_disconnect() {
    if (g_sock >= 0) {
        closesocket(g_sock);
        g_sock = -1;
    }
    g_connected = false;
    g_rxLen = 0;
    g_pingFrames = 0;
}

bool net_connect() {
    net_disconnect();

    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) {
        return false;
    }

    struct sockaddr_in server;
    memset(&server, 0, sizeof(server));
    server.sin_family = AF_INET;
    server.sin_port = htons(SERVER_PORT);
    server.sin_addr.s_addr = inet_addr(SERVER_IP);

    if (connect(sock, (struct sockaddr*)&server, sizeof(server)) < 0) {
        closesocket(sock);
        return false;
    }

    int nonBlock = 1;
    ioctl(sock, FIONBIO, &nonBlock);
#ifdef TCP_NODELAY
    int nodelay = 1;
    setsockopt(sock, IPPROTO_TCP, TCP_NODELAY, &nodelay, sizeof(nodelay));
#endif

    g_sock = sock;
    g_connected = true;
    g_rxLen = 0;
    g_pingFrames = 0;
    return true;
}

bool net_is_connected() {
    return g_connected && g_sock >= 0;
}

bool net_send_line(const char* fmt, ...) {
    if (!net_is_connected() || !fmt) {
        return false;
    }

    char out[512];
    va_list args;
    va_start(args, fmt);
    int n = vsnprintf(out, sizeof(out) - 2, fmt, args);
    va_end(args);

    if (n < 0) {
        return false;
    }
    if (n >= (int)(sizeof(out) - 2)) {
        n = (int)(sizeof(out) - 2);
    }

    while (n > 0 && (out[n - 1] == '\n' || out[n - 1] == '\r')) {
        n--;
    }
    out[n++] = '\n';
    out[n] = '\0';

    int totalSent = 0;
    while (totalSent < n) {
        int sent = send(g_sock, out + totalSent, n - totalSent, 0);
        if (sent > 0) {
            totalSent += sent;
        } else if (sent == 0) {
            net_disconnect();
            return false;
        } else {
            if (errno == EWOULDBLOCK || errno == EAGAIN) {
                return false;
            }
            net_disconnect();
            return false;
        }
    }
    return true;
}

void net_poll(void (*on_line)(const char* line)) {
    if (!net_is_connected()) {
        return;
    }

    char tmp[512];
    for (int iter = 0; iter < 4 && net_is_connected(); iter++) {
        int bytes = recv(g_sock, tmp, sizeof(tmp), 0);
        if (bytes > 0) {
            int offset = 0;
            while (offset < bytes) {
                int space = (int)sizeof(g_rxBuf) - 1 - g_rxLen;
                if (space <= 0) {
                    // Single line exceeded rxBuf without newline; drop it cleanly
                    g_rxLen = 0;
                    space = (int)sizeof(g_rxBuf) - 1;
                }
                int copyLen = bytes - offset;
                if (copyLen > space) {
                    copyLen = space;
                }
                memcpy(g_rxBuf + g_rxLen, tmp + offset, copyLen);
                g_rxLen += copyLen;
                offset += copyLen;
                g_rxBuf[g_rxLen] = '\0';

                char* start = g_rxBuf;
                char* nl = NULL;
                while ((nl = (char*)memchr(start, '\n', g_rxLen - (int)(start - g_rxBuf))) != NULL) {
                    int lineLen = (int)(nl - start);
                    while (lineLen > 0 && start[lineLen - 1] == '\r') {
                        start[lineLen - 1] = '\0';
                        lineLen--;
                    }
                    *nl = '\0';
                    if (on_line && lineLen > 0) {
                        on_line(start);
                    }
                    start = nl + 1;
                }

                int remaining = g_rxLen - (int)(start - g_rxBuf);
                if (start != g_rxBuf && remaining > 0) {
                    memmove(g_rxBuf, start, remaining);
                }
                g_rxLen = remaining;
                g_rxBuf[g_rxLen] = '\0';
            }
        } else if (bytes == 0) {
            net_disconnect();
            return;
        } else {
            if (errno == EWOULDBLOCK || errno == EAGAIN) {
                break;
            }
            net_disconnect();
            return;
        }
    }

    if (net_is_connected()) {
        g_pingFrames++;
        if (g_pingFrames >= PING_INTERVAL_FRAMES) {
            g_pingFrames = 0;
            net_send_line("PING");
        }
    }
}
