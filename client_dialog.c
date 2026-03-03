// 팝업모듈 (Zenity나 PowerShell창을 띄우는 로직만 모음)

#include "client_dialog.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// 팝업 구현 로직 그대로 유지
bool confirm_dialog(const char* title, const char* msg) {
    char command[1024];
    snprintf(command, sizeof(command), "zenity --question --title=\"%s\" --text=\"%s\" --width=300", title, msg);
    return (system(command) == 0);
}

void show_warning_dialog(const char* title, const char* msg) {
    char command[1024];
    snprintf(command, sizeof(command), "zenity --warning --title=\"%s\" --text=\"%s\" --width=300", title, msg);
    system(command);
}

bool input_dialog(const char* title, const char* msg, char* buffer, size_t max_len) {
    char command[1024];
    snprintf(command, sizeof(command), "zenity --entry --title=\"%s\" --text=\"%s\" --width=300", title, msg);
    FILE *f = popen(command, "r");
    if (f && fgets(buffer, max_len, f)) {
        buffer[strcspn(buffer, "\n")] = 0;
        pclose(f);
        return strlen(buffer) > 0;
    }
    if (f) pclose(f);
    return false;
}