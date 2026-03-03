// UI 로직/기능 구현을 담당하는 헤더파일
// 전역 변수 및 함수 프로토타입 작성

#ifndef CLIENT_UI_H
#define CLIENT_UI_H

#include <jansson.h>
#include <stdbool.h>

// [1] 전역 변수 공유 (main에서 실제 선언될 변수들)
extern char current_email[64];              // 현재 로그인한 계정
extern char current_name[32];               // 현재 로그인한 사용자 이름
extern char display_email[64];              // 현재 로그인한 사용자의 닉메일
extern char starting_msg[513];              // 시작 메시지
extern char ending_msg[513];                // 마침 메시지
extern char current_class[10];              // 현재 클래스
extern char recipient_history[10][64];      // 받을 사람 계정 기록
extern int history_count;                   // 받을 사람 계정 개수
extern int reset_program;                   // 회원 탈퇴 시 처음 화면으로 돌아가기 위한 플래그

// [2] 주요 기능 함수 선언
void do_signup();                               // 회원가입 함수
void do_login();                                // 로그인 함수
void do_reset_password_locked(const char* email);   // 잠금 해제용 비밀번호 재설정 함수
void main_menu();                               // 메인메뉴
void admin_menu();                              // 관리자용 메뉴
void do_admin_kick_user();                      // 관리자 - 강제 탈퇴
void do_admin_broadcast();                  
void file_menu();                               // 파일 선택 메뉴
void message_menu();                            // 메시지 메뉴
void do_send_message();                         // 메시지 전송 함수
void check_message_menu();                      // 메시지 확인 세부 메뉴
void settings_menu();                           // 설정 메뉴
void file_settings_menu();                      // 파일 설정 메뉴
void message_settings_menu();                   // 메시지 설정 메뉴
void do_set_special_message(int type);          // 시작 메시지 및 끝 메시지 변경
void block_management_menu();                   // 수신 거부 관리 메뉴
void personal_settings_menu();                  // 개인 설정 메뉴
void do_manage_plan();                          // 개인 설정 - 요금제 확인 및 변경 
void personal_change_menu();                    // 개인 설정 - 개인정보 변경 메뉴
void do_change_name();                          // 개인설정메뉴 - 개인정보 변경(이름 변경)
void do_change_password();                      // 개인설정메뉴 - 개인정보 변경(비밀번호 변경)
void get_history_filename(char* filename);      // 히스토리 파일 이름 생성 (예: history_naji1228@naver.com.txt)
void load_history();                            // 파일에서 히스토리 불러오기
void add_to_history(const char* email);         // 히스토리에 새 이메일 추가 (중복 제거 및 최신화)
void do_set_nickmail();                         // 발송이메일 변경
void do_delete_account();                       // 회원 탈퇴

#endif