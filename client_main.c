// 클라이언트의 메인 파일
// 흩어져 있는 유틸리티, 네트워크, UI 모듈들을 하나로 묶고, 실제 메모리를 할당하며 서버와의 연결을 책임지는 '관제 센터' 역할

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/stat.h>

// 우리가 만든 헤더 파일들 포함
#include "protocol.h"
#include "client_util.h"
#include "client_network.h"
#include "client_ui.h"
#include "client_file.h"
#include "client_dialog.h"

volatile int is_transfer_cancelled = 0; // 클라이언트용 변수 실체 정의

// [1] 전역 변수들의 실제 선언 (여기서 메모리가 할당됨)
int global_sock;
pthread_mutex_t sock_mtx = PTHREAD_MUTEX_INITIALIZER;
char current_email[64] = "";
char current_name[32] = "";
char display_email[64] = "";
char starting_msg[513] = "";
char ending_msg[513] = "";
char current_class[10] = "";
char recipient_history[10][64];
int history_count = 0;
int reset_program = 0;

// [2] 폴더 자동 생성 로직 (시작 시 필수 체크)
void init_directories() {
    struct stat st = {0};
    if (stat("users_history", &st) == -1) {
        mkdir("users_history", 0755);
        printf("[시스템] users_history 폴더를 생성했습니다.\n");
    }
}

// [3] 메인 함수
int main() {
    init_directories(); // 폴더 초기화

    struct sockaddr_in serv_addr;
    memset(&serv_addr, 0, sizeof(serv_addr));
    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port = htons(5020);
    inet_pton(AF_INET, SERVER_IP, &serv_addr.sin_addr);

    // --- 서버 연결 재시도 로직 ---
    int retry_count = 5;
    bool connected = false;

    printf("\n[시스템] 서버(%s)에 연결을 시도합니다...\n", SERVER_IP);

    while (retry_count > 0) {
        global_sock = socket(AF_INET, SOCK_STREAM, 0);
        
        if (connect(global_sock, (struct sockaddr*)&serv_addr, sizeof(serv_addr)) == 0) {
            connected = true;
            break; 
        }

        close(global_sock);
        retry_count--;
        
        if (retry_count > 0) {
            printf("[알림] 연결 실패. 재시도 중... (남은 횟수: %d)\n", retry_count);
            usleep(500000); 
        }
    }

    if (!connected) {
        perror("\n[치명적 에러] 서버와 연결할 수 없습니다.");
        return -1;
    }
    printf("[성공] 서버와 안정적으로 연결되었습니다 !\n");

    // 알림 스레드(5초 주기) 가동
    usleep(100000); 
    pthread_t poll_tid;
    pthread_create(&poll_tid, NULL, polling_thread, NULL);
    pthread_detach(poll_tid);

    pthread_t file_tid;
    pthread_create(&file_tid, NULL, file_worker_thread, NULL);
    pthread_detach(file_tid); //

    // 메인 루프 (회원가입 / 로그인 / 종료)
    while(1) {
        int menu;
        system("clear");
        printf("\n======= 언젠가는 슬기로울 클라우드 =======\n\n");
        printf("1. 회원가입\n2. 로그인\n0. 종료\n");
        menu = get_choice();
        
        switch(menu) {
            case -1:
                enter();
                break;
            case 1:
                do_signup(); // client_ui.h 에 정의됨
                break;
            case 2:
                do_login();  // client_ui.h 에 정의됨
                break;
            case 0:
                close(global_sock);
                printf("프로그램을 종료합니다.\n");
                return 0;
            default:
                printf("\n0 ~ 2번 중에 선택해주세요!\n");
                enter();
        }
    }

    close(global_sock);
    return 0;
}