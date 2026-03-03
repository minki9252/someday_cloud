// 유틸리티 함수 소스파일
// 엔터 입력받기 등 자주 쓰이는 예외처리를 위한 함수들

#include "client_util.h"
#include <string.h>
#include <regex.h>
#include <termios.h>
#include <unistd.h>
#include <openssl/sha.h>
#include <ctype.h>
#include <stdlib.h>

// [주의] 다른 파일(main이나 ui)에서 정의될 전역 변수를 참조함
extern char recipient_history[10][64];
extern int history_count;

// 엔터 입력받기
void enter() {
    printf("\n\n\n(엔터 입력 ...)");
    while(getchar() != '\n');
}

// 사용자 선택 입력 함수(숫자만 가능하게 예외처리)
int get_choice() {    
    int selection;
    printf(">> 번호 선택 : ");
    int get_digit = scanf("%d", &selection);
    int get_ch = getchar();
    if (get_ch != '\n')
        while (getchar() != '\n');
    if (get_digit != 1 || get_ch != '\n')
        return -1;
    else
        return selection;
}

// 이메일 형식 확인
bool is_valid_email_regex(const char *email) {
    regex_t regex;
    int ret;
    const char* pattern = "^[a-zA-Z0-9._%+-]+@[a-zA-Z0-9.-]+\\.[a-zA-Z]{2,}$";
    if (regcomp(&regex, pattern, REG_EXTENDED) != 0) return false;
    ret = regexec(&regex, email, 0, NULL, 0);
    regfree(&regex);
    return (ret == 0);
}

// 입력과 취소(/c) 체크
bool get_input_or_cancel(const char* prompt, char* buffer) {
    printf("%s", prompt);
    scanf("%s", buffer);
    while(getchar() != '\n'); 
    if (strcmp(buffer, "/c") == 0) {
        printf("\n[시스템] 취소를 선택하셨습니다.\n");
        enter();        
        return false;
    }
    return true;
}

// 한글 이름 검사 (UTF-8)
bool is_valid_korean_name(const char *name) {
    int byte_len = strlen(name);
    if (byte_len == 0 || byte_len > 18) return false;
    int i = 0, char_count = 0;
    while (name[i] != '\0') {
        if (name[i] == ' ') return false;
        unsigned char c = (unsigned char)name[i];
        if (c < 0x80) return false;
        i += 3; char_count++;
    }
    return (char_count <= 6);
}

// 비밀번호 SHA-256 해싱
void hash_password(const char* pw, char* output) {
    unsigned char hash[SHA256_DIGEST_LENGTH];
    SHA256((unsigned char*)pw, strlen(pw), hash);
    for(int i = 0; i < SHA256_DIGEST_LENGTH; i++) {
        sprintf(output + (i * 2), "%02x", hash[i]);
    }
}

// 비밀번호 마스킹 처리
bool get_password_masked(const char* prompt, char *buffer, int max_len) {
    struct termios oldt, newt;
    int i = 0;
    char ch;
    printf("%s", prompt);
    tcgetattr(STDIN_FILENO, &oldt);
    newt = oldt;
    newt.c_lflag &= ~(ECHO | ICANON);
    tcsetattr(STDIN_FILENO, TCSANOW, &newt);
    while (i < max_len - 1) {
        ch = getchar();
        if (ch == '\n' || ch == '\r') break;
        else if (ch == 127 || ch == 8) {
            if (i > 0) { i--; printf("\b \b"); }
        } else {
            buffer[i++] = ch;
            printf("*");
        }
    }
    buffer[i] = '\0';
    tcsetattr(STDIN_FILENO, TCSANOW, &oldt);
    printf("\n");
    if (strcmp(buffer, "/c") == 0) {
        printf("\n[시스템] 취소를 선택하셨습니다.\n");
        enter(); return false;
    }
    return true;
}

// 화살표 지원 입력 함수 (최근 기록 불러오기)
bool get_input_with_history(const char* prompt, char* buffer) {
    struct termios oldt, newt;
    int h_idx = -1, b_idx = 0;
    char ch;
    printf("%s", prompt);
    tcgetattr(STDIN_FILENO, &oldt);
    newt = oldt;
    newt.c_lflag &= ~(ECHO | ICANON);
    tcsetattr(STDIN_FILENO, TCSANOW, &newt);
    memset(buffer, 0, 64);

    while (1) {
        ch = getchar();
        if (ch == '\n' || ch == '\r') break;

        if (ch == 27) { // 화살표 키 처리
            if (getchar() == '[') {
                char arrow = getchar();
                if (arrow == 'A' && history_count > 0) { // 위 화살표
                    h_idx = (h_idx + 1) % history_count;
                    while (b_idx > 0) { printf("\b \b"); b_idx--; }
                    strcpy(buffer, recipient_history[h_idx]);
                    b_idx = strlen(buffer);
                    printf("%s", buffer);
                } else if (arrow == 'B' && history_count > 0 && h_idx >= 0) { // 아래 화살표
                    h_idx--;
                    while (b_idx > 0) { printf("\b \b"); b_idx--; }
                    if (h_idx >= 0) strcpy(buffer, recipient_history[h_idx]);
                    else buffer[0] = '\0';
                    b_idx = strlen(buffer);
                    printf("%s", buffer);
                }
            }
        } else if (ch == 127 || ch == 8) { // 백스페이스
            if (b_idx > 0) { 
                b_idx--; 
                printf("\b \b"); 
                buffer[b_idx] = '\0'; // 글자를 지울 때마다 널 문자로 닫기
                h_idx = -1; 
            }
        } else {
            if (b_idx < 63) { 
                buffer[b_idx++] = ch; 
                printf("%c", ch); 
                buffer[b_idx] = '\0'; // 글자를 쓸 때마다 널 문자로 안전하게 닫기
                h_idx = -1; 
            }
        }
    }
    tcsetattr(STDIN_FILENO, TCSANOW, &oldt);
    printf("\n");

    if (strcmp(buffer, "/c") == 0) {
        return false; 
    }
    return (b_idx > 0);
}

// 비밀번호 규칙 검사
int is_valid_pw(const char* pw) {
    int len = strlen(pw);
    if (len < 8 || len > 12) return 0;
    int has_alpha = 0, has_num = 0;
    for(int i = 0; pw[i]; i++) {
        if (isalpha(pw[i])) has_alpha = 1;
        if (isdigit(pw[i])) has_num = 1;
        if (isspace(pw[i])) return 0;
    }
    return (has_alpha && has_num);
}

// UTF-8 안전하게 자르기
void truncate_utf8_safe(char* str, int max_bytes) {

    int len = strlen(str);
    if (len <= max_bytes) return;
    int end = max_bytes;
    while (end > 0 && (unsigned char)str[end] >= 0x80 && (unsigned char)str[end] <= 0xBF) end--;
    unsigned char first_byte = (unsigned char)str[end];
    int char_len = 1;
    if (first_byte >= 0xF0) char_len = 4;
    else if (first_byte >= 0xE0) char_len = 3;
    else if (first_byte >= 0xC0) char_len = 2;
    if (end + char_len > max_bytes) str[end] = '\0';
    else str[end + char_len] = '\0';
}

// 