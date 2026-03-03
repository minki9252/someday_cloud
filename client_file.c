// file_worker_thread와 업로드/다운로드 로직

#include "client_file.h"
#include "client_dialog.h"
#include "client_network.h"
#include "client_util.h"
#include <sys/stat.h>
#include <sys/time.h>

// 전역 변수 실체 정의
FileTask current_file_task = {TASK_NONE, "", ""};
pthread_mutex_t file_mtx = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t file_cond = PTHREAD_COND_INITIALIZER;
volatile bool is_transferring = false;

// 전송 상태를 확인하는 함수
bool check_is_transferring() {
    bool state;
    pthread_mutex_lock(&file_mtx);
    state = is_transferring;
    pthread_mutex_unlock(&file_mtx);
    return state;
}

// 업로드 전체 흐름 제어 (메뉴에서 1번 선택 시)
void do_file_upload() {
    
    while(1) {
        system("clear");
        if (check_is_transferring()) { // 안전한 스레드 검사
            printf("\n[!] 파일 전송중입니다. 완료 후 시도해주세요.\n");
            enter(); 
            return;
        }

        char filepath[1024] = {0};
        if (open_file_dialog(filepath, sizeof(filepath))) {
            struct stat st; stat(filepath, &st);
            char* original_name = strrchr(filepath, '/');
            original_name = (original_name == NULL) ? filepath : original_name + 1;

            // 용량 확인 (클라이언트 주도)
            json_t *req_cap = json_object();
            json_object_set_new(req_cap, "email", json_string(current_email));
            send_json_data(CLOUD_CHECK, req_cap);

            Header res_head;
            if (recv(global_sock, &res_head, sizeof(res_head), MSG_WAITALL) > 0) {
                char* res_buf = (char*)malloc(res_head.length + 1);
                recv(global_sock, res_buf, res_head.length, MSG_WAITALL);
                res_buf[res_head.length] = '\0';
                json_t* res_json = json_loads(res_buf, 0, NULL);
                long total = json_integer_value(json_object_get(res_json, "total"));
                long used = json_integer_value(json_object_get(res_json, "used"));
                free(res_buf); json_decref(res_json);

                if (used + (long)st.st_size > total) {
                    // 터미널 출력 대신 팝업창을 띄우고 돌아갑니다.
                    show_warning_dialog("용량 부족", "클라우드 남은 용량이 부족하여\n업로드할 수 없습니다.");
                    return;
                }
            }
            
            char confirm_msg[2048];
            if(st.st_size < 1024 * 1024)
                snprintf(confirm_msg, sizeof(confirm_msg), "파일명 : %s\n용량 : %.2f KB\n\n업로드 하시겠습니까?", original_name, (double)st.st_size / (1024));
            else
                snprintf(confirm_msg, sizeof(confirm_msg), "파일명 : %s\n용량 : %.2f MB\n\n업로드 하시겠습니까?", original_name, (double)st.st_size / (1024 * 1024));
            
            if (confirm_dialog("파일 업로드 확인", confirm_msg)) {
                char target_dir[512] = {0};
                if (select_server_folder_dialog(target_dir, sizeof(target_dir))) {
                    
                    // 파일명 중복 확인 및 _1 생성 (클라이언트 주도)
                    char final_name[512];
                    strcpy(final_name, original_name);
                    
                    json_t *req_list = json_object();
                    json_object_set_new(req_list, "email", json_string(current_email));
                    send_json_data(FILE_LIST, req_list); 

                    Header list_head;
                    if (recv(global_sock, &list_head, sizeof(list_head), MSG_WAITALL) > 0) {
                        char* list_buf = (char*)malloc(list_head.length + 1);
                        recv(global_sock, list_buf, list_head.length, MSG_WAITALL);
                        list_buf[list_head.length] = '\0';
                        
                        json_t* list_json = json_loads(list_buf, 0, NULL);
                        json_t* files_array = json_object_get(list_json, "files");

                        int count = 1;
                        bool is_duplicate = true;
                        
                        // 파일 이름과 확장자 분리 (예: test.txt -> test 와 .txt)
                        char base[256] = {0}; char ext[64] = {0};
                        char* dot = strrchr(original_name, '.');
                        if (dot) {
                            strncpy(base, original_name, dot - original_name);
                            strcpy(ext, dot);
                        } else {
                            strcpy(base, original_name);
                        }

                        // 중복되지 않는 이름을 찾을 때까지 반복
                        while(is_duplicate) {
                            is_duplicate = false;
                            char check_path[1024];
                            // 서버의 파일 목록 경로 형태(/폴더명/파일명)에 맞춰 조립
                            snprintf(check_path, sizeof(check_path), "%s/%s", strcmp(target_dir, "/") == 0 ? "" : target_dir, final_name);
                            
                            size_t index; json_t* value;
                            json_array_foreach(files_array, index, value) {
                                if (strcmp(json_string_value(value), check_path) == 0) {
                                    is_duplicate = true;
                                    snprintf(final_name, sizeof(final_name), "%s_%d%s", base, count++, ext);
                                    break; // 이름이 겹치면 뒤에 숫자를 올리고 다시 검사
                                }
                            }
                        }
                        free(list_buf); json_decref(list_json);
                    }

                    pthread_mutex_lock(&file_mtx);
                    current_file_task.type = TASK_UPLOAD;
                    is_transferring = true;
                    strcpy(current_file_task.local_path, filepath);
                    strcpy(current_file_task.server_path, target_dir);
                    strcpy(current_file_task.final_filename, final_name); // 확정된 이름 넘기기
                    pthread_cond_signal(&file_cond); 
                    pthread_mutex_unlock(&file_mtx);
                    
                    printf("\n[시스템] 파일 업로드를 시작합니다...");
                    enter();
                    return;
                } 
                else { 
                    printf("\n[취소] 업로드를 취소했습니다."); 
                    enter(); 
                    return; 
                }
            } 

            else { 
                printf("\n[취소] 업로드를 취소했습니다."); 
                enter(); 
                return;
            }
        }
        else {
            printf("\n[취소] 업로드를 취소했습니다.");
            enter(); 
            return; 
        }
    }
}

// 다운로드 전체 흐름 제어 (메뉴에서 2번 선택 시)
void do_file_download() {
    while(1) {
        system("clear");

        if (check_is_transferring()) { // 안전한 스레드 검사
            printf("\n[!] 파일 전송중입니다. 완료 후 시도해주세요.\n");
            enter(); 
            return;
        }

        char target_file[512] = {0};

        if (select_server_file_dialog(target_file, sizeof(target_file), "파일 다운로드", "다운로드할 파일을 선택하세요.")) {
            json_t *req = json_object();
            json_object_set_new(req, "email", json_string(current_email));
            send_json_data(DOWN_PATH, req); 

            Header res_head;
            recv(global_sock, &res_head, sizeof(res_head), MSG_WAITALL);
            char* res_buf = (char*)malloc(res_head.length + 1);
            recv(global_sock, res_buf, res_head.length, MSG_WAITALL);
            res_buf[res_head.length] = '\0';
            
            json_t* res_json = json_loads(res_buf, 0, NULL);
            const char* saved_path = json_string_value(json_object_get(res_json, "downPath"));

            // 다운로드 경로 문제 수정 위해 추가함. 
            char abs_path[512];
            if (saved_path && saved_path[0] != '/') {
                const char* home = getenv("HOME");
                if (!home) home = "/tmp";
                snprintf(abs_path, sizeof(abs_path), "%s/%s", home, saved_path);
                saved_path = abs_path;
            }

            char local_dir[512] = {0};
            if (select_local_dir_dialog(local_dir, sizeof(local_dir), saved_path)) {
                pthread_mutex_lock(&file_mtx);
                current_file_task.type = TASK_DOWNLOAD;
                is_transferring = true;
                strcpy(current_file_task.server_path, target_file);
                strcpy(current_file_task.local_path, local_dir);
                pthread_cond_signal(&file_cond); 
                pthread_mutex_unlock(&file_mtx);
                
                printf("\n[시스템] 파일 다운로드를 시작합니다...\n");
            } else printf("\n[취소] 다운로드를 취소했습니다.");

            free(res_buf); 
            json_decref(res_json);
        } 
        
        else {  // 다운로드할 파일이 없는경우
            enter(); 
            return;
        }
        enter();
        return;
    }
}

// 파일 삭제 
// [client_file.c] do_file_delete 수정
void do_file_delete() {
    while(1) { // 연속 삭제가 가능하도록 루프 처리
        system("clear");
        if (check_is_transferring()) { // 안전한 스레드 검사
            printf("\n[!] 파일 전송중입니다. 완료 후 시도해주세요.\n");
            enter(); 
            return;
        }
        char target_file[512] = {0};

        // 최신 목록을 불러와서 파일 선택
        if (!select_server_file_dialog(target_file, sizeof(target_file), "삭제", "삭제할 파일을 선택하세요.")) {
            enter();
            break; // 취소 시 루프 탈출
        }

        if (confirm_dialog("삭제 확인", "정말 삭제하시겠습니까? 이 작업은 되돌릴 수 없습니다.")) {
            json_t *req = json_pack("{s:s, s:s}", "email", current_email, "targetFile", target_file);
            send_json_data(FILE_DELETE, req); // 117번 요청

            Header res_head;
            if (recv(global_sock, &res_head, sizeof(res_head), MSG_WAITALL) > 0) {
                char* res_buf = (char*)malloc(res_head.length + 1);
                recv(global_sock, res_buf, res_head.length, MSG_WAITALL);
                res_buf[res_head.length] = '\0';

                json_t* res_json = json_loads(res_buf, 0, NULL);
                if (res_json && strcmp(json_string_value(json_object_get(res_json, "status")), "SUCCESS") == 0) {
                    printf("\n" ANSI_COLOR_GREEN "[성공] 파일이 서버와 DB에서 삭제되었습니다." ANSI_RESET "\n");
                } else {
                    printf("\n" ANSI_COLOR_RED "[실패] 삭제 실패 (파일이 없거나 권한 부족)" ANSI_RESET "\n");
                }
                free(res_buf); json_decref(res_json);
                enter();
                return;
            }
        }
        else {
            printf("\n[취소] 파일 삭제를 취소했습니다.");
            enter();
            return;
        }
    }
}

// 서버에서 바이너리 데이터를 받아 로컬 컴퓨터에 파일로 저장하는 다운로드 처리 함수
// [client_file.c] do_actual_download 고속 버전
void do_actual_download(const char* server_filepath, const char* local_dir) {
    // 1. 데이터 전용 소켓 생성 및 연결
    int data_sock = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in serv_addr;
    memset(&serv_addr, 0, sizeof(serv_addr));
    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port = htons(PORT);
    inet_pton(AF_INET, SERVER_IP, &serv_addr.sin_addr);

    if (connect(data_sock, (struct sockaddr*)&serv_addr, sizeof(serv_addr)) < 0) {
        printf("\n" ANSI_COLOR_RED "[오류] 다운로드 채널 연결 실패!" ANSI_RESET "\n");
        return;
    }

    printf("\n" ANSI_COLOR_CYAN "[시스템] 파일 다운로드 준비 중..." ANSI_RESET "\n");

    // 2. 다운로드 요청 전송 (data_sock 직접 사용)
    json_t *req = json_pack("{s:s, s:s}", "email", current_email, "targetFile", server_filepath);
    char *json_out = json_dumps(req, 0);
    Header download_head = {FILE_DOWNLOAD, (int)strlen(json_out)}; // 114번
    send(data_sock, &download_head, sizeof(download_head), 0);
    send(data_sock, json_out, download_head.length, 0);
    free(json_out); json_decref(req);

    // 3. 서버의 파일 정보 응답 수신
    Header res_head;
    if (recv(data_sock, &res_head, sizeof(res_head), MSG_WAITALL) <= 0) return;
    char* res_buf = (char*)malloc(res_head.length + 1);
    recv(data_sock, res_buf, res_head.length, MSG_WAITALL);
    res_buf[res_head.length] = '\0';

    json_t* res_json = json_loads(res_buf, 0, NULL);
    if (strcmp(json_string_value(json_object_get(res_json, "status")), "SUCCESS") != 0) {
        printf("\n" ANSI_COLOR_RED "[실패] 서버 거부: %s" ANSI_RESET "\n", json_string_value(json_object_get(res_json, "msg")));
        free(res_buf); json_decref(res_json); close(data_sock); return;
    }

    const char* fileName = json_string_value(json_object_get(res_json, "fileName"));
    long expected_size = json_integer_value(json_object_get(res_json, "fileSize"));

    // 로컬 저장 경로 설정 및 중복 이름 처리
    char fullPath[2048];
    // 파일명과 확장자 분리
    char baseName[512] = {0}, ext[64] = {0};
    char* dot = strrchr(fileName, '.');
    if (dot) {
        strncpy(ext, dot, sizeof(ext));           // ".txt"
        strncpy(baseName, fileName, dot - fileName);
        baseName[dot - fileName] = '\0';          // "test"
    } else {
        strncpy(baseName, fileName, sizeof(baseName));
    }

    snprintf(fullPath, sizeof(fullPath), "%s/%s%s", local_dir, baseName, ext);
    int count = 1;
    while (access(fullPath, F_OK) == 0) {
        snprintf(fullPath, sizeof(fullPath), "%s/%s_%d%s", local_dir, baseName, count++, ext);
    }

    // 4. 고속 데이터 수신 시작 (64KB 버퍼)
    FILE* fp = fopen(fullPath, "wb");
    if (fp) {
        char buffer[65536]; 
        long received = 0;
        
        if (expected_size < 1024 * 1024)
            printf("[다운로드] '%s' 다운로드 시작 (%.2f KB)\n", fileName, (double)expected_size/1024);
        else
            printf("[다운로드] '%s' 다운로드 시작 (%.2f MB)\n", fileName, (double)expected_size/(1024*1024));
        fflush(stdout);        

        while (received < expected_size) {
            Header data_head;
            if (recv(data_sock, &data_head, sizeof(data_head), MSG_WAITALL) <= 0) break;

            // 데이터 조각 수신 1002번
            int n = recv(data_sock, buffer, data_head.length, MSG_WAITALL);
            if (n <= 0) break;

            fwrite(buffer, 1, n, fp);
            received += n;

            if (received % (1024 * 1024 * 10) == 0) { // 10MB마다 진행률
                fprintf(stderr,"-> 다운로드중... (%.2f%%)\r", (double)received/expected_size * 100);
                fflush(stderr);
            }
        }
        fclose(fp);

        // 5. 서버의 종료 신호 확인
        Header end_head;
        recv(data_sock, &end_head, sizeof(end_head), MSG_WAITALL); // TYPE_FILE_END(1003) 대기
        
        printf("\n" ANSI_COLOR_GREEN "[성공] '%s' 다운로드 완료!" ANSI_RESET "\n", fileName);
    }

    free(res_buf); json_decref(res_json);
    close(data_sock);
}

// 로컬 컴퓨터의 파일을 읽어 서버로 바이너리 데이터와 메타데이터를 전송하는 업로드 처리 함수
// [client_file.c] 대용량 고속 전송 버전 do_actual_upload
void do_actual_upload(const char* local_filepath, const char* server_folder, const char* final_filename) {
    // 1. 데이터 전송 전용 소켓(data_sock) 생성 및 연결
    int data_sock = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in serv_addr;
    memset(&serv_addr, 0, sizeof(serv_addr));
    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port = htons(PORT); // protocol.h의 5020번
    inet_pton(AF_INET, SERVER_IP, &serv_addr.sin_addr);

    if (connect(data_sock, (struct sockaddr*)&serv_addr, sizeof(serv_addr)) < 0) {
        printf("\n" ANSI_COLOR_RED "[오류] 데이터 전용 채널 연결 실패!" ANSI_RESET "\n");
        return;
    }

    // 2. 파일 정보 확인
    struct stat st;
    if (stat(local_filepath, &st) == -1) {
        printf("\n[오류] 파일을 읽을 수 없습니다.\n");
        close(data_sock); return;
    }

    printf("\n" ANSI_COLOR_CYAN "[시스템] 파일 업로드 시작..." ANSI_RESET "\n");
    printf(">> 파일명: %s\n", final_filename);
    if (st.st_size < 1024 * 1024)
        printf(">> 크  기: %.2f KB\n", (double)st.st_size / 1024);
    else
        printf(">> 크  기: %.2f MB\n", (double)st.st_size / (1024 * 1024));
    fflush(stdout);

    // 3. 메타데이터(업로드 요청) 전송
    // 중요: global_sock이 아닌 data_sock으로 직접 보냅니다!
    json_t *root = json_object();
    json_object_set_new(root, "type", json_integer(FILE_UPLOAD)); 
    json_object_set_new(root, "email", json_string(current_email));
    json_object_set_new(root, "fileName", json_string(final_filename));
    json_object_set_new(root, "fileSize", json_integer((long)st.st_size));
    json_object_set_new(root, "targetFolder", json_string(server_folder)); 

    char *json_out = json_dumps(root, 0);
    Header auth_head = {FILE_UPLOAD, (int)strlen(json_out)};
    send(data_sock, &auth_head, sizeof(auth_head), 0);
    send(data_sock, json_out, auth_head.length, 0);
    free(json_out);
    json_decref(root);

    // 4. 서버의 업로드 승인 대기
    Header res_head;
    if (recv(data_sock, &res_head, sizeof(res_head), MSG_WAITALL) <= 0) {
        printf("\n[오류] 서버 응답이 없습니다.\n");
        close(data_sock); return;
    }

    char* res_buf = (char*)malloc(res_head.length + 1);
    recv(data_sock, res_buf, res_head.length, MSG_WAITALL);
    res_buf[res_head.length] = '\0';
    json_t* res_json = json_loads(res_buf, 0, NULL);
    
    if (strcmp(json_string_value(json_object_get(res_json, "status")), "SUCCESS") != 0) {
        printf("\n" ANSI_COLOR_RED "[거부] %s" ANSI_RESET "\n", json_string_value(json_object_get(res_json, "msg")));
        free(res_buf); json_decref(res_json); close(data_sock); return;
    }
    free(res_buf); json_decref(res_json);

    // 5. 실제 파일 데이터 전송 (64KB 고속 버퍼 사용)
    FILE *fp = fopen(local_filepath, "rb");
    char buffer[65536]; 
    size_t bytes_read;
    long total_sent = 0;

    while ((bytes_read = fread(buffer, 1, sizeof(buffer), fp)) > 0) {
        Header data_head = {TYPE_FILE_DATA, (int)bytes_read}; // 1002번
        if (send(data_sock, &data_head, sizeof(data_head), 0) <= 0) break;
        if (send(data_sock, buffer, bytes_read, 0) <= 0) break;
        
        total_sent += bytes_read;
        if (total_sent % (1024 * 1024 * 10) == 0) { // 10MB마다 진행률
            fprintf(stderr,"-> 업로드중... (%.2f%%)\r",(double)total_sent/st.st_size * 100);
            fflush(stderr);
        }

        usleep(50); // 멀티태스킹을 위한 최소한의 CPU 양보
    }
    fclose(fp);

    // 5. 서버 최종 확인(COMPLETE_RES) 대기
    printf("\n[대기] 서버 DB 등록 확인 중...\n");
    Header final_head;
    
    struct timeval tv = {10, 0}; // 10초 타임아웃 (안정적 전송 처리 위해 추가)
    setsockopt(data_sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    if (recv(data_sock, &final_head, sizeof(final_head), MSG_WAITALL) > 0) {
        if (final_head.type == COMPLETE_RES) { // 105번
            printf("\n" ANSI_COLOR_GREEN "[성공] '%s' 업로드 완료!" ANSI_RESET "\n", final_filename);
        }
    }
    close(data_sock);
}

// 서버 파일 선택 다이얼로그
bool select_server_file_dialog(char* target_file, size_t max_len, const char* title, const char* msg) {
    json_t *req = json_object();
    json_object_set_new(req, "email", json_string(current_email));
    send_json_data(FILE_LIST, req); 

    Header res_head;
    if (recv(global_sock, &res_head, sizeof(res_head), MSG_WAITALL) <= 0) return false;
    
    char* res_buf = (char*)malloc(res_head.length + 1);
    recv(global_sock, res_buf, res_head.length, MSG_WAITALL);
    res_buf[res_head.length] = '\0';

    json_t* res_json = json_loads(res_buf, 0, NULL);
    if (!res_json) {
        show_warning_dialog("오류", "데이터를 읽는 데 실패했습니다.");
        free(res_buf);
        return false;
    }

    json_t* files_array = json_object_get(res_json, "files");

    // 파일 목록이 비어있는지 확인
    if (!files_array || json_array_size(files_array) == 0) {
        printf("\n\n[알림] 서버에 저장된 파일이 없습니다.");
        free(res_buf);
        json_decref(res_json);
        return false; // Zenity를 실행하지 않고 바로 종료
    }
    
    char command[4096] = {0};
    size_t index; json_t* value;

#ifdef __linux__
    snprintf(command, sizeof(command), "zenity --list --title=\"%s\" --text=\"%s\" --radiolist --column=\"선택\" --column=\"파일명\"", title, msg);
    json_array_foreach(files_array, index, value) {
        snprintf(command + strlen(command), sizeof(command) - strlen(command), " %s \"%s\"", index == 0 ? "TRUE" : "FALSE", json_string_value(value));
    }
#else
    snprintf(command, sizeof(command), "powershell -Command \"Add-Type -AssemblyName System.Windows.Forms; $f=New-Object System.Windows.Forms.Form; $f.Text='%s'; $c=New-Object System.Windows.Forms.ComboBox; $c.Location='20,20'; $c.DropDownStyle='DropDownList'; ", title);
    json_array_foreach(files_array, index, value) {
        snprintf(command + strlen(command), sizeof(command) - strlen(command), "[void]$c.Items.Add('%s'); ", json_string_value(value));
    }
    strcat(command, "$c.SelectedIndex=0; $f.Controls.Add($c); $b=New-Object System.Windows.Forms.Button; $b.Text='OK'; $b.Location='100,60'; $b.Add_Click({$f.DialogResult='OK';$f.Close()}); $f.Controls.Add($b); if($f.ShowDialog() -eq 'OK'){Write-Host $c.SelectedItem}\"");
#endif

    bool success = false;
    FILE *f = popen(command, "r");
    if (f && fgets(target_file, max_len, f)) {
        target_file[strcspn(target_file, "\n")] = 0;
        success = true;
    }
    if (f) pclose(f); free(res_buf); json_decref(res_json);
    return success;
}

// 메인 UI 화면과 분리되어 백그라운드에서 파일 송수신을 담당하는 워커 스레드 함수
void* file_worker_thread(void* arg) {
    while (1) {
        pthread_mutex_lock(&file_mtx);
        
        // 현재 할당된 작업이 없으면 시스템 자원 낭비를 막기 위해 조건 변수로 수면 상태 돌입
        while (current_file_task.type == TASK_NONE) {
            pthread_cond_wait(&file_cond, &file_mtx);
        }

        // 프로그램 종료 신호가 들어오면 스레드 무한 루프 탈출
        if (current_file_task.type == TASK_QUIT) {
            pthread_mutex_unlock(&file_mtx);
            break;
        }

        // 전송 시작을 알리는 변수를 켜서 다른 파일 메뉴에 진입하는 것을 차단
        FileTask task = current_file_task;
        is_transferring = true; 
        pthread_mutex_unlock(&file_mtx);

        if (task.type == TASK_UPLOAD) {
            do_actual_upload(task.local_path, task.server_path, task.final_filename); 
        }
        else if (task.type == TASK_DOWNLOAD) {
            do_actual_download(task.server_path, task.local_path);
        }

        // 작업이 끝나면 전송 상태를 끄고 다음 작업을 기다림
        pthread_mutex_lock(&file_mtx);
        current_file_task.type = TASK_NONE;
        is_transferring = false;
        pthread_mutex_unlock(&file_mtx);
    }
    return NULL;
}

bool select_local_dir_dialog(char* local_dir, size_t max_len, const char* default_path) {
    char command[1024];
    const char* target_path = default_path;
    char fallback[512];

    struct stat st = {0};
    if (stat(default_path, &st) == -1) {
        snprintf(fallback, sizeof(fallback), "%s/다운로드/", getenv("HOME"));
        target_path = fallback;
    }

#ifdef __linux__
    /* Zenity 버전에 따라 가장 확실한 방법은 경로 끝에 "/"를 붙이고 
       내부의 파일이 보이게 유도하거나 특정 환경 변수를 이용하는 것입니다.가
    */
    snprintf(command, sizeof(command), 
             "zenity --file-selection --directory --title=\"저장 폴더 선택\" --filename=\"%s/someday.cloud\"",
             target_path);
#else
    snprintf(command, sizeof(command), 
             "powershell -Command \"Add-Type -AssemblyName System.Windows.Forms; "
             "$f=New-Object System.Windows.Forms.FolderBrowserDialog; "
             "$f.SelectedPath=[Environment]::GetFolderPath('UserProfile')+'\\Downloads'; "
             "if($f.ShowDialog() -eq 'OK'){Write-Host $f.SelectedPath}\"");
#endif

    FILE *f = popen(command, "r");
    if (f && fgets(local_dir, max_len, f)) {
        local_dir[strcspn(local_dir, "\n")] = 0;
        
        // 경로 끝의 슬래시 정리
        size_t len = strlen(local_dir);
        if (len > 1 && local_dir[len-1] == '/') {
            local_dir[len-1] = '\0';
        }
        
        pclose(f); 
        return true;
    }
    if (f) pclose(f); 
    return false;
}

bool select_server_folder_dialog(char* target_dir, size_t max_len) {
    json_t *req = json_object();
    json_object_set_new(req, "email", json_string(current_email));
    send_json_data(DIR_LIST, req);

    Header res_head;
    if (recv(global_sock, &res_head, sizeof(res_head), MSG_WAITALL) <= 0) return false;
    
    char* res_buf = (char*)malloc(res_head.length + 1);
    recv(global_sock, res_buf, res_head.length, MSG_WAITALL);
    res_buf[res_head.length] = '\0';

    json_t* res_json = json_loads(res_buf, 0, NULL);
    json_t* dirs_array = json_object_get(res_json, "dirs");
    
    char command[4096] = {0};
    size_t index; json_t* value;

#ifdef __linux__
    snprintf(command, sizeof(command), 
        "zenity --list --title=\"서버 위치 선택\" --text=\"저장할 서버의 폴더를 선택하세요\" "
        "--radiolist --column=\"선택\" --column=\"서버 폴더경로\"");
    
    json_array_foreach(dirs_array, index, value) {
        const char* dir_str = json_string_value(value);
        char append_str[512];
        snprintf(append_str, sizeof(append_str), " %s \"%s\"", index == 0 ? "TRUE" : "FALSE", dir_str);
        strcat(command, append_str);
    }
#else
    snprintf(command, sizeof(command), 
        "powershell -Command \"Add-Type -AssemblyName System.Windows.Forms; "
        "$f = New-Object System.Windows.Forms.Form; $f.Text='서버 폴더 선택'; $f.Size=New-Object System.Drawing.Size(300,150); $f.StartPosition='CenterScreen'; "
        "$c = New-Object System.Windows.Forms.ComboBox; $c.Location=New-Object System.Drawing.Point(20,20); $c.Size=New-Object System.Drawing.Size(240,20); $c.DropDownStyle='DropDownList'; ");
    
    json_array_foreach(dirs_array, index, value) {
        const char* dir_str = json_string_value(value);
        char append_str[512];
        snprintf(append_str, sizeof(append_str), "[void]$c.Items.Add('%s'); ", dir_str);
        strcat(command, append_str);
    }
    
    strcat(command, "$c.SelectedIndex=0; $f.Controls.Add($c); "
        "$b = New-Object System.Windows.Forms.Button; $b.Text='확인'; $b.Location=New-Object System.Drawing.Point(100,60); "
        "$b.Add_Click({$f.DialogResult=[System.Windows.Forms.DialogResult]::OK; $f.Close()}); $f.Controls.Add($b); "
        "if($f.ShowDialog() -eq [System.Windows.Forms.DialogResult]::OK){ Write-Host $c.SelectedItem }\"");
#endif

    bool success = false;
    FILE *f = popen(command, "r");
    if (f != NULL && fgets(target_dir, max_len, f) != NULL) {
        target_dir[strcspn(target_dir, "\n")] = 0; 
        success = true;
    }
    
    if (f) pclose(f); free(res_buf); json_decref(res_json);
    return success;
}

// 파일 업로드 함수
bool open_file_dialog(char* filepath, size_t max_len) {
    if (filepath == NULL || max_len == 0) return false;

#ifdef _WIN32
    // --- [Windows 로직: Win32 API] ---
    OPENFILENAMEA ofn;       // 공용 대화상자 구조체 (ANSI 버전)
    char szFile[MAX_PATH] = { 0 };
    char initial_dir[MAX_PATH] = { 0 };

    // 바탕화면 경로 확보 (USERPROFILE 환경변수 활용)
    const char* user_profile = getenv("USERPROFILE");
    if (user_profile != NULL) {
        snprintf(initial_dir, sizeof(initial_dir), "%s\\Desktop", user_profile);
    }

    ZeroMemory(&ofn, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = NULL;
    ofn.lpstrFile = szFile;
    ofn.nMaxFile = sizeof(szFile);
    ofn.lpstrFilter = "모든 파일 (*.*)\0*.*\0";
    ofn.nFilterIndex = 1;
    ofn.lpstrInitialDir = (initial_dir[0] != '\0') ? initial_dir : NULL;
    ofn.lpstrTitle = "업로드할 파일 선택";
    ofn.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;

    if (GetOpenFileNameA(&ofn)) {
        strncpy(filepath, ofn.lpstrFile, max_len - 1);
        filepath[max_len - 1] = '\0';
        return true;
    }
    return false;

#else
    // --- [Linux 로직: Zenity 활용] ---
    char command[2048];
    char desktop_path[1024];
    const char* home_dir = getenv("HOME");
    
    if (home_dir == NULL) home_dir = "/";

    // 리눅스 한글/영문 바탕화면 경로 우선순위 체크
    struct stat st;
    snprintf(desktop_path, sizeof(desktop_path), "%s/바탕화면", home_dir);
    if (stat(desktop_path, &st) == -1) {
        // '바탕화면'이 없으면 'Desktop' 시도
        snprintf(desktop_path, sizeof(desktop_path), "%s/Desktop", home_dir);
        if (stat(desktop_path, &st) == -1) {
            // 둘 다 없으면 홈 디렉토리
            strncpy(desktop_path, home_dir, sizeof(desktop_path));
        }
    }

    // Zenity 명령어 구성 (한글 경로 및 타이틀 설정)
    snprintf(command, sizeof(command), 
             "zenity --file-selection --title=\"업로드할 파일 선택\" --filename=\"%s/someday.cloud\"", 
             desktop_path);

    FILE *f = popen(command, "r");
    if (f == NULL) return false;

    if (fgets(filepath, max_len, f) != NULL) {
        // 줄바꿈 문자 제거 (중요: 파일 시스템 접근 시 에러 방지)
        filepath[strcspn(filepath, "\r\n")] = 0;
        
        int status = pclose(f);
        // Zenity는 사용자가 취소하면 0이 아닌 값을 반환함
        return (status == 0 && strlen(filepath) > 0);
    }

    pclose(f);
    return false;
#endif
}

// 파일 설정 - 클라우드 용량 확인
void cloud_check() {

    json_t *req = json_object();
    json_object_set_new(req, "email", json_string(current_email));
    send_json_data(CLOUD_CHECK, req);

    Header res_head;
    if (recv(global_sock, &res_head, sizeof(res_head), MSG_WAITALL) > 0) {
        char* res_buf = (char*)malloc(res_head.length + 1);
        recv(global_sock, res_buf, res_head.length, MSG_WAITALL);
        res_buf[res_head.length] = '\0';

        json_t* res_json = json_loads(res_buf, 0, NULL);
        long total = json_integer_value(json_object_get(res_json, "total"));
        long used = json_integer_value(json_object_get(res_json, "used"));
        double pct = (total > 0) ? ((double)used / total) * 100.0 : 0;

        // --- [추가/수정] Zenity 팝업 출력 로직 ---
        char capacity_msg[1024];
        char command[1200];
        
        printf( "\n사용자 : %s님\n\n"
                "클라우드 용량 : %ld MB\n"
                "사용중인 용량 : %ld MB\n"
                "비어있는 용량 : %ld MB\n\n"
                "전체 용량의 %.1f%%를 사용중입니다.",
                current_name,
                total / (1024 * 1024), 
                used / (1024 * 1024), 
                (total - used) / (1024 * 1024), 
                pct);        
    }

    enter();
}

// 파일 설정 - 파일 크기 제한
void file_size_limit() {

    system("clear");

    while(1) {
        printf("=== [ 파일 크기 제한 ] === ");

        // 1. 서버에 현재 설정된 제한값 요청 (프로토콜 303)
        json_t *query_req = json_object();
        json_object_set_new(query_req, "email", json_string(current_email));
        send_json_data(FILE_SIZE, query_req); 

        Header q_res_head;
        long current_limit_mb = 0;
        // 서버 응답 대기 (프로토콜 304 수신)
        if (recv(global_sock, &q_res_head, sizeof(q_res_head), MSG_WAITALL) > 0) {
            char* q_res_buf = (char*)malloc(q_res_head.length + 1);
            recv(global_sock, q_res_buf, q_res_head.length, MSG_WAITALL);
            q_res_buf[q_res_head.length] = '\0';

            json_t* q_res_json = json_loads(q_res_buf, 0, NULL);
            long limit_bytes = json_integer_value(json_object_get(q_res_json, "limitBytes"));
            current_limit_mb = limit_bytes / (1024 * 1024); // MB 단위 변환
            free(q_res_buf); json_decref(q_res_json);
        }

        // 2. Zenity 입력창 구성 (현재 제한값 포함)
        char input_buf[256] = {0};
        char msg[512];

        long limit_mb;
        if (current_limit_mb == 0)
            printf("\n현재 설정된 제한 크기 : 무제한\n");
        else    
            printf("\n현재 설정된 제한 크기 : %ld MB\n",current_limit_mb);

        printf("\n======================================\n\n");

        while(1){
            printf("변경할 파일 제한 크기를 입력하세요 (MB 단위, 0 = 무제한) : ");
            
            // 숫자만 입력받게(예외 처리)
            int get_digit = scanf("%ld", &limit_mb);
            int get_ch = getchar();
            if (get_ch != '\n')                   
                while(getchar() != '\n');
            if (get_digit != 1 || get_ch != '\n')
                {printf("\n\n잘못된 입력입니다. 숫자만 입력하세요 !\n");
                while(getchar() != '\n');   // 엔터입력하게
                continue;
            }
            else break;
        }

        json_t *req = json_object();
        json_object_set_new(req, "email", json_string(current_email));
        json_object_set_new(req, "limitBytes", json_integer(limit_mb * 1024 * 1024));
        send_json_data(FILE_SIZE_ALT, req); // 프로토콜 305 전송

        Header res_head;
        recv(global_sock, &res_head, sizeof(res_head), MSG_WAITALL);
        char* res_buf = (char*)malloc(res_head.length + 1);
        recv(global_sock, res_buf, res_head.length, MSG_WAITALL);
        free(res_buf);

        printf("\n[설정 완료] %ld MB로 변경되었습니다.\n", limit_mb);
        enter();
        return;
    }
}

// 파일 설정 - 다운로드 위치 설정
void file_down_location() {
    char new_path[512] = {0};
    char start_path[512];
    snprintf(start_path, sizeof(start_path), "%s", getenv("HOME"));

    if (select_local_dir_dialog(new_path, sizeof(new_path), start_path)) {
        json_t *req = json_object();
        json_object_set_new(req, "email", json_string(current_email));
        json_object_set_new(req, "downPath", json_string(new_path));
        send_json_data(DOWN_PATH_ALT, req); 

        Header res_head;
        recv(global_sock, &res_head, sizeof(res_head), MSG_WAITALL);
        char* res_buf = (char*)malloc(res_head.length + 1);
        recv(global_sock, res_buf, res_head.length, MSG_WAITALL);
        free(res_buf);

        printf("\n[설정 완료] 다운로드 위치: %s\n", new_path);
        enter();
    }
    else { 
        printf("\n[취소] 설정을 취소했습니다.");
        enter();
    }
}

// 파일 설정 - 폴더 관리
void fold_manage() {

    while(1) {
        system("clear");
        printf("=== [ 폴더 관리 ] === \n");
        printf("\n1) 폴더 생성 \n2) 폴더 삭제 \n0) 뒤로 가기\n");
        int sub = get_choice();
                        
        char selected_parent[512] = {0};
        char folder_name[256] = {0};

        // 뒤로가기
        if(sub == 0) {
            return;
        }

        else if(sub == -1) {
            printf("\n잘못된 입력입니다. 숫자만 입력하세요 !\n");
            enter();
            continue;
        }

        else if (sub == 1) { // [새 폴더 생성]

            // 1. 어느 폴더 아래에 만들지 목록에서 선택
            if (select_server_folder_dialog(selected_parent, sizeof(selected_parent))) {
                // 2. 생성할 폴더 이름 입력
                char input_msg[1024];
                snprintf(input_msg, sizeof(input_msg), "선택된 위치: %s\n생성할 새 폴더명을 입력하세요:", selected_parent);
                
                if (input_dialog("새 폴더 생성", input_msg, folder_name, sizeof(folder_name))) {
                    json_t *req = json_object();
                    json_object_set_new(req, "email", json_string(current_email));
                    json_object_set_new(req, "targetFolder", json_string(selected_parent)); 
                    json_object_set_new(req, "newFoldName", json_string(folder_name));

                    send_json_data(CREATE_FOLD, req);
                    
                    // 응답 처리 (이하 동일)
                    Header res_head;
                    recv(global_sock, &res_head, sizeof(res_head), MSG_WAITALL);
                    char* res_buf = (char*)malloc(res_head.length + 1);
                    recv(global_sock, res_buf, res_head.length, MSG_WAITALL);
                    res_buf[res_head.length] = '\0';
                    json_t* res_json = json_loads(res_buf, 0, NULL);
                    if (strcmp(json_string_value(json_object_get(res_json, "status")), "SUCCESS") == 0) {
                        printf("\n[성공] '%s' 폴더 내에 '%s' 폴더가 생성되었습니다.\n", selected_parent, folder_name);
                    } else {
                        printf("\n[실패] 폴더 생성에 실패했습니다.\n");
                    }
                    free(res_buf); json_decref(res_json);
                    enter();
                    return;
                }
            }
        } 

        else if (sub == 2) { // [폴더 삭제]
            // 1. 삭제할 폴더를 목록에서 바로 선택
            if (select_server_folder_dialog(selected_parent, sizeof(selected_parent))) {
                if (strcmp(selected_parent, "/") == 0) {
                    printf("\n[거부] 최상위 루트 폴더는 삭제할 수 없습니다.\n");
                    enter();
                } else {
                    char confirm_msg[1024];
                    snprintf(confirm_msg, sizeof(confirm_msg), "정말 '%s' 폴더를 삭제하시겠습니까?\n(단, 폴더가 비어있어야 삭제 가능합니다.)", selected_parent);
                    
                    if (confirm_dialog("폴더 삭제 확인", confirm_msg)) {
                        json_t *req = json_object();
                        json_object_set_new(req, "email", json_string(current_email));
                        json_object_set_new(req, "targetFolder", json_string(selected_parent));

                        send_json_data(DELETE_FOLD, req);

                        Header res_head;
                        recv(global_sock, &res_head, sizeof(res_head), MSG_WAITALL);
                        char* res_buf = (char*)malloc(res_head.length + 1);
                        recv(global_sock, res_buf, res_head.length, MSG_WAITALL);
                        res_buf[res_head.length] = '\0';  
                        json_t* res_json = json_loads(res_buf, 0, NULL);
                        const char* st = json_string_value(json_object_get(res_json, "status"));
                        
                        if (strcmp(st, "SUCCESS") == 0) {
                            printf("\n[성공] 폴더가 삭제되었습니다.\n");
                        } else if (strcmp(st, "NOT_EMPTY") == 0) {
                            printf("\n[거부] 폴더 내부에 파일이 존재하여 삭제할 수 없습니다!\n");
                        } else {
                            printf("\n[실패] 폴더 삭제 중 오류가 발생했습니다.\n");
                        }
                        free(res_buf); json_decref(res_json);
                        enter();
                        return;
                    }
                }
            }
        }
        else 
        {
            printf("\n0 ~ 2번 중에 선택해주세요!\n");
            enter();
            continue;
        }                
    }
}