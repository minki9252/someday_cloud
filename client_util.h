// 유틸리티 함수 헤더파일
// client_util.c에 들어갈 함수의 프로토타입 작성

#ifndef CLIENT_UTIL_H
#define CLIENT_UTIL_H

#include <stdio.h>
#include <stdbool.h>
#include "protocol.h"  // [중요] 여기서 불러오면 색상 코드를 바로 쓸 수 있어!

// [함수 프로토타입 선언]
void enter();                                                               // 엔터 입력받기
int get_choice();                                                           // 사용자 선택 입력 함수(예외처리 - 숫자만 가능하게)
bool is_valid_email_regex(const char *email);                               // 이메일 형식 확인하는 함수(회원가입 시)
bool get_input_or_cancel(const char* prompt, char* buffer);                 // 입력과 취소 체크를 동시에 하는 함수
bool is_valid_korean_name(const char *name);                                // 이름 검사 함수 : 한글만 허용(UTF-8), 공백 불가, 최대 6글자
void hash_password(const char* pw, char* output);                           // 비밀번호 SHA-256 해싱 함수
bool get_password_masked(const char* prompt, char *buffer, int max_len);    // 비밀번호 마스킹 처리 함수
bool get_input_with_history(const char* prompt, char* buffer);              // 화살표 지원 입력 함수(이전 보냈던 사람에게 보내고 싶을 때 사용)
int is_valid_pw(const char* pw);                                            // 비밀번호 규칙 검사 (영문+숫자, 8~12자)
void truncate_utf8_safe(char* str, int max_bytes);                          // UTF-8 문자가 중간에 잘리지 않도록 안전하게 자르는 함수(최종 메시지를 위해)

#endif