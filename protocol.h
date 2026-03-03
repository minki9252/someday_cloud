#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <arpa/inet.h>
#include <sys/socket.h>

#define PORT 5020
#define SERVER_IP "10.10.20.113"
#define ADMIN_EMAIL "wanlim12@gmail.com"        // 관리자 이메일(ID)
#define ADMIN_NICKMAIL "manager@someday.cloud"  // 관리자 닉메일(nickmail)
#define ADMIN_NUM "1234"                        // 관리자 암호

// 프로토콜 타입 정의 - 회원가입
#define EMAIL_AUTHCODE     1 // 이메일 중복 검사 + 인증번호요청 (클라이언트 → 서버)
#define EMAIL_AUTHCODE_RES 2 // 위에 따른 응답 (서버 → 클라이언트)
#define VERIFY_CODE        3 // 인증번호 검증 요청 (클라이언트 → 서버)
#define VERIFY_CODE_RES    4 // 검증 결과 응답 (서버 → 클라이언트)
#define SIGNUP             5 // 회원가입 요청 (클라이언트 → 서버)
#define SIGNUP_RES         6 // 회원가입 성공 응답 (서버 → 클라이언트)

// 로그인
#define LOGIN              7 // 로그인 요청 (클라이언트 → 서버)
#define LOGIN_RES          8 // 로그인 성공및실패 (서버 → 클라이언트)

// 회원탈퇴
#define DEL_ACCOUNT        9 // 회원탈퇴 요청
#define DEL_ACCOUNT_RES   10 // 회원탈퇴 응답

/* --- 파일 메뉴 (100번대) --- */
#define FILE_UPLOAD         101 // 파일 업로드 요청
#define FILE_UPLOAD_REJ     102 // 파일 업로드 불가 응답
#define FILE_DOWNLOAD       103 // 파일 다운로드 요청
#define FILE_DOWNLOAD_REJ   104 // 파일 다운로드 불가 응답
#define TRANSFER_RES        105 // 파일 전송 응답
#define COMPLETE_RES        106 // 파일 전송 완료 응답
#define FILE_DELETE         107 // 파일 삭제 요청
#define FILE_DELETE_RES     108 // 파일 삭제 응답
#define DIR_LIST            109 // 폴더 목록 요청(추가)
#define DIR_LIST_RES        110 // 폴더 목록 응답(추가)
#define FILE_LIST           111 // 서버 파일 목록 요청(추가)
#define FILE_LIST_RES       112 // 서버 파일 목록 응답(추가)

/* --- 메시지 메뉴 (200번대) --- */
#define SEARCH_USER         201 // 상대 이메일 존재 여부
#define SEARCH_USER_RES     202 // 상대 이메일 존재 여부 응답
#define SEND_MESSAGE        203 // 메시지 전송
#define SEND_MESSAGE_RES    204 // 메시지 전송 응답
#define MESSAGE_LIST        205 // 메세지 목록 요청(내용 미리 잘라서 보내주기)
#define MESSAGE_LIST_RES    206 // 메세지 목록 요청 응답
#define MESSAGE_READ        207 // 선택 메시지 열기
#define MESSAGE_READ_RES    208 // 선택 메시지 열기 응답(이때 동시에 읽음 표시로 바꾸기)
#define MESSAGE_DELETE      209 // 메시지 삭제
#define MESSAGE_DELETE_RES  210 // 메시지 삭제 응답
#define UNREAD_STATUS       211 // 읽지 않은 메시지(is_read) 여부 확인(메시지 메뉴 진입 시)
#define UNREAD_STATUS_RES   212 // 읽지 않은 메시지 여부 응답 
#define POLLING_CHECK       213 // 신규메시지 확인 
#define POLLING_CHECK_RES   214 // 신규메시지 확인 응답    
#define POLLING_CLEAR       215 // 신규메시지 팝업 창 닫기(is_new 를 0으로 변경 요청)

/* --- 클라우드 및 폴더 설정 (300번대) --- */
#define CLOUD_CHECK         301 // 클라우드 용량 확인
#define CLOUD_CHECK_RES     302 // 클라우드 용량 확인 응답
#define FILE_SIZE           303 // 파일크기 제한 확인
#define FILE_SIZE_RES       304 // 파일크기 제한 확인 응답
#define FILE_SIZE_ALT       305 // 파일크기 제한 수정
#define FILE_SIZE_ALT_RES   306 // 파일크기 제한 수정 응답
#define DOWN_PATH           307 // 다운로드 위치 확인
#define DOWN_PATH_RES       308 // 다운로드 위치 확인 응답
#define DOWN_PATH_ALT       309 // 다운로드 위치 설정
#define DOWN_PATH_ALT_RES   310 // 다운로드 위치 설정 응답
#define CREATE_FOLD         311 // 폴더 생성
#define CREATE_FOLD_RES     312 // 폴더 생성 응답
#define DELETE_FOLD         313 // 폴더 삭제
#define DELETE_FOLD_RES     314 // 폴더 삭제 응답

/* --- 메시징 및 수신 거부 관리 (400번대) --- */
#define S_MESSAGE           401 // 시작메시지 확인
#define S_MESSAGE_RES       402 // 시작메시지 확인 응답
#define S_MESSAGE_ALT       403 // 시작메시지 수정
#define S_MESSAGE_ALT_RES   404 // 시작메시지 수정 응답
#define E_MESSAGE           405 // 마침메시지 확인
#define E_MESSAGE_RES       406 // 마침메시지 확인 응답
#define E_MESSAGE_ALT       407 // 마침메시지 수정
#define E_MESSAGE_ALT_RES   408 // 마침메시지 수정 응답
#define BLACK_LIST          409 // 수신 거부 대상 확인
#define BLACK_LIST_RES      410 // 수신 거부 대상 확인 응답
#define ADD_BLACK_LIST      411 // 수신 거부 대상 추가
#define ADD_BLACK_LIST_RES  412 // 수신 거부 대상 추가 응답
#define SUB_BLACK_LIST      413 // 수신 거부 대상 삭제
#define SUB_BLACK_LIST_RES  414 // 수신 거부 대상 삭제 응답

/* --- 계정 및 서비스 관리 (500번대) --- */
#define SERVICE_CHECK       501 // 요금제 확인
#define SERVICE_CHECK_RES   502 // 요금제 확인 응답
#define SERVICE_ALT         503 // 요금제 변경
#define SERVICE_ALT_RES     504 // 요금제 변경 응답
#define S_MAIL_CHECK        505 // 닉네임 이메일 확인
#define S_MAIL_CHECK_RES    506 // 닉네임 이메일 확인 응답
#define S_MAIL_ALT          507 // 닉네임 이메일 변경
#define S_MAIL_ALT_RES      508 // 닉네임 이메일 변경 응답
#define VERIFY_PW           509 // 비밀번호 입력
#define VERIFY_PW_RES       510 // 비밀번호 입력 응답
#define NAME_ALT            511 // 이름 변경
#define NAME_ALT_RES        512 // 이름 변경 응답
#define PW_ALT              513 // 비밀번호 변경
#define PW_ALT_RES          514 // 비밀번호 변경 응답

/* --- 관리자 메뉴 (600번대) --- */
#define KICKED_BY_ADMIN     601      // 강제 탈퇴 상태 코드
#define KICKED_BY_ADMIN_RES 602      // 유저 강제 탈퇴 응답 (서버 -> 관리자)
#define BROADCAST_MSG       603      // 단체 메시지 요청(관리자 -> 서버)
#define BROADCAST_MSG_RES   604      // 단체 메시지 발송 응답 (서버 -> 관리자)

#define MAX_BUFFER_SIZE 1024
#define MAX_PATH_SIZE    256

/* 전송 타입을 구분하기 위한 열거형 정의 */
typedef enum {
    TYPE_FILE_INFO = 1001,  /* 파일 이름, 크기 등 메타데이터 */
    TYPE_FILE_DATA = 1002,  /* 실제 파일 데이터 조각 */
    TYPE_FILE_END  = 1003,  /* 전송 완료 신호 */
    TYPE_ERROR     = 1004,   /* 용량 초과 등 에러 발생 */
    TYPE_LIST_REQ  = 1005,  /* 파일 목록 요청 */
    TYPE_DOWNLOAD_REQ = 1006, /* 특정 파일 다운로드 요청 */
    TYPE_CANCEL = 1007,  /* 전송 취소 신호 */
    TYPE_JSON_MSG = 1008 /* json 문자열 확인 */
} DataType;

/* 파일 전송용 패킷 구조체 (C 스타일) */
typedef struct {
    int type;                       /* DataType (1, 2, 3...) */
    unsigned int data_size;         /* 이번 패킷에 실린 실제 데이터 크기 */
    char payload[MAX_BUFFER_SIZE];  /* 실제 데이터 (파일명 또는 바이너리 데이터) */
    unsigned long total_file_size;  /* 전체 파일 크기 (등급별 제한 체크용) */
} FilePacket;

/* 스레드에 넘겨줄 인자 구조체 */
typedef struct {
    int socket_fd;
    char file_path[MAX_PATH_SIZE];
    int file_id;
} ThreadArgs;

extern volatile int is_transfer_cancelled; // <-- extern을 붙여서 '선언'만 하기


// JSON 전송 구조체
typedef struct {
    int type;      
    int length;    
} Header;


// [색상 코드 정의]
#define ANSI_RESET        "\033[0m"
#define ANSI_BOLD         "\033[1m"

// 기본 색상
#define ANSI_COLOR_RED    "\033[31m"
#define ANSI_COLOR_GREEN  "\033[32m"
#define ANSI_COLOR_YELLOW "\033[33m"
#define ANSI_COLOR_BLUE   "\033[34m"
#define ANSI_COLOR_CYAN   "\033[36m"
#define ANSI_COLOR_WHITE  "\033[37m"

// 배경 색상 (필요하면 쓰세요!)
#define ANSI_BG_RED       "\033[41m"
#define ANSI_BG_GREEN     "\033[42m"

#endif