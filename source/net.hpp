#ifndef HCHAT_NET_HPP
#define HCHAT_NET_HPP

#define SERVER_PORT 5050
#define SERVER_IP   "37.143.163.56"

bool net_init_wifi();
bool net_connect();
void net_disconnect();
bool net_is_connected();

bool net_send_line(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
void net_poll(void (*on_line)(const char* line));

#endif
