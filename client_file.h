// file_worker_thread와 업로드/다운로드 로직

#ifndef CLIENT_FILE_H
#define CLIENT_FILE_H

#include <stdbool.h>
#include <pthread.h>

// 파일 작업 타입 정의
typedef enum { TASK_NONE, TASK_UPLOAD, TASK_DOWNLOAD, TASK_QUIT } FileTaskType;

typedef struct {
    FileTaskType type;
    char local_path[1024];
    char server_path[512];
    char final_filename[512];
} FileTask;

// 전역 공유 변수
extern FileTask current_file_task;
extern pthread_mutex_t file_mtx;
extern pthread_cond_t file_cond;
extern volatile bool is_transferring;

// 함수 프로토타입
bool check_is_transferring();
void do_file_upload();   // 업로드 전체 흐름 제어
void do_file_download(); // 다운로드 전체 흐름 제어
void do_file_delete();   // 삭제 전체 흐름 제어
void do_actual_download(const char* server_filepath, const char* local_dir); // 서버에서 바이너리 데이터를 받아 로컬 컴퓨터에 파일로 저장하는 다운로드 처리 함수
void do_actual_upload(const char* local_filepath, const char* server_folder, const char* final_filename); // 로컬 컴퓨터의 파일을 읽어 서버로 바이너리 데이터와 메타데이터를 전송하는 업로드 처리 함수
bool select_server_file_dialog(char* target_file, size_t max_len, const char* title, const char* msg); // 서버 파일 선택 다이얼로그
void* file_worker_thread(void* arg);  // 메인 UI 화면과 분리되어 백그라운드에서 파일 송수신을 담당하는 워커 스레드 함수
bool select_local_dir_dialog(char* local_dir, size_t max_len, const char* default_path);
bool select_server_folder_dialog(char* target_dir, size_t max_len);
bool open_file_dialog(char* filepath, size_t max_len);  // 파일 업로드 함수(수정본)

void cloud_check();     // 파일 설정 - 클라우드 용량 확인
void file_size_limit(); // 파일 설정 - 파일 크기 제한
void file_down_location();  // 파일 설정 - 다운로드 위치 설정
void fold_manage();         // 파일 설정 - 폴더 관리


#endif