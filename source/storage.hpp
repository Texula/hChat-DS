#ifndef HCHAT_STORAGE_HPP
#define HCHAT_STORAGE_HPP

#include <stddef.h>

bool storage_init();
bool storage_load_token(char* out, size_t maxLen);
bool storage_save_token(const char* token);
void storage_clear_token();

#endif
