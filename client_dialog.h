// 팝업모듈 (Zenity나 PowerShell창을 띄우는 로직만 모음)

#ifndef CLIENT_DIALOG_H
#define CLIENT_DIALOG_H

#include <stdbool.h>
#include <stddef.h>

// 기반 팝업 함수 선언
bool confirm_dialog(const char* title, const char* msg);
void show_warning_dialog(const char* title, const char* msg);
bool input_dialog(const char* title, const char* msg, char* buffer, size_t max_len);

#endif