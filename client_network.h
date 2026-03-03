// 네트워크 통신에 연관된 헤더파일
// client_network.c에 들어갈 함수의 프로토타입

#ifndef CLIENT_NETWORK_H
#define CLIENT_NETWORK_H

#include <pthread.h>
#include <jansson.h>
#include "protocol.h"

// [1] 전역 변수 선언 (다른 파일에서 공유해서 사용)
extern int global_sock;
extern pthread_mutex_t sock_mtx;
extern char current_email[64];
extern char current_name[32];
extern int reset_program;

// [2] 통신 관련 함수 프로토타입
void send_json_data(int type, json_t *root);
void* polling_thread(void* arg);

#endif