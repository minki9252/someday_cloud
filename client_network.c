// 네트워크 통신에 연관된 소스파일

#include "client_network.h"
#include "client_ui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <unistd.h>

// [데이터 전송 공통 함수]
void send_json_data(int type, json_t *root) {
    char *out = json_dumps(root, 0);
    Header head = {type, (int)strlen(out)};
    
    pthread_mutex_lock(&sock_mtx);
    // 1. 헤더 먼저 전송
    if (send(global_sock, &head, sizeof(head), 0) <= 0) {
        pthread_mutex_unlock(&sock_mtx);
        free(out); json_decref(root);
        return;
    }
    // 2. 바디(JSON) 전송
    send(global_sock, out, head.length, 0);
    pthread_mutex_unlock(&sock_mtx);
    
    free(out);
    json_decref(root); 
}

// [Thread] 자동 알림 확인 스레드 (5초마다 실행)
void* polling_thread(void* arg) {
    // 1. 알림 전용 소켓 생성
    int poll_sock = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in serv_addr;
    memset(&serv_addr, 0, sizeof(serv_addr));
    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port = htons(5020);
    inet_pton(AF_INET, SERVER_IP, &serv_addr.sin_addr);

    // 2. 서버 연결
    if (connect(poll_sock, (struct sockaddr*)&serv_addr, sizeof(serv_addr)) < 0) {
        perror("[알림 시스템] 서버 연결 실패");
        return NULL;
    }

    while(1) {        

        if (reset_program == 1) { 
            usleep(500000); // break 대신 잠시 대기하며 루프 유지
            continue; 
        }

        // 로그인이 안 되어 있으면 대기
        if (strlen(current_email) == 0) {
            usleep(500000);
            continue;
        }

        sleep(5); // 5초 주기

        // 잠에서 깨어난 직후 '탈퇴/로그아웃' 여부를 최우선 재확인
        if (reset_program == 1 || strlen(current_email) == 0) {
            if (reset_program == 1) break; // 탈퇴 시 스레드 완전 종료
            continue; // 로그아웃 시 대기
        }

        // 서버에 새 메시지 확인 요청
        json_t *root = json_pack("{s:s}", "email", current_email);
        char *out = json_dumps(root, 0);
        Header head = {POLLING_CHECK, (int)strlen(out)};
        
        send(poll_sock, &head, sizeof(head), 0);
        send(poll_sock, out, head.length, 0);
        free(out); json_decref(root);

        // 응답 수신 및 Zenity 팝업 처리
        Header h;
        if (recv(poll_sock, &h, sizeof(h), 0) > 0) {
            char *buf = malloc(h.length + 1);
            recv(poll_sock, buf, h.length, 0);
            buf[h.length] = '\0';
            
            json_t *res = json_loads(buf, 0, NULL);
            const char* status = json_string_value(json_object_get(res, "status"));

            if (status && strcmp(status, "KICKED") == 0) {
                // 강제 탈퇴 시에도 해당 유저의 로컬 히스토리 파일 파기
                char history_file[128];
                get_history_filename(history_file); //
                
                if (access(history_file, F_OK) == 0) {
                    remove(history_file);
                }

                system("zenity --error --title='보안 알림' --text='🚨 관리자에 의해 계정이 강제 탈퇴되었습니다.\n프로그램을 종료합니다.' --width=300");
                exit(0); // 즉시 종료
            }

            // 2. 정상 응답(SUCCESS)인 경우에만 메시지 알림 처리
            if (status && strcmp(status, "SUCCESS") == 0) {
                int unread = json_integer_value(json_object_get(res, "unread"));

                if (unread > 0) {
                    // 중복 실행 방지 및 알림 팝업
                    if (system("pgrep zenity > /dev/null") != 0) {
                        char cmd[512];
                        snprintf(cmd, sizeof(cmd), 
                            "DISPLAY=:0 zenity --info --title=\"Someday Cloud\" "
                            "--text=\"📬 %s님, 새 메시지가 도착했습니다!\" "
                            "--width=300", current_name);
                        
                        if (system(cmd) == 0) {
                            // 확인 버튼 누르면 알림 상태 해제 요청
                            json_t *clear_root = json_pack("{s:s}", "email", current_email);
                            char *clear_out = json_dumps(clear_root, 0);
                            Header clear_head = {POLLING_CLEAR, (int)strlen(clear_out)};
                            
                            send(poll_sock, &clear_head, sizeof(clear_head), 0);
                            send(poll_sock, clear_out, clear_head.length, 0);
                            
                            free(clear_out); 
                            json_decref(clear_root);
                        }
                    }
                }
            }
            free(buf); 
            json_decref(res);
        }
    }
    close(poll_sock);
    return NULL;
}