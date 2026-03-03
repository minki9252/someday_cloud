// UI 로직을 담당하는 소스파일
// 거의 대부분의 함수는

#include "client_ui.h"
#include "client_util.h"
#include "client_network.h"
#include "client_file.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// [!] 중요: 여기서 사용하는 전역 변수나 소켓은 client_network.h에 선언된걸 사용함

// 메인 메뉴
void main_menu()
{
    while (1)
    {

        if (reset_program == 1) return;
        system("clear"); 
        printf("\n=============== 언젠가는 슬기로울 클라우드 ===============\n");
        printf("\n이  름 : %s 님", current_name);
        printf("\n계  정 : %s", current_email);
        printf("\n요금제 : [ %s ] \n\n", current_class);
        printf("1. 파일\n");
        printf("2. 메시지\n");
        printf("3. 설정\n");
        printf("0. 로그아웃\n"); 
        printf("==========================================================\n");

        int choice = get_choice();
        
        // 관리자 모드 진입
        if (strcmp(current_email, ADMIN_EMAIL) == 0 && choice == atoi(ADMIN_NUM)) {
            admin_menu(); 
            continue;
        }

        if (choice == -1) 
        {
            printf("\n잘못된 입력입니다. 숫자만 입력하세요 !\n");
            enter();
            continue;
        }
        else if (choice == 1) file_menu();
        else if (choice == 2) message_menu();
        else if (choice == 3) settings_menu();
        else if (choice == 0) { // 로그인 페이지로 돌아감
            memset(current_email, 0, sizeof(current_email));
            memset(current_name, 0, sizeof(current_name));
            
            // 로그아웃 시 히스토리 배열과 카운트도 초기화합니다.
            memset(recipient_history, 0, sizeof(recipient_history));
            history_count = 0;
            
            printf("\n\n로그아웃 하겠습니다 .. ");
            enter();
            return;
        }
        else 
        {
            printf("\n0 ~ 3번 중에 선택해주세요!\n");
            enter();
            continue;
        }
    }
}

// [client_ui.c 하단에 추가]

// 관리자 전용 메뉴
void admin_menu() {

    while (1) {

        system("clear");
        printf("\n" ANSI_BG_RED " [ 관리자 모드 ] " ANSI_RESET "\n\n");
        printf("1. 유저 강제 탈퇴\n");
        printf("2. 단체 메시지 보내기 (전체 공지)\n");
        printf("0. 관리자 모드 종료 (뒤로 가기)\n");
        printf("====================================\n");

        int choice = get_choice();

        if (choice == -1) 
        {
            printf("\n잘못된 입력입니다. 숫자만 입력하세요 !\n");
            enter();
            continue;
        }
        else if (choice == 1) do_admin_kick_user();
        else if (choice == 2) do_admin_broadcast();
        else if (choice == 0) return;
        else {
            printf("\n0 ~ 2번 중에 선택해주세요!\n");
            enter();
        }
    }
}

// 관리자 모드 기능 1. 유저 강제 탈퇴
void do_admin_kick_user() {

    char target_email[64];
    while(1) {
        system("clear");
        printf("\n--- [ 유저 강제 탈퇴 (영구 차단) ] ---\n");
        
        // 실제 있는 유저인지 확인하기
        if (!get_input_or_cancel("\n탈퇴시킬 유저 Email 입력(취소 : /c) : ", target_email)) return;

        if (!is_valid_email_regex(target_email)) {
            printf("\n\n[오류] 올바른 이메일 형식이 아닙니다.\n");
            enter();
            continue;
        }

        // 본인(관리자)은 탈퇴시킬 수 없게 방어
        if (strcmp(target_email, ADMIN_EMAIL) == 0 || strcmp(target_email, ADMIN_NICKMAIL) == 0) {
            printf("\n" ANSI_COLOR_RED "[오류] 관리자 본인 또는 관리자 전용 계정은 강제 탈퇴시킬 수 없습니다." ANSI_RESET "\n");
            enter(); 
            continue;
        }

        printf("\n\n정말 이 유저를 강제 탈퇴시키겠습니까?\n\n" ANSI_COLOR_RED "!!! 한 번 차단되면 영구적으로 복구가 불가능합니다 !!!" ANSI_RESET "\n");
        printf("진행하시겠습니까? (Y / N) : ");
        char confirm[10];
        scanf("%s", confirm);
        while(getchar() != '\n');

        if (strcmp(confirm, "Y") == 0 || strcmp(confirm, "y") == 0) {
            send_json_data(KICKED_BY_ADMIN, json_pack("{s:s}", "email", target_email));

            Header res_head;
            if (recv(global_sock, &res_head, sizeof(res_head), 0) > 0) {
                char* buf = malloc(res_head.length + 1);
                recv(global_sock, buf, res_head.length, 0);
                buf[res_head.length] = '\0';
                
                json_t* res = json_loads(buf, 0, NULL);
                if (res && strcmp(json_string_value(json_object_get(res, "status")), "success") == 0) {
                    printf("\n" ANSI_COLOR_GREEN "[성공] 유저가 정상적으로 강제 탈퇴 및 차단되었습니다." ANSI_RESET "\n");
                } else {
                    printf("\n" ANSI_COLOR_RED "[실패] 해당 유저를 찾을 수 없거나 탈퇴 처리에 실패했습니다." ANSI_RESET "\n");
                }
                free(buf); json_decref(res);
            }
        } else {
            printf("\n취소되었습니다.\n");
        }
        enter();
    }
}

// 관리자 모드 기능 2. 단체 메시지 보내기 로직
void do_admin_broadcast() {
    char content[1100];

    while(1) {
        system("clear");
        printf("\n--- [ 전체 유저 단체 메시지 발송 ] ---\n");
        printf("\n관리자 닉메일 : %s", ADMIN_NICKMAIL);
        printf("\n공지 내용을 입력하세요 (최대 1024Bytes, 취소 : /c)\n>> ");

        // 메시지 내용 입력
        if (fgets(content, sizeof(content), stdin) == NULL) return;
        content[strcspn(content, "\n")] = 0;

        if (strcmp(content, "/c") == 0) {
            printf("\n[시스템] 메시지 발송을 취소합니다.\n");
            enter(); return;
        }

        printf("\n모든 유저에게 이 메시지를 발송하시겠습니까? (Y / N) : ");
        char confirm[10];
        scanf("%s", confirm);
        while(getchar() != '\n');

        if (strcmp(confirm, "Y") == 0 || strcmp(confirm, "y") == 0) {
            send_json_data(BROADCAST_MSG, json_pack("{s:s}", "content", content));

            Header res_head;
            if (recv(global_sock, &res_head, sizeof(res_head), 0) > 0) {
                char* buf = malloc(res_head.length + 1);
                recv(global_sock, buf, res_head.length, 0);
                buf[res_head.length] = '\0';
                
                json_t* res = json_loads(buf, 0, NULL);
                if (res && strcmp(json_string_value(json_object_get(res, "status")), "SUCCESS") == 0) {
                    printf("\n" ANSI_COLOR_GREEN "[성공] 전체 유저에게 메시지를 발송했습니다." ANSI_RESET "\n");
                } else {
                    printf("\n" ANSI_COLOR_RED "[실패] 메시지 발송 중 오류가 발생했습니다." ANSI_RESET "\n");
                }
                free(buf); json_decref(res);
                enter();
                return;
            }
        }
        else if (strcmp(confirm, "N") == 0 || strcmp(confirm, "n") == 0) {
            printf("\n[취소] 처음(이메일 입력)부터 다시 작성합니다.\n");
            enter();
            continue; 
        }
        else {
            printf("\n[오류] Y 또는 N만 입력해주세요 !");
            enter();
            continue;
        }
        enter();
    }    
}

// 회원가입 전체 과정을 담당하는 함수
void do_signup() {
    reset_program = 0;  // 이전 탈퇴 플래그 초기화
    system("clear");
    char name[32], email[64], pw[32], pw_confirm[32], hashed_pw[65], auth_input[10];

    printf("\n=== [회원가입 단계 (취소 : /c)] ===\n");

    // 이름 입력 및 검증 (한글 6자)
    while (1) {
        if (!get_input_or_cancel("\n\n이름 입력 (한글 6자) : ", name)) return;

        if (is_valid_korean_name(name)) break; // 아까 만든 검사 함수 사용
        printf("\n\n[오류] 이름 형식이 맞지 않습니다.\n");
    }

    // [STEP 2] 이메일 입력 및 중복 체크
    while (1) {
        if (!get_input_or_cancel("\nEmail 입력 : ", email)) return;

        if (!is_valid_email_regex(email)) {
            printf("\n\n[오류] 올바른 이메일 형식이 아닙니다.\n");
            continue;
        }

        printf("\n[시스템] 중복 확인 중...\n");
        send_json_data(EMAIL_AUTHCODE, json_pack("{s:s, s:s}", "email", email, "mode", "SIGNUP"));

        Header res_head;
        // 1. 서버로부터 통합 응답(성공/중복/에러)을 받습니다.
        if (recv(global_sock, &res_head, sizeof(res_head), 0) > 0) {
            char* res_buf = (char*)malloc(res_head.length + 1);
            recv(global_sock, res_buf, res_head.length, 0);
            res_buf[res_head.length] = '\0';

            json_t* res_json = json_loads(res_buf, 0, NULL);
            const char* status = json_string_value(json_object_get(res_json, "status"));

            if (strcmp(status, "DUPLICATED") == 0) {
                printf("\n[오류] 이미 존재하는 이메일입니다.\n");
                free(res_buf); json_decref(res_json);
                continue; // 다시 이메일 입력받기
            }
            else if (strcmp(status, "BLOCKED") == 0) { // 추가된 부분
                printf("\n" ANSI_COLOR_RED "[경고] 해당 계정은 관리자에 의해 영구 차단되었습니다." ANSI_RESET "\n");
                printf("이 계정으로는 다시 가입할 수 없습니다.\n");
                free(res_buf); json_decref(res_json);
                enter();
                return; // 가입 절차 종료
            }
            else if (strcmp(status, "SUCCESS") == 0) {
                printf("\n[완료] 사용 가능한 이메일이며, 인증번호가 발송되었습니다 !\n");
                free(res_buf); json_decref(res_json);

                // --- 여기서 바로 인증번호 입력 루프로 진입합니다 ---
                while(1) {
                    if (!get_input_or_cancel("인증번호 6자리 입력 : ", auth_input)) return;

                    send_json_data(VERIFY_CODE, json_pack("{s:s, s:s}", "email", email, "code", auth_input));
                    
                    Header v_head;
                    if (recv(global_sock, &v_head, sizeof(v_head), 0) > 0) {
                        char* v_buf = (char*)malloc(v_head.length + 1);
                        recv(global_sock, v_buf, v_head.length, 0);
                        v_buf[v_head.length] = '\0';

                        json_t* v_json = json_loads(v_buf, 0, NULL);
                        const char* v_status = json_string_value(json_object_get(v_json, "status"));

                        if (strcmp(v_status, "SUCCESS") == 0) {
                            printf("\n인증 성공! 다음 단계로 이동합니다.\n");
                            free(v_buf); json_decref(v_json);
                            break; // 인증 루프 탈출 -> 비밀번호 입력으로!
                        } else {
                            printf("\n[실패] 인증번호가 틀렸습니다. 다시 입력하세요.\n");
                        }
                        free(v_buf); json_decref(v_json);
                    }
                }
                break; // 다음 단계(인증번호 입력)로 진행
            } 
            else {
                printf("\n[오류] 메일 발송에 실패했습니다. (상태: %s)\n", status);
                free(res_buf); json_decref(res_json);
                return;
            }
        }
    }

    while (1) {
        // 비밀번호 입력 (마스킹 적용 및 취소 체크)
        printf("\n\n--- 비밀번호 조건 (영문+숫자 8~12자) ---");
        if (!get_password_masked("\n비밀번호 입력 : ", pw, sizeof(pw))) return;

        if (!is_valid_pw(pw)) {
            printf("[오류] 비밀번호 규칙을 확인해주세요.\n");
            continue;
        }

        // 비밀번호 확인 입력 (마스킹 적용 및 취소 체크)
        if (!get_password_masked("비밀번호 확인 : ", pw_confirm, sizeof(pw_confirm))) return;

        if (strcmp(pw, pw_confirm) == 0) break;
        printf("[오류] 비밀번호가 일치하지 않습니다.\n");
    }

    // SHA-256 해싱 및 최종 전송
    hash_password(pw, hashed_pw);
    send_json_data(SIGNUP, json_pack("{s:s, s:s, s:s}", "email", email, "pw", hashed_pw, "name", name));

    printf("\n[시스템] 회원가입 요청을 전송했습니다. 서버의 응답을 기다립니다...\n");
    
    // --- 서버의 최종 가입 결과 응답을 읽어서 버퍼 비우기 ---
    Header final_head;
    if (recv(global_sock, &final_head, sizeof(final_head), 0) > 0) {
        if (final_head.length > 0) {
            char* final_buf = (char*)malloc(final_head.length + 1);
            int received = recv(global_sock, final_buf, final_head.length, 0);
            
            if (received > 0) {
                final_buf[received] = '\0'; // [중요] 반드시 NULL 문자로 끝을 닫아줘야 합니다.

                json_error_t error;
                json_t* f_json = json_loads(final_buf, 0, &error);
                
                if (f_json) {
                    json_t* status_obj = json_object_get(f_json, "status");
                    if (status_obj && json_is_string(status_obj)) {
                        const char* f_status = json_string_value(status_obj);
                        
                        if (strcmp(f_status, "SUCCESS") == 0) {
                            printf("\n" ANSI_COLOR_GREEN "[성공] 회원가입이 최종 완료되었습니다 ! 로그인해 주세요." ANSI_RESET "\n");
                        } else {
                            printf("\n" ANSI_COLOR_RED "[실패] 회원가입에 실패했습니다. (서버 응답: %s)" ANSI_RESET "\n", f_status);
                        }
                    }
                    json_decref(f_json);
                } else {
                    fprintf(stderr, "\n[오류] JSON 파싱 에러: %s\n", error.text);
                }
            }
            free(final_buf);
        }
    }
    enter(); // 메시지를 볼 시간을 잠시 줍니다.
}

// 로그인 함수
void do_login() {
    reset_program = 0;  // 이전 탈퇴 플래그 초기화
    char email[64], pw[32], hashed_pw[65];
    
    while(1) {

        system("clear");
        printf("\n=== [ 로그인 단계 (취소 : /c) ] ===\n");
        
        while(1) {
            if (!get_input_or_cancel("\nEmail 입력 : ", email)) return; // /c 입력 시 초기 화면으로
            
            // 정규표현식으로 형식 확인 (이미 정의된 함수 사용)
            if (is_valid_email_regex(email)) {
                break; // 올바른 형식이면 비밀번호 입력 단계로 이동
            }
            
            printf("\n" ANSI_COLOR_RED "[오류] 올바른 이메일 형식이 아닙니다. 다시 입력해주세요." ANSI_RESET "\n");
        }
        if (!get_password_masked("\nPassword 입력 : ", pw, sizeof(pw))) return;

        // 비밀번호 해싱 후 서버 전송
        hash_password(pw, hashed_pw);
        send_json_data(LOGIN, json_pack("{s:s, s:s}", "email", email, "pw", hashed_pw));

        Header res_head;
        if (recv(global_sock, &res_head, sizeof(res_head), 0) > 0) {
            // 동적 메모리 할당 체크
            char* buf = malloc(res_head.length + 1);
            if (!buf) {
                printf("\n[오류] 메모리 할당 실패\n");
                continue;
            }

            recv(global_sock, buf, res_head.length, 0);
            buf[res_head.length] = '\0';

            // JSON 로드 및 널 체크 (안정성 강화)
            json_error_t j_err;
            json_t* res_json = json_loads(buf, 0, &j_err);
            if (!res_json) {
                printf("\n[오류] 서버 응답 파싱 실패 : %s\n", j_err.text);
                free(buf);
                continue;
            }

            const char* status = json_string_value(json_object_get(res_json, "status"));
            if (!status) {
                printf("\n[오류] 서버 응답 형식이 올바르지 않습니다.\n");
                free(buf); json_decref(res_json);
                continue;
            }

            // --- 상태별 처리 ---
            if (strcmp(status, "SUCCESS") == 0) {
                strcpy(current_email, email);
                strcpy(current_name, json_string_value(json_object_get(res_json, "name")));

                const char* nick = json_string_value(json_object_get(res_json, "nickmail"));
                const char* s_msg = json_string_value(json_object_get(res_json, "start_msg"));
                const char* e_msg = json_string_value(json_object_get(res_json, "end_msg"));
                const char* class = json_string_value(json_object_get(res_json, "class"));
                if (nick) strcpy(display_email, nick);
                if (s_msg) strcpy(starting_msg, s_msg);
                if (e_msg) strcpy(ending_msg, e_msg);
                if (class) strcpy(current_class, class);

                printf("\n" ANSI_COLOR_GREEN "[성공] %s님 환영합니다 !" ANSI_RESET "\n", current_name);
                
                free(buf); json_decref(res_json);
                enter();
                load_history(); // 로그인 성공 시 히스토리 로드
                main_menu();
                return;
            } 
            else if (strcmp(status, "LOCKED") == 0) {
                // [요구사항] 5회 이상 실패 시 잠금 처리 및 강제 재설정 이동
                printf("\n" ANSI_COLOR_RED "[경고] 로그인에 5회 이상 실패하셨습니다." ANSI_RESET "\n"); // 마지막 테스트에선 주석처리하기
                printf("계정 보호를 위해 비밀번호를 재설정해야 합니다.\n");
                enter();
                
                // 강제 재설정 함수 호출 (인증 포함)
                do_reset_password_locked(email); 
                
                free(buf); json_decref(res_json);
                return; // 재설정 후 다시 초기화면
            } 
            else {
                // [요구사항] 남은 기회 표시 
                int rem = json_integer_value(json_object_get(res_json, "remaining"));
                // printf("\n" ANSI_COLOR_RED "[실패] 로그인에 실패하셨습니다. (남은 기회 : %d/5)" ANSI_RESET "\n", rem); // 테스트용
                printf("\n" ANSI_COLOR_RED "[실패] 로그인에 실패하셨습니다." ANSI_RESET "\n"); // 마지막테스트용
                enter();
            }
            free(buf); json_decref(res_json);
        }
    }
}

// 잠금 해제용 비밀번호 재설정 함수
void do_reset_password_locked(const char* email) {
    char auth_input[10], new_pw[32], confirm_pw[32], hashed_new[65];
    
    while(1) {
        system("clear");
        printf("\n--- [ 계정 잠금 해제 및 비밀번호 재설정 ] ---\n\n");
        printf("대상 계정 : %s\n", email);
        printf("\n[시스템] 본인 확인을 위해 인증번호를 발송합니다...\n");

        // 1. 인증번호 발송 요청 (EMAIL_AUTHCODE: 1)
        send_json_data(EMAIL_AUTHCODE, json_pack("{s:s, s:s}", "email", email, "mode", "RESET"));
        
        Header res_head;
        if (recv(global_sock, &res_head, sizeof(res_head), 0) > 0) {
            char* res_buf = malloc(res_head.length + 1);
            recv(global_sock, res_buf, res_head.length, 0);
            res_buf[res_head.length] = '\0';
            
            json_t* res_json = json_loads(res_buf, 0, NULL);
            if (strcmp(json_string_value(json_object_get(res_json, "status")), "SUCCESS") == 0) {
                printf("\n[완료] 인증번호가 발송되었습니다.\n");
                
                // 2. 인증번호 검증 루프
                while(1) {
                    if (!get_input_or_cancel("인증번호 6자리 입력 : ", auth_input)) {
                        free(res_buf); json_decref(res_json);
                        return; // 취소 시 로그인 화면으로 (여전히 잠금 상태)
                    }

                    send_json_data(VERIFY_CODE, json_pack("{s:s, s:s}", "email", email, "code", auth_input));
                    
                    Header v_head;
                    if (recv(global_sock, &v_head, sizeof(v_head), 0) > 0) {
                        char* v_buf = malloc(v_head.length + 1);
                        recv(global_sock, v_buf, v_head.length, 0);
                        v_buf[v_head.length] = '\0';
                        json_t* v_json = json_loads(v_buf, 0, NULL);

                        if (strcmp(json_string_value(json_object_get(v_json, "status")), "SUCCESS") == 0) {
                            printf("\n인증 성공! 새로운 비밀번호를 설정하세요.\n");
                            free(v_buf); json_decref(v_json);
                            break; // 인증 성공 시 비밀번호 입력 단계로
                        } else {
                            printf("\n[실패] 인증번호가 올바르지 않습니다.\n");
                            free(v_buf); json_decref(v_json);
                        }
                    }
                }
                break; // 메일 발송 루프 탈출
            }
            free(res_buf); json_decref(res_json);
        }
    }

    // 3. 새 비밀번호 입력 (규칙 검사 포함)
    while(1) {
        printf("\n\n--- 비밀번호 조건 (영문+숫자 8~12자) ---");
        if (!get_password_masked("\n비밀번호 변경 : ", new_pw, sizeof(new_pw))) return;
        if (!is_valid_pw(new_pw)) {
            printf("[오류] 비밀번호 규칙을 확인해주세요.\n");
            continue;
        }
        if (!get_password_masked("비밀번호 확인 : ", confirm_pw, sizeof(confirm_pw))) return;

        if (strcmp(new_pw, confirm_pw) == 0) break;
        printf("[오류] 비밀번호가 일치하지 않습니다.\n");
    }

    // 4. 최종 변경 요청 및 잠금 해제 (PW_ALT: 513)
    hash_password(new_pw, hashed_new);
    send_json_data(PW_ALT, json_pack("{s:s, s:s}", "email", email, "pw", hashed_new));

    // 서버의 응답(PW_ALT_RES)을 읽어서 소켓 버퍼를 비워줍니다.
    Header res_head;
    if (recv(global_sock, &res_head, sizeof(res_head), 0) > 0) {
        if (res_head.length > 0) {
            char* res_buf = malloc(res_head.length + 1);
            recv(global_sock, res_buf, res_head.length, 0);
            free(res_buf); // 내용은 확인만 하고 비웁니다.
        }
    }
    
    printf("\n" ANSI_COLOR_GREEN "[성공] 비밀번호가 재설정되었습니다 ! 다시 로그인해 주세요." ANSI_RESET "\n");
    enter();
}

// 파일 메뉴
void file_menu()
{
    while (1) 
    {
        system("clear");
        printf("==== [ 파일 메뉴 ] ====\n\n");
        printf("1. 업로드\n");
        printf("2. 다운로드\n");
        printf("3. 파일 삭제\n");
        printf("0. 이전화면\n");
        printf("=======================\n");

        int choice = get_choice();
        
        if (choice == -1) 
        {
            printf("\n잘못된 입력입니다. 숫자만 입력하세요 !\n");
            enter();
            continue;
        }
        else if (choice == 1) do_file_upload();
        else if (choice == 2) do_file_download();
        else if (choice == 3) do_file_delete();
        else if (choice == 0) return;
        else 
        {
            printf("\n0 ~ 3번 중에 선택해주세요!\n");
            enter();
            continue;
        }
    }
}

// 메시지 메뉴
void message_menu()
{
    while (1) 
    {
        system("clear");
        // 1. 서버에 is_read=0인 메시지가 있는지 확인 요청
        send_json_data(UNREAD_STATUS, json_pack("{s:s}", "email", current_email));

        bool unread_exists = false;
        Header h;
        if (recv(global_sock, &h, sizeof(h), 0) > 0) {
            char *buf = malloc(h.length + 1);
            recv(global_sock, buf, h.length, 0);
            buf[h.length] = '\0';
            json_t *res = json_loads(buf, 0, NULL);
            unread_exists = json_boolean_value(json_object_get(res, "unread_exists"));
            free(buf); json_decref(res);
        }

        // 2. [요구사항 반영] 화면 최상단에 3줄 알림창 출력
        // 읽지 않은 메시지가 없을 때는 공간만 확보하거나 깔끔하게 비워둡니다.
        if (unread_exists) {
            printf("******************************************\n");
            printf("  📬 알림: 읽지 않은 메시지가 있습니다.   \n");
            printf("******************************************\n\n");
        } 
            

        printf("==== [ 메시지 메뉴 ] ====\n\n");
        printf("1. 메시지 전송\n");
        printf("2. 메시지 확인\n");
        printf("0. 이전화면\n");
        printf("========================\n");

        int choice = get_choice();
        
        if (choice == -1) 
        {
            printf("\n잘못된 입력입니다. 숫자만 입력하세요 !\n");
            enter();
            continue;
        }
        else if (choice == 1) do_send_message();
        else if (choice == 2) check_message_menu(); 
        else if (choice == 0) return; 
        else
        {
            printf("\n0 ~ 2번 중에 선택해주세요!\n");
            enter();
            continue;
        }
    }
}

// 메시지 전송 함수
void do_send_message() {
    char receiver_email[64];
    char content[1100];        
    char full_content[2200];   
    char final_msg[1025];      

    // [중요] 전체 과정을 관리하는 메인 루프
    while (1) {
        system("clear");
        printf("\n--- [ 메시지 전송 (취소 : /c) ] ---\n");

        // 1. 받는 사람 이메일 입력 및 검증
        while (1) {
            if (!get_input_with_history("\n받는 사람 Email (위 화살표로 이전 기록) : ", receiver_email)) {
                // /c 입력 시에만 함수를 종료하고 메뉴로 나감
                if (strcmp(receiver_email, "/c") == 0) {
                    printf("\n[시스템] 메시지 전송을 취소합니다.\n");
                    enter(); return;
                }
                
                // 단순 엔터(빈 입력)인 경우 루프를 다시 돌아 입력을 기다림
                printf("\n[알림] 이메일을 입력해주세요.");
                continue; 
            }

            if (is_valid_email_regex(receiver_email)) {
                if(strcmp(receiver_email, current_email) == 0) {
                    printf("\n" ANSI_COLOR_RED "[오류] 본인에게는 메시지를 전송할 수 없습니다." ANSI_RESET);
                    continue;
                }

                send_json_data(SEARCH_USER, json_pack("{s:s}", "email", receiver_email));
                
                Header res_head;
                if (recv(global_sock, &res_head, sizeof(res_head), 0) > 0) {
                    char* buf = (char*)malloc(res_head.length + 1);
                    recv(global_sock, buf, res_head.length, 0);
                    buf[res_head.length] = '\0';
                    json_t* res_json = json_loads(buf, 0, NULL);
                    const char* status = json_string_value(json_object_get(res_json, "status"));

                    if (status != NULL && strcmp(status, "SUCCESS") == 0) {
                        add_to_history(receiver_email); 
                        free(buf); json_decref(res_json);
                        break; // 이메일 검증 루프 탈출 -> 내용 입력으로
                    } else {
                        printf("\n" ANSI_COLOR_RED "[오류] 존재하지 않는 사용자입니다. 다시 입력하세요." ANSI_RESET "\n");
                    }
                    free(buf); json_decref(res_json);
                }
            } else {
                printf("\n" ANSI_COLOR_RED "[오류] 올바른 이메일 형식이 아닙니다." ANSI_RESET "\n");
            }
        }

        // 2. 내용 입력 및 메시지 합치기 로직
        int restart_flag = 0; // 이메일 입력부터 다시 할지 결정하는 플래그
        while (1) {
            printf("\n내용을 입력하세요 (최대 1024Bytes)\n>> ");
            if (fgets(content, sizeof(content), stdin) == NULL) continue;

            if (strchr(content, '\n') == NULL) {
                int c;
                while ((c = getchar()) != '\n' && c != EOF);
            }
            content[strcspn(content, "\n")] = 0; 

            if (strcmp(content, "/c") == 0) {
                printf("\n[시스템] 메시지 전송을 취소합니다.\n");
                enter(); return;
            }

            snprintf(full_content, sizeof(full_content), "%s%s%s", starting_msg, content, ending_msg);
            int is_truncated = (strlen(full_content) > 1024);
            truncate_utf8_safe(full_content, 1024);
            strcpy(final_msg, full_content); 

            printf("\n\n\n=========== [ 메시지 미리보기 ] ===========\n");
            printf("\n보내는 사람 : %s", display_email); 
            printf("\n받는 사람 : %s", receiver_email);
            printf("\n\n  %s\n", final_msg);   
            printf("\n----------------------------------------------------\n");
            if (is_truncated) {
                printf(ANSI_COLOR_YELLOW "(! 알림 : 메시지 용량이 허용치를 초과하였습니다.)\n" ANSI_RESET);
            }
            printf("(전체 크기: %zu / 1024 Bytes)\n", strlen(final_msg));

            // 3. 전송 확인 루프
            while (1) {
                printf("\n전송하시겠습니까? (Y / N) : ");
                char confirm[10];
                scanf(" %s", confirm);
                while(getchar() != '\n'); 

                if (strcmp(confirm, "Y") == 0 || strcmp(confirm, "y") == 0) {
                    // 서버 전송 로직
                    send_json_data(SEND_MESSAGE, json_pack("{s:s, s:s, s:s}", 
                                "receiver", receiver_email, 
                                "sender", display_email, 
                                "content", final_msg));
                    
                    Header final_head;
                    if (recv(global_sock, &final_head, sizeof(final_head), 0) > 0) {
                        if (final_head.length > 0) {
                            char* final_buf = (char*)malloc(final_head.length + 1);
                            int total_received = 0;
                            while (total_received < final_head.length) {
                                int r = recv(global_sock, final_buf + total_received, final_head.length - total_received, 0);
                                if (r <= 0) break;
                                total_received += r;
                            }
                            final_buf[final_head.length] = '\0';
                            
                            json_t* f_json = json_loads(final_buf, 0, NULL);
                            if (f_json && strcmp(json_string_value(json_object_get(f_json, "status")), "SUCCESS") == 0) {
                                printf("\n" ANSI_COLOR_GREEN "[성공] 메시지를 보냈습니다 !" ANSI_RESET "\n");
                            } else {
                                printf("\n" ANSI_COLOR_RED "[실패] 전송에 실패했습니다." ANSI_RESET "\n");
                            }
                            if(f_json) json_decref(f_json);
                            free(final_buf);
                        }
                    }
                    enter();
                    return; // 성공적으로 보냈으므로 함수 완전 종료
                }
                else if (strcmp(confirm, "N") == 0 || strcmp(confirm, "n") == 0) {
                    // [해결 1] N을 선택하면 restart_flag를 세우고 루프 탈출
                    printf("\n[취소] 처음(이메일 입력)부터 다시 작성합니다.\n");
                    restart_flag = 1;
                    enter();
                    break; 
                }
                else {
                    printf("\n[오류] Y 또는 N만 입력해주세요 !");
                    enter();
                    continue;
                }
            }
            
            // 전송 확인 루프를 break로 빠져나온 후, restart_flag가 서있다면 내용 입력 루프도 탈출
            if (restart_flag) break;
        }
        
        // 내용 입력 루프를 탈출하면 최상단 while(1)에 의해 이메일 입력부터 다시 시작함
        if (restart_flag) continue;
    }
}

// 메세지 확인 메뉴 함수(목록/전체/삭제)
void check_message_menu() {
    int current_page = 1;
    while (1) {
        system("clear");
        // 1. 서버에 메시지 목록 요청
        send_json_data(MESSAGE_LIST, json_pack("{s:s, s:i}", "email", current_email, "page", current_page));

        Header head;
        if (recv(global_sock, &head, sizeof(head), 0) <= 0) return;
        
        char* buf = (char*)malloc(head.length + 1);
        if (recv(global_sock, buf, head.length, 0) <= 0) {
            free(buf);
            break;
        }
        buf[head.length] = '\0';
        
        json_t* res = json_loads(buf, 0, NULL);
        json_t* list = json_object_get(res, "list");
        size_t list_size = json_array_size(list);
        int total = json_integer_value(json_object_get(res, "total_count"));
        // 2. 메시지 목록 출력 
        printf("\n📬 [ %s 님의 메시지함 ] 📬 (전체 메시지 : %d개) (페이지 : %d)\n", current_name, total, current_page);
        printf("======================================================================================================\n");
        
        if (list_size == 0) {
            printf("\n            받은 메시지가 없습니다.\n\n");
        } else {
            size_t index; json_t *value;
            json_array_foreach(list, index, value) {
                // 1. 읽음 여부 확인
                int is_read = json_integer_value(json_object_get(value, "is_read"));

                // 2. 안 읽었을 때만 파란색 코드를 적용
                const char* color = is_read ? "" : ANSI_COLOR_CYAN;
                const char* reset = is_read ? "" : ANSI_RESET;

                // 3. 줄 전체에 색상 적용
                printf("%s %2zu. %-22s  보낸 사람 : %-10s  보낸 날짜 : %-18s (%s)%s\n", 
                    color, // 시작 색상
                    index + 1,
                    json_string_value(json_object_get(value, "snippet")),
                    json_string_value(json_object_get(value, "sender")),
                    json_string_value(json_object_get(value, "date")),
                    is_read ? "읽음" : "안읽음",
                    reset // 색상 리셋
                );
            }
        }
        printf("======================================================================================================\n");
        printf(" 1. 메시지 읽기\n 2. 메시지 삭제\n 3. 이전 페이지 / 4. 다음 페이지\n 0. 뒤로 가기\n");
        
        int choice = get_choice();
        
        switch(choice) {

            case -1: 
                printf("\n잘못된 입력입니다. 숫자만 입력하세요 !\n");
                enter();
                break;

            case 0: // 뒤로 가기
                free(buf); 
                json_decref(res); 
                return;

            case 1: { // [수정] 메시지 읽기
                if (list_size == 0) {
                    printf("\n[알림] 읽을 메시지가 없습니다.\n");
                    enter(); break;
                }
                
                printf("\n읽을 메시지\n");
                int read_idx = get_choice();

                // 메시지 선택에서 0번을 선택하면 그냥 뒤로 나가게 하기
                if(read_idx == 0) {
                    continue;
                }

                else if(read_idx == -1) {
                    printf("\n잘못된 입력입니다. 숫자만 입력하세요 !\n");
                    enter();
                    break;
                }
                
                // 번호 검증 로직
                if (read_idx > 0 && read_idx <= (int)list_size) {
                    json_t* selected = json_array_get(list, read_idx - 1);
                    int m_num = atoi(json_string_value(json_object_get(selected, "num")));
                    
                    send_json_data(MESSAGE_READ, json_pack("{s:i}", "num", m_num));
                    
                    Header r_head;
                    if (recv(global_sock, &r_head, sizeof(r_head), 0) > 0) {
                        char* r_buf = malloc(r_head.length + 1);
                        recv(global_sock, r_buf, r_head.length, 0);
                        r_buf[r_head.length] = '\0';
                        json_t* r_json = json_loads(r_buf, 0, NULL);
                        
                        printf("\n📬 [ 메시지 상세보기 ]\n");
                        printf("-----------------------------------------------------------------------------------\n");
                        printf("[보낸 사람 : %-20s]  날짜 : %s\n", 
                               json_string_value(json_object_get(r_json, "sender")),
                               json_string_value(json_object_get(r_json, "date")));
                        printf("\n %s\n", json_string_value(json_object_get(r_json, "content")));
                        printf("-----------------------------------------------------------------------------------\n");
                        enter();
                        free(r_buf); json_decref(r_json);
                    }
                } else {
                    // [핵심 추가] 범위를 벗어나거나 잘못된 입력 시 에러 멘트 출력
                    printf("\n" ANSI_COLOR_RED "[오류] 잘못된 번호입니다. (%zu번까지의 숫자만 선택가능합니다.)" ANSI_RESET "\n", list_size);
                    enter();
                }
                break;
            }

            case 2: { // 메시지 삭제
                if (list_size == 0) {
                    printf("\n[알림] 삭제할 메시지가 없습니다.\n");
                    enter(); break;
                }

                printf("\n삭제할 메시지\n");
                int del_idx = get_choice(); // get_choice() 사용

                // 메시지 선택에서 0번을 선택하면 그냥 뒤로 나가게 하기
                if(del_idx == 0) {
                    continue;
                }

                else if(del_idx == -1) {
                    printf("\n잘못된 입력입니다. 숫자만 입력하세요 !\n");
                    enter();
                    break;
                }
                
                if (del_idx > 0 && del_idx <= (int)list_size) {
                    json_t* selected = json_array_get(list, del_idx - 1);
                    int m_num = atoi(json_string_value(json_object_get(selected, "num")));
                    
                    send_json_data(MESSAGE_DELETE, json_pack("{s:i}", "num", m_num));
                    
                    Header del_head;
                    if (recv(global_sock, &del_head, sizeof(del_head), 0) > 0) {
                        char* del_buf = malloc(del_head.length + 1);
                        recv(global_sock, del_buf, del_head.length, 0);
                        free(del_buf);
                        printf("\n" ANSI_COLOR_GREEN "[성공] 메시지가 삭제되었습니다." ANSI_RESET "\n");
                        enter();
                    }
                } else {
                    // [핵심 추가] 범위를 벗어난 번호 입력 시 에러 멘트
                    printf("\n" ANSI_COLOR_RED "[오류] 잘못된 번호입니다. (%zu번까지의 숫자만 선택가능합니다.)" ANSI_RESET "\n", list_size);
                    enter();
                }
                break;
            }

            case 3: // 이전 페이지
                if (current_page > 1) {
                    current_page--;
                } else {
                    printf("\n[알림] 이전 페이지가 없습니다.");
                    enter(); // 사용자가 엔터를 칠 때까지 대기 후 다시 목록 출력
                }
                break;

            case 4: // 다음 페이지
                // 현재 페이지에 출력된 목록이 20개 미만이면 다음 페이지가 없다고 판단
                if (list_size < 20) {
                    printf("\n[알림] 다음 페이지가 없습니다.");
                    enter(); // 사용자가 엔터를 칠 때까지 대기 후 다시 목록 출력
                } else {
                    current_page++;
                }
                break;

            default:
                printf("\n0 ~ 4번 중에 선택해주세요!\n");
                enter();
                break;
        }
        
        free(buf); 
        json_decref(res);
    }
}

// 설정 메뉴
void settings_menu()
{
    while (1) 
    {
        if (reset_program == 1) return;
        system("clear");
        printf("==== [ 설정 메뉴 ] ====\n\n");
        printf("1. 파일 설정\n");
        printf("2. 메시지 설정\n");
        printf("3. 개인 설정\n");
        printf("0. 이전화면\n");
        printf("=======================\n");

        int choice = get_choice();
        
        if (choice == -1) 
        {
            printf("\n잘못된 입력입니다. 숫자만 입력하세요 !\n");
            enter();
            continue;
        }
        else if (choice == 1) file_settings_menu();
        else if (choice == 2) message_settings_menu();
        else if (choice == 3) personal_settings_menu();
        else if (choice == 0) return;
        else 
        {
            printf("\n0 ~ 3번 중에 선택해주세요 !\n");
            enter();
            continue;
        }
    }
}

// 파일 설정 메뉴
void file_settings_menu()
{
    while (1) 
    {
        system("clear");
        printf("==== [ 파일 설정 ] ====\n\n");
        printf("1. 클라우드 용량 확인\n");
        printf("2. 파일 크기 제한\n");
        printf("3. 다운로드 위치 설정\n");
        printf("4. 폴더 관리\n");
        printf("0. 이전화면\n");
        printf("=======================\n");

        int choice = get_choice();
        
        if (choice == -1) 
        {
            printf("\n잘못된 입력입니다. 숫자만 입력하세요 !\n");
            enter();
            continue;
        }
        else if (choice == 1) cloud_check();
        else if (choice == 2) file_size_limit();
        else if (choice == 3) file_down_location();
        else if (choice == 4) fold_manage();
        else if (choice == 0) return;
        else 
        {
            printf("\n0 ~ 4번 중에 선택해주세요 !\n");
            enter();
            continue;
        }
    }
}

// 메시지 설정 메뉴
void message_settings_menu()
{
    while (1) 
    {
        system("clear");
        printf("==== [ 메시지 설정 ] ====\n\n");
        printf("1. 시작 메시지 설정\n");
        printf("2. 마침 메시지 설정\n");
        printf("3. 수신 거부 관리\n");
        printf("0. 이전화면\n");
        printf("=========================\n");

        int choice = get_choice();
        
        if (choice == -1) 
        {
            printf("\n잘못된 입력입니다. 숫자만 입력하세요 !\n");
            enter();
            continue;
        }
        else if (choice == 1) do_set_special_message(S_MESSAGE_ALT);
        else if (choice == 2) do_set_special_message(E_MESSAGE_ALT);
        else if (choice == 3) block_management_menu();
        else if (choice == 0) return;
        else
        {
            printf("\n0 ~ 3번 중에 선택해주세요 !\n");
            enter();
            continue;
        }
    }
}

// 시작 메시지 및 끝 메시지 변경
void do_set_special_message(int type) {
    char new_msg[600];
    char* target_var = (type == S_MESSAGE_ALT ? starting_msg : ending_msg);
    const char* title = (type == S_MESSAGE_ALT ? "시작 메시지" : "마침 메시지");

    while(1) {
        system("clear");
        // [추가] 매 루프 시작 시 버퍼를 깨끗하게 비워줍니다.
        memset(new_msg, 0, sizeof(new_msg));

        printf("\n------ [ %s 설정 ] -----\n", title);
        printf("\n현재 설정된 %s ", title);
        
        if (strlen(target_var) == 0) {
            printf(">> " ANSI_COLOR_YELLOW "(비어 있음)" ANSI_RESET "\n");
        } else {
            printf(">> " ANSI_COLOR_CYAN "[ %s ]" ANSI_RESET "\n", target_var);
        }

        printf("\n-----------------------------------------------\n");
        printf("💡 안내 : 최대 512바이트까지 입력 가능합니다.\n");
        printf("-----------------------------------------------\n");
        
        printf("\n%s 변경을 원하시면 내용을 입력해주세요. (취소 : /c)\n>> ", title);
        if (fgets(new_msg, sizeof(new_msg), stdin) == NULL) return;

        // [핵심 수정] 초과된 바이트 수를 계산합니다.
        size_t extra_bytes = 0;
        if (strchr(new_msg, '\n') == NULL) {
            int c;
            // 줄바꿈 문자를 만날 때까지 읽으며 개수를 셉니다.
            while ((c = getchar()) != '\n' && c != EOF) {
                extra_bytes++;
            }
        }
        new_msg[strcspn(new_msg, "\n")] = 0; // 줄바꿈 제거

        if (strcmp(new_msg, "/c") == 0) {
            printf("\n[시스템] 설정을 취소합니다.\n");
            enter(); return;
        }

        // 전체 입력 길이는 (버퍼에 담긴 길이 + 버퍼 밖에서 비워낸 길이)입니다.
        size_t total_input_len = strlen(new_msg) + extra_bytes;

        if (total_input_len > 512) {
            printf("\n" ANSI_COLOR_RED "[오류] 512바이트를 초과했습니다! (현재 : %zu bytes)" ANSI_RESET "\n", total_input_len);
            enter(); 
            continue; // 에러가 났으므로 while문의 처음으로 돌아갑니다.
        }

        // 4. 서버 전송 및 업데이트
        send_json_data(type, json_pack("{s:s, s:s}", "email", current_email, "msg", new_msg));
        
        Header res_head;
        if (recv(global_sock, &res_head, sizeof(res_head), 0) > 0) {
            char* buf = malloc(res_head.length + 1);
            recv(global_sock, buf, res_head.length, 0);
            buf[res_head.length] = '\0';
            json_t* res = json_loads(buf, 0, NULL);
            
            if (res && strcmp(json_string_value(json_object_get(res, "status")), "SUCCESS") == 0) {
                strcpy(target_var, new_msg); // 전역 변수 즉시 업데이트
                printf("\n" ANSI_COLOR_GREEN "[성공] %s가 변경되었습니다!" ANSI_RESET "\n", title);
                
                printf("\n===== [ 적용 예시 ] =====\n\n");
                if (type == S_MESSAGE_ALT) printf("%s (메시지 본문) %s\n", target_var, ending_msg);
                else printf("%s (메시지 본문) %s\n", starting_msg, target_var);
                printf("-----------------------------\n");
                
                free(buf); json_decref(res);
                enter();
                return; // [추가] 성공 시 함수를 종료하고 이전 메뉴로 나갑니다.
            } else {
                printf("\n" ANSI_COLOR_RED "[실패] 서버 저장에 실패했습니다." ANSI_RESET "\n");
                if(res) json_decref(res);
                free(buf);
            }
        }
        enter();
    }
}

// 수신 거부 관리 메뉴
void block_management_menu()
{
    while (1)
    {
        system("clear");

        // [단계 1] 수신 거부 대상 조회
        json_t *root = json_object();
        json_object_set_new(root, "email", json_string(current_email));
        send_json_data(BLACK_LIST, root);

        Header head;
        if (recv(global_sock, &head, sizeof(head), 0) <= 0) break;
        char *buf = (char *)malloc(head.length + 1);
        recv(global_sock, buf, head.length, 0);
        buf[head.length] = '\0';
        
        json_error_t error;
        json_t *res = json_loads(buf, 0, &error);
        json_t *list = json_object_get(res, "list");
        
        int db_ids[100];
        size_t count = 0;
        size_t index;
        json_t *value;

        printf("----------------------------------------------------------\n");
        printf("  번  호  |      수  신  거  부  대  상   이  메  일      \n");
        printf("----------------------------------------------------------\n");

        json_array_foreach(list, index, value) {
            if (index >= 100) break;
            db_ids[index] = json_integer_value(json_object_get(value, "list_num"));
            printf("  [%2zu ]   | %s\n", index + 1, 
                   json_string_value(json_object_get(value, "target_nickmail")));
            count++;
        }
        
        if (count == 0) printf(" 차단된 사용자가 없습니다.\n");        
        printf("----------------------------------------------------------\n");
        printf("\n==== [ 수신 거부 관리 ] ====\n");
        printf("1. 수신 거부 대상 추가\n");
        printf("2. 수신 거부 대상 삭제\n");
        printf("0. 이전화면\n");
        printf("============================\n");

        int choice = get_choice();

        if (choice == -1) { 
            printf("\n잘못된 입력입니다. 숫자만 입력하세요 !\n");
            json_decref(res); 
            free(buf);
            enter();
            continue;
        }

        if (choice == 1) { // 수신 거부 대상 추가
            char target_nick[64];
            printf("\n차단할 이메일 주소 입력 (취소 : /c) : ");
            scanf("%63s", target_nick);
            while(getchar() != '\n');

            // [클라이언트 사전 검증 로직]
            if (strcmp(target_nick, "/c") == 0) {
                printf("\n[시스템] 취소를 선택하셨습니다.\n");
                enter();
                return;
            }
            // 형식 및 길이 확인
            else if (!is_valid_email_regex(target_nick) || strlen(target_nick) >= 64) {
                printf(ANSI_COLOR_YELLOW "\n[알림] 올바른 이메일 형식이 아닙니다." ANSI_RESET "\n");
                enter();
            }
            // 검증 통과 시 서버에 요청 전송
            else {
                json_t *add_root = json_object();
                json_object_set_new(add_root, "email", json_string(current_email));
                json_object_set_new(add_root, "target_nickmail", json_string(target_nick));
                send_json_data(ADD_BLACK_LIST, add_root);

                Header res_head;
                recv(global_sock, &res_head, sizeof(res_head), 0);
                char *res_buf = (char *)malloc(res_head.length + 1);
                recv(global_sock, res_buf, res_head.length, 0);
                res_buf[res_head.length] = '\0';
                
                json_t *add_res = json_loads(res_buf, 0, &error);
                const char *status = json_string_value(json_object_get(add_res, "status"));

                if (strcmp(status, "success") == 0) 
                        printf("\n" ANSI_COLOR_GREEN "[성공] 명단에 추가되었습니다." ANSI_RESET "\n");
                else if (strcmp(status, "not_found") == 0) 
                    printf("\n" ANSI_COLOR_RED "[오류] 존재하지 않는 발신 메일입니다." ANSI_RESET "\n");
                else if (strcmp(status, "duplicate") == 0) 
                    printf("\n" ANSI_COLOR_YELLOW "[알림] 이미 추가된 명단입니다." ANSI_RESET "\n");
                else 
                    printf("\n" ANSI_COLOR_RED "[오류] 추가에 실패했습니다." ANSI_RESET "\n");

                enter();
                free(res_buf); 
                json_decref(add_res);
            }                      
        }

        else if (choice == 2) { // [수정] 수신 거부 대상 삭제
            if (count == 0) {
                printf("\n" ANSI_COLOR_YELLOW "[알림] 삭제할 대상이 없습니다." ANSI_RESET "\n");
            } else {
                printf("\n삭제할 대상\n");
                int target_idx = get_choice(); // get_choice() 사용

                if(target_idx == 0) {
                    continue;
                }

                else if(target_idx == -1) {
                    printf("\n잘못된 입력입니다. 숫자만 입력하세요 !\n");
                    enter();
                    continue;
                }

                if (target_idx > 0 && target_idx <= count) {
                    json_t *del_root = json_object();
                    json_object_set_new(del_root, "email", json_string(current_email));
                    json_object_set_new(del_root, "list_num", json_integer(db_ids[target_idx - 1]));
                    send_json_data(SUB_BLACK_LIST, del_root);

                    Header res_head;
                    if (recv(global_sock, &res_head, sizeof(res_head), 0) > 0) {
                        char *res_buf = (char *)malloc(res_head.length + 1);
                        recv(global_sock, res_buf, res_head.length, 0);
                        printf("\n" ANSI_COLOR_GREEN "[성공] 해당 명단이 삭제되었습니다." ANSI_RESET "\n");
                        free(res_buf);
                    }
                } else {
                    // 번호가 범위를 벗어날 때 빨간색 에러 메시지 출력
                    printf("\n" ANSI_COLOR_RED "[오류] 잘못된 번호입니다. (%zu번까지의 숫자만 선택가능합니다.)" ANSI_RESET "\n", count);
                }
            }
            enter();
        }

        else if (choice == 0) {
            json_decref(res);
            free(buf);
            return; 
        }
        else {
            printf("\n" ANSI_COLOR_RED "[오류] 0 ~ 2번 중에 선택해주세요!" ANSI_RESET "\n");
            enter();
        }
        
        json_decref(res);
        free(buf);
    }
}

// 개인 설정 메뉴
void personal_settings_menu()
{
    while (1) 
    {
        if (reset_program == 1) return;
        system("clear");
        printf("==== [ 개인 설정 ] ====\n\n");
        printf("1. 요금제 확인 및 변경\n");
        printf("2. 기본 이메일 설정\n"); // 메시지 전송 시 상대에게 노출되는 이메일(기본은 계정이메일)
        printf("3. 개인정보 변경\n");
        printf("0. 이전화면\n");
        printf("=======================\n");

        int choice = get_choice();
        
        if (choice == -1) 
        {
            printf("\n잘못된 입력입니다. 숫자만 입력하세요 !\n");
            enter();
            continue;
        }
        else if (choice == 1) do_manage_plan();
        else if (choice == 2) do_set_nickmail();
        else if (choice == 3) personal_change_menu();
        else if (choice == 0) return;
        else 
        {
            printf("\n0 ~ 3번 중에 선택해주세요 !\n");
            enter();
            continue;
        }
    }
}

// 개인 설정 - 요금제 확인 및 변경 
void do_manage_plan() {
    int is_running = 1;

    while(is_running) {
        system("clear");
        
        // [안전장치] current_class가 비어있으면 "정보 없음"으로 표시해 null 방지
        const char* display_class = (current_class[0] == '\0') ? "확인 불가" : current_class;

        printf("\n--- [ 요금제 확인 및 변경 ] ---\n\n");        
        printf("\n현재 " ANSI_BOLD "%s" ANSI_RESET "님의 등급 : " ANSI_COLOR_CYAN "[ %s ]" ANSI_RESET "\n", current_name, display_class);
        printf("------------------------------------------\n");
        printf(" [ 요금제 등급 안내 ]\n\n");
        printf(" 1. STANDARD - 100MB\n 2. BUSINESS - 200MB\n 3. VIP      - 500MB\n 4. VVIP     - 1GB\n 0. 뒤로 가기\n");
        printf("------------------------------------------\n");
        printf("\n\n요금제 변경을 원하시면 번호를 입력해주세요. (취소: 0)\n\n");

        int choice = get_choice();
        if (choice == 0) {
            is_running = 0; 
            continue; 
        }

        const char* new_class = NULL;
        switch(choice) {
            case 1: new_class = "STANDARD"; break;
            case 2: new_class = "BUSINESS"; break;
            case 3: new_class = "VIP";      break;
            case 4: new_class = "VVIP";     break;
            case -1: printf("\n잘못된 입력입니다. 숫자만 입력하세요!\n"); enter(); continue;
            default: printf("\n0 ~ 4번 중에 선택해주세요!\n"); enter(); continue;
        }

        if (new_class != NULL) {
            if (strcmp(current_class, new_class) == 0) {
                printf("\n" ANSI_COLOR_YELLOW "[알림] 이미 '%s' 등급을 사용 중입니다." ANSI_RESET "\n", new_class);
                enter();
                continue;
            }

            printf("\n정말 " ANSI_BOLD "'%s'" ANSI_RESET " 등급으로 변경하시겠습니까? (Y / N) : ", new_class);
            char confirm[10];
            scanf("%s", confirm);
            while(getchar() != '\n');

            if (strcmp(confirm, "Y") == 0 || strcmp(confirm, "y") == 0) {
                // 서버에 변경 요청 전송
                send_json_data(SERVICE_ALT, json_pack("{s:s, s:s}", "email", current_email, "new_class", new_class));
                
                Header res_head;
                // MSG_WAITALL을 써서 헤더를 끝까지 안전하게 받아야 해
                if (recv(global_sock, &res_head, sizeof(res_head), MSG_WAITALL) > 0) {
                    char* res_buf = (char*)malloc(res_head.length + 1);
                    if (res_buf) {
                        recv(global_sock, res_buf, res_head.length, MSG_WAITALL);
                        res_buf[res_head.length] = '\0';
                        
                        json_error_t error;
                        json_t* f_json = json_loads(res_buf, 0, &error);
                        
                        if (f_json) {
                            const char* status = json_string_value(json_object_get(f_json, "status"));
                            if (status && strcmp(status, "SUCCESS") == 0) {
                                printf("\n" ANSI_COLOR_GREEN "[성공] 요금제가 '%s' 등급으로 변경되었습니다!" ANSI_RESET "\n", new_class);
                                strcpy(current_class, new_class); // 전역 변수 업데이트
                                is_running = 0; 
                            } else {
                                printf("\n" ANSI_COLOR_RED "[실패] 서버에서 변경을 거부했습니다." ANSI_RESET "\n");
                            }
                            json_decref(f_json); // 사용 직후 메모리 해제
                        }
                        free(res_buf); // 사용 직후 메모리 해제
                    }
                    enter();
                }
            } 
            else if (strcmp(confirm, "N") == 0 || strcmp(confirm, "n") == 0) {
                printf("\n[취소] 변경 요청을 취소했습니다.\n");
                enter();
            }
            else {
                printf("\n[오류] Y 또는 N만 입력해주세요 !");
                enter();
                continue;
            }
        }
    } // while 끝
}

// 개인 설정 - 개인정보 변경 메뉴
void personal_change_menu() {
    while (1) {
        if (reset_program == 1) return;
        system("clear");
        printf("==== [ 개인정보 변경 ] ====\n\n");
        printf("1. 이름 변경\n");
        printf("2. 비밀번호 변경\n");
        printf("3. 회원 탈퇴\n");
        printf("0. 이전화면\n");
        printf("==========================\n");

        int choice = get_choice();
        if (choice == 1) do_change_name();    
        else if (choice == 2) do_change_password();
        else if (choice == 3) do_delete_account();
        else if (choice == 0) return;
        else {
            printf("\n[오류] 0 ~ 3번 중에서 선택해주세요.\n");
            enter();
        }
    }
}

// 개인설정메뉴 - 개인정보 변경(이름 변경)
void do_change_name() {
    char new_name[32];
    system("clear");
    printf("\n--- [ 이름 변경 (취소: /c) ] ---\n\n");
    printf("현재 이름 : %s\n", current_name); //

    while (1) {
        if (!get_input_or_cancel("\n새로운 이름 입력 (한글 6자) : ", new_name)) return; //

        // 회원가입과 동일한 예외 처리
        if (is_valid_korean_name(new_name)) {
            if (strcmp(new_name, current_name) == 0) {
                printf("[알림] 현재 이름과 동일합니다. 다른 이름을 입력하세요.\n");
                continue;
            }
            break;
        }
        printf("\n[오류] 이름 형식이 맞지 않습니다. (한글 최대 6자)\n");
    }

    // 서버로 이름 변경 요청 전송
    send_json_data(NAME_ALT, json_pack("{s:s, s:s}", "email", current_email, "name", new_name)); //

    Header res_head;
    if (recv(global_sock, &res_head, sizeof(res_head), 0) > 0) {
        char* buf = (char*)malloc(res_head.length + 1);
        recv(global_sock, buf, res_head.length, 0);
        buf[res_head.length] = '\0';

        json_t* res_json = json_loads(buf, 0, NULL);
        const char* status = json_string_value(json_object_get(res_json, "status"));

        if (status && strcmp(status, "SUCCESS") == 0) {
            // 전역 변수 업데이트
            strcpy(current_name, new_name); 
            printf("\n[성공] 이름이 '%s'님으로 변경되었습니다!\n", current_name);
        } else {
            printf("\n[실패] 이름 변경에 실패했습니다. 다시 시도해 주세요.\n");
        }
        free(buf); json_decref(res_json);
    }
    enter();
}

// 개인설정메뉴 - 개인정보 변경(비밀번호 변경)
void do_change_password() {
    char cur_pw[32], new_pw[32], confirm_pw[32];
    char hashed_cur[65], hashed_new[65];
    int fail_count = 0; // 틀린 횟수 카운트 변수
    bool is_verified = false;

    // [1단계] 기존 비밀번호 확인 (최대 3회 기회)
    while (fail_count < 3) {
        system("clear");
        printf("\n--- [ 비밀번호 변경 (취소: /c) ] ---\n\n");
        // [요청 반영] 남은 기회 출력
        printf(ANSI_COLOR_YELLOW "기존 비밀번호 확인 (남은 기회 : %d회)" ANSI_RESET "\n", 3 - fail_count);

        if (!get_password_masked("현재 비밀번호 입력 : ", cur_pw, sizeof(cur_pw))) {
            // /c 입력 시 기회는 자연스럽게 리셋됨 (함수 자체가 종료되므로)
            return; 
        }
        
        hash_password(cur_pw, hashed_cur);
        send_json_data(VERIFY_PW, json_pack("{s:s, s:s}", "email", current_email, "pw", hashed_cur));

        Header h1;
        if (recv(global_sock, &h1, sizeof(h1), 0) <= 0) return;
        char *buf1 = malloc(h1.length + 1);
        recv(global_sock, buf1, h1.length, 0);
        buf1[h1.length] = '\0';
        json_t *res1 = json_loads(buf1, 0, NULL);
        
        if (strcmp(json_string_value(json_object_get(res1, "status")), "SUCCESS") == 0) {
            is_verified = true;
            free(buf1); json_decref(res1);
            break; // 인증 성공! 기회 루프를 빠져나가 다음 단계로 이동
        } else {
            fail_count++;
            printf("\n" ANSI_COLOR_RED "[오류] 비밀번호가 일치하지 않습니다. (%d/3)" ANSI_RESET "\n", fail_count);
            free(buf1); json_decref(res1);
            if (fail_count < 3) enter(); // 3회 전까지는 메시지 보여주고 루프 내 대기
        }
    }

    // 3회 모두 틀린 경우 처리
    if (!is_verified) {
        printf("\n" ANSI_COLOR_RED "[경고] 비밀번호 3회 불일치로 인해 이전 메뉴로 돌아갑니다." ANSI_RESET "\n");
        enter();
        return; // 함수를 빠져나가면 다시 들어올 때 fail_count는 다시 0부터 시작함
    }

    // [2단계] 새 비밀번호 입력 및 검증
    while (1) {
        printf("\n\n--- 비밀번호 조건 (영문+숫자 8~12자) ---");
        if (!get_password_masked("\n새 비밀번호 입력 : ", new_pw, sizeof(new_pw))) return;
        
        // [요청 반영] 기존 비밀번호와 동일한지 체크
        if (strcmp(cur_pw, new_pw) == 0) {
            printf("\n" ANSI_COLOR_YELLOW "[오류] 현재 사용 중인 비밀번호와 동일한 비밀번호로는 변경할 수 없습니다." ANSI_RESET "\n");
            continue;
        }

        if (!is_valid_pw(new_pw)) {
            printf("[오류] 비밀번호 규칙을 확인해주세요.\n");
            continue;
        }

        if (!get_password_masked("새 비밀번호 확인 : ", confirm_pw, sizeof(confirm_pw))) return;
        if (strcmp(new_pw, confirm_pw) == 0) break;
        printf("[오류] 비밀번호가 일치하지 않습니다.\n");
    }

    // [3단계] 최종 변경 요청 
    hash_password(new_pw, hashed_new);
    send_json_data(PW_ALT, json_pack("{s:s, s:s}", "email", current_email, "pw", hashed_new));

    Header h2;
    if (recv(global_sock, &h2, sizeof(h2), 0) > 0) {
        char *buf2 = malloc(h2.length + 1);
        recv(global_sock, buf2, h2.length, 0);
        buf2[h2.length] = '\0';
        json_t *res2 = json_loads(buf2, 0, NULL);

        if (strcmp(json_string_value(json_object_get(res2, "status")), "SUCCESS") == 0) {
            printf("\n[성공] 비밀번호가 안전하게 변경되었습니다 !\n");
        } else {
            printf("\n[실패] 서버 오류로 변경되지 않았습니다.\n");
        }
        free(buf2); json_decref(res2);
    }
    enter();
}

// 히스토리 파일 이름 생성 (예: history_naji1228@naver.com.txt)
void get_history_filename(char* filename) {
    // 상대 경로를 사용하여 users_history 폴더 안에 파일을 생성하도록 지정합니다.
    sprintf(filename, "users_history/history_%s.txt", current_email);
}

// 파일에서 히스토리 불러오기
void load_history() {
    char filename[128];
    get_history_filename(filename);

    // 파일 오픈 전, 무조건 이전 사용자의 메모리 히스토리를 초기화합니다.
    history_count = 0;
    memset(recipient_history, 0, sizeof(recipient_history));

    FILE* fp = fopen(filename, "r");
    if (fp) {
        // 이제 깨끗해진 배열에 현재 로그인한 계정의 파일 내용만 채웁니다.
        while (history_count < 10 && fscanf(fp, "%s", recipient_history[history_count]) == 1) {
            history_count++;
        }
        fclose(fp);
    }
}

// 히스토리에 새 이메일 추가 (중복 제거 및 최신화)
void add_to_history(const char* email) {
    // 1. 중복 확인 및 제거
    for (int i = 0; i < history_count; i++) {
        if (strcmp(recipient_history[i], email) == 0) {
            for (int j = i; j < history_count - 1; j++) {
                strcpy(recipient_history[j], recipient_history[j+1]);
            }
            history_count--;
            break;
        }
    }
    // 2. 맨 앞에 추가하기 위해 밀기
    for (int i = (history_count < 10 ? history_count : 9); i > 0; i--) {
        strcpy(recipient_history[i], recipient_history[i-1]);
    }
    strcpy(recipient_history[0], email);
    if (history_count < 10) history_count++;

    // 3. 파일에 즉시 저장
    // 이때!!! w모드라서 파일이 없으면 새로 생성하고, 있으면 덮어쓰기를 함 !!!!!
    char filename[128];
    get_history_filename(filename);
    FILE* fp = fopen(filename, "w");
    for (int i = 0; i < history_count; i++) {
        fprintf(fp, "%s\n", recipient_history[i]);
    }
    fclose(fp);
}

// 발송 이메일 변경
void do_set_nickmail() {
    char new_nick[128];
    system("clear");
    printf("\n--- [ 기본 이메일 설정 (취소 : /c) ] ---\n\n");

    // 1. 현재 설정된 닉네임 이메일 확인 요청
    send_json_data(S_MAIL_CHECK, json_pack("{s:s}", "email", current_email));

    Header head;
    if (recv(global_sock, &head, sizeof(head), 0) <= 0) return;
    char* buf = malloc(head.length + 1);
    recv(global_sock, buf, head.length, 0);
    buf[head.length] = '\0';
    json_t* res = json_loads(buf, 0, NULL);
    const char* cur_nick = json_string_value(json_object_get(res, "nickmail"));

    printf("\n현재 발신자 표시 이메일 : " ANSI_COLOR_CYAN "[ %s ]" ANSI_RESET "\n", cur_nick);
    printf("---------------------------------------------------------\n");
    printf("메시지를 보낼 때 상대방에게 보여질 이메일을 설정합니다.\n");
    printf("(영문/숫자/이메일 형식만 가능, 최대 64자)\n");

    while (1) {
        if (!get_input_or_cancel("\n변경할 이메일 입력 : ", new_nick)) {
            free(buf); json_decref(res);
            return;
        }

        // 제약 조건 체크: 길이
        if (strlen(new_nick) > 64) {
            printf(ANSI_COLOR_RED "[오류] 길이가 너무 깁니다. (최대 64자)\n" ANSI_RESET);
            continue;
        }

        // 제약 조건 체크: 한글 포함 여부 (ASCII 범위 밖 문자 체크)
        int has_non_ascii = 0;
        for (int i = 0; new_nick[i]; i++) {
            if ((unsigned char)new_nick[i] > 127) {
                has_non_ascii = 1;
                break;
            }
        }
        if (has_non_ascii) {
            printf(ANSI_COLOR_RED "[오류] 이메일에는 한글을 사용할 수 없습니다.\n" ANSI_RESET);
            continue;
        }

        // 제약 조건 체크: 이메일 형식 (이미 만들어두신 함수 활용)
        if (!is_valid_email_regex(new_nick)) {
            printf(ANSI_COLOR_RED "[오류] 올바른 이메일 형식이 아닙니다.\n" ANSI_RESET);
            continue;
        }

        break;
    }

    // 2. 서버에 변경 요청 전송
    send_json_data(S_MAIL_ALT, json_pack("{s:s, s:s}", "email", current_email, "new_nickmail", new_nick));

    Header res_head;
    if (recv(global_sock, &res_head, sizeof(res_head), 0) > 0) {
        char* res_buf = malloc(res_head.length + 1);
        recv(global_sock, res_buf, res_head.length, 0);
        res_buf[res_head.length] = '\0';
        json_t* f_json = json_loads(res_buf, 0, NULL);
        
        if (f_json && strcmp(json_string_value(json_object_get(f_json, "status")), "SUCCESS") == 0) {
            strcpy(display_email, new_nick);
            printf("\n" ANSI_COLOR_GREEN "[성공] 기본 발신 이메일이 변경되었습니다 !" ANSI_RESET "\n");
        } else {
            printf("\n" ANSI_COLOR_RED "[실패] 변경할 수 없는 이메일 주소입니다." ANSI_RESET "\n");
        }
        free(res_buf); json_decref(f_json);
    }
    
    free(buf); json_decref(res);
    enter();
}

// 회원 탈퇴
void do_delete_account() {
    char choice[10];
    printf("\n" ANSI_COLOR_RED "!!! 경고 : 회원 탈퇴 시 모든 데이터가 삭제되며 복구할 수 없습니다. !!!" ANSI_RESET "\n");
    printf("정말로 탈퇴하시겠습니까? (Y / N) : ");
    scanf("%9s", choice);
    while(getchar() != '\n');

    if (strcmp(choice, "Y") != 0 && strcmp(choice, "y") != 0) {
        printf("탈퇴를 취소하였습니다.\n");
        enter();
        return;
    }

    // [단계 1] 서버에 탈퇴 요청 전송
    json_t *root = json_object();
    json_object_set_new(root, "email", json_string(current_email));
    send_json_data(DEL_ACCOUNT, root);

    // [단계 2] 서버 응답 수신
    Header head;
    if (recv(global_sock, &head, sizeof(head), 0) <= 0) return;

    char *buf = (char *)malloc(head.length + 1);
    recv(global_sock, buf, head.length, 0);
    buf[head.length] = '\0';

    json_error_t error;
    json_t *res = json_loads(buf, 0, &error);
    const char *status = json_string_value(json_object_get(res, "status"));

    if (status != NULL && strcmp(status, "success") == 0) {
        printf("\n[알림] 서버 계정 삭제 완료. 로컬 데이터를 정리합니다...\n");

        // 로컬 히스토리 파일 삭제
        char history_file[128];
        get_history_filename(history_file);

        if (access(history_file, F_OK) == 0) { // 파일 존재 여부 확인
            if (remove(history_file) == 0) {
                printf("[성공] 히스토리 파일(%s)이 삭제되었습니다.\n", history_file);
            } else {
                perror("[오류] 파일 삭제 실패");
            }
        }

        // 로그아웃 때처럼 메모리에 남은 정보를 즉시 지워줍니다!
        memset(current_email, 0, sizeof(current_email));
        memset(current_name, 0, sizeof(current_name));
        memset(recipient_history, 0, sizeof(recipient_history));
        history_count = 0;

        printf("\n그동안 이용해주셔서 감사합니다.\n");
        enter();
        free(buf);
        json_decref(res);
        reset_program = 1;
        return; // 이전 메뉴로 이동
    } else {
        printf("\n" ANSI_COLOR_RED "[오류] 회원 탈퇴에 실패했습니다: %s" ANSI_RESET "\n", 
               status ? status : "unknown error");
        enter();
    }

    free(buf);
    json_decref(res);

}