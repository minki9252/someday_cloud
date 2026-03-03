// 핸들러 함수 모음
// 기존 파일의 거의 모든 함수는 여기에

#include "handlers.hpp"
#include "email_sender.hpp"
#include <iostream>
#include <thread>
#include <sys/stat.h>   // mkdir 함수 사용을 위해 추가
#include <sys/types.h>
#include <cstdlib>  // getenv() 사용을 위해 필요
#include <unistd.h> // access() 함수 사용을 위해 필요


namespace fs = std::filesystem;

// [1] 실제 객체 생성 및 초기화
map<string, string> auth_storage;
UserDAO db;
MessageDAO msgDb(db.getConn()); 
BlackListDAO blackDB(db.getConn());

map<int, FileSession> file_sessions;
string BASE_STORAGE_DIR = "";

// [2] 유틸리티 함수 구현
// 메시지 목록 가져올 때 미리보기 20바이트를 위한 함수(잘린 글자 제외시키기)
string safe_substr_bytes(string str, size_t max_bytes) {
    if (str.length() <= max_bytes) return str;
    size_t end = max_bytes;
    while (end > 0 && (unsigned char)(str[end]) >= 0x80 && (unsigned char)(str[end]) <= 0xBF) {
        end--;
    }
    unsigned char first_byte = (unsigned char)str[end];
    size_t char_len = 1;
    if (first_byte >= 0xF0) char_len = 4;
    else if (first_byte >= 0xE0) char_len = 3;
    else if (first_byte >= 0xC0) char_len = 2;

    return (end + char_len > max_bytes) ? str.substr(0, end) : str.substr(0, end + char_len);
}



// [3] 핸들러 함수들 구현

// 유저 폴더 강제 삭제 함수
void deleteUserFolder(const string& email) {
    const char* home_dir = getenv("HOME");
    if (home_dir == NULL) return;

    string base_home = string(home_dir);
    string root_folder = "";

    // 1. 최상위 경로 탐색
    string path_eng = base_home + "/Desktop/someday_cloud/";
    string path_kor = base_home + "/바탕화면/someday_cloud/";

    if (access(path_eng.c_str(), F_OK) == 0) root_folder = path_eng;
    else if (access(path_kor.c_str(), F_OK) == 0) root_folder = path_kor;

    if (root_folder != "") {
        string target_path = root_folder + email;
        
        // 2. rm -rf 명령어로 폴더와 내부 파일 전체 삭제
        // 시스템 명령어를 사용해 비어있지 않은 디렉토리도 한 번에 지웁니다.
        string cmd = "rm -rf \"" + target_path + "\"";
        system(cmd.c_str());
        
        cout << "[CLEANUP] 유저 저장소 완전 파기: " << target_path << endl;
    }
}

// 차단여부 + 이메일 중복 검사 + 인증번호요청
void handleJoinAuth(int fd, const json& req) {
    string email = req["email"];
    // mode가 없으면 기본값 "SIGNUP"으로 설정
    string mode = req.value("mode", "SIGNUP"); 
    json res_body;

    // 1순위: 영구 차단된 계정인지 확인 (SIGNUP 모드 전용)
    if (mode == "SIGNUP" && db.isBlockedEmail(email)) {
        res_body["status"] = "BLOCKED"; // 클라이언트가 멈추지 않게 신호를 보냄
        cout << "[JOIN_AUTH] " << email << " -> 차단된 계정 가입 시도 거부" << endl;
    }

    // 2순위: 회원가입 모드인데 이미 이메일이 있는 경우 (중복)
    else if (mode == "SIGNUP" && db.isEmailExists(email)) {
        res_body["status"] = "DUPLICATED";
        cout << "[JOIN_AUTH] " << email << " -> 중복됨 (SIGNUP)" << endl;
    }

    // 3순위: 재설정 모드인데 이메일이 없는 경우
    else if (mode == "RESET" && !db.isEmailExists(email)) {
        res_body["status"] = "NOT_FOUND";
        cout << "[JOIN_AUTH] " << email << " -> 존재하지 않음 (RESET)" << endl;
    }

    // 4순위: 모든 검증 통과 시 메일 발송 로직 수행
    else {
        thread([fd, email, mode]() {
            srand(time(NULL));
            string code = to_string(rand() % 900000 + 100000);
            
            bool success = sendGmail(email, code);
            json async_res;
            
            if (success) {
                auth_storage[email] = code;
                async_res["status"] = "SUCCESS";
                cout << "[JOIN_AUTH] " << email << " 인증번호 발송 성공 (" << mode << ")" << endl;
            } else {
                async_res["status"] = "MAIL_ERROR";
                cout << "[JOIN_AUTH] 메일 발송 실패" << endl;
            }

            string out = async_res.dump();
            Header head = {EMAIL_AUTHCODE_RES, (int)out.length()};
            send(fd, &head, sizeof(head), 0);
            send(fd, out.c_str(), head.length, 0);
        }).detach();
        return;
    }

    // 에러 발생 시 즉시 응답 전송
    string out = res_body.dump();
    Header head = {EMAIL_AUTHCODE_RES, (int)out.length()};
    send(fd, &head, sizeof(head), 0);
    send(fd, out.c_str(), head.length, 0);
}

// 이메일 인증번호 맞는지 확인 함수
void handleVerifyCode(int fd, const json& req) {
    string email = req["email"];
    string input_code = req["code"];
    
    json res;
    // 저장된 번호와 사용자가 입력한 번호 비교
    if (auth_storage.count(email) && auth_storage[email] == input_code) {
        res["status"] = "SUCCESS";
        // 인증 성공 후 보안을 위해 해당 이메일의 인증번호는 삭제하는 게 좋습니다.
        auth_storage.erase(email); 
    } else {
        res["status"] = "FAIL";
    }

    string out = res.dump();
    Header head = {VERIFY_CODE_RES, (int)out.length()};
    send(fd, &head, sizeof(head), 0);
    send(fd, out.c_str(), head.length, 0);
}

// 저장소 경로를 보장하는 함수
void ensure_storage_path() {
    // 이미 경로가 설정되어 있다면 다시 수행하지 않음
    if (!BASE_STORAGE_DIR.empty()) return;

    const char* home_dir = getenv("HOME");
    if (home_dir == NULL) {
        cerr << "[STORAGE ERROR] 홈 디렉토리 환경변수를 읽을 수 없습니다." << endl;
        return;
    }

    string base_home = string(home_dir);
    string path_eng = base_home + "/Desktop/someday_cloud";
    string path_kor = base_home + "/바탕화면/someday_cloud";
    string root_folder = "";

    // 1. 이미 존재하는 someday_cloud 폴더 찾기
    if (access(path_eng.c_str(), F_OK) == 0) {
        root_folder = path_eng;
    } else if (access(path_kor.c_str(), F_OK) == 0) {
        root_folder = path_kor;
    } else {
        // 2. 폴더가 없으면 새로 생성 시도
        string desktop_eng = base_home + "/Desktop";
        string desktop_kor = base_home + "/바탕화면";
        string target_desktop = "";

        if (access(desktop_eng.c_str(), F_OK) == 0) target_desktop = desktop_eng;
        else if (access(desktop_kor.c_str(), F_OK) == 0) target_desktop = desktop_kor;

        if (target_desktop != "") {
            root_folder = target_desktop + "/someday_cloud";
            if (mkdir(root_folder.c_str(), 0755) != 0 && errno != EEXIST) {
                perror("[STORAGE ERROR] 최상위 저장소 생성 실패");
                return;
            }
        }
    }

    // 최종 결정된 경로를 전역 변수에 저장
    if (root_folder != "") {
        BASE_STORAGE_DIR = root_folder;
        cout << "[STORAGE] 저장소 경로가 설정되었습니다: " << BASE_STORAGE_DIR << endl;
    }
}

// 회원가입 함수
void handleSignUp(int fd, const json& req) {
    // 1. 저장소 주소(BASE_STORAGE_DIR)가 있는지 먼저 확인하고 설정해
    ensure_storage_path();

    string email = req["email"];
    string pw = req["pw"];
    string name = req["name"];

    // 2. DB에 사용자 정보 저장 시도
    bool res = db.signUp(email, pw, name);
    
    // 3. DB 저장이 성공했다면, 물리적인 유저 폴더를 생성해
    if (res) {
        // 만약 주소(BASE_STORAGE_DIR)를 못 찾았다면 실패로 간주해
        if (BASE_STORAGE_DIR.empty()) {
            res = false;
        } else {
            // 유저 전용 폴더 경로 조립 (예: .../someday_cloud/jina@naver.com)
            string user_folder = BASE_STORAGE_DIR + "/" + email;
            
            // 폴더가 없을 때만 생성 시도
            if (access(user_folder.c_str(), F_OK) != 0) {
                if (mkdir(user_folder.c_str(), 0755) != 0) {
                    perror("[STORAGE ERROR] 유저 전용 폴더 생성 실패");
                    res = false; // 폴더 생성 실패 시 최종 결과를 실패(false)로 변경
                } else {
                    cout << "[STORAGE] 유저 전용 폴더 생성 완료: " << user_folder << endl;
                }
            }
        }
    }

    // 4. [중요] 만약 위 과정 중 어디서든 실패(res == false)했다면 DB 데이터 롤백!
    if (!res) {
        db.deleteAccount(email); //
        cout << "[SIGNUP CANCELLED] 저장소 문제로 가입이 취소되었습니다." << endl;
    }

    // 5. 결과 응답 전송 (protocol.h의 SIGNUP_RES 사용)
    json res_body;
    // 클라이언트가 SUCCESS를 대문자로 기다리니까 맞춰주자!
    res_body["status"] = res ? "SUCCESS" : "FAIL"; 
    
    string out = res_body.dump();
    Header head = {SIGNUP_RES, (int)out.length()}; //
    
    send(fd, &head, sizeof(head), 0);
    send(fd, out.c_str(), out.length(), 0);
}

// 로그인 함수
void handleLogin(int fd, const json& req) {

    ensure_storage_path(); // 로그인 유저를 위해 경로 설정

    string email = req["email"];
    string pw = req["pw"];
    
    // 이전에 만든 로그인 처리 로직 호출
    LoginResult result = db.loginProcess(email, pw);
    
    json res_body;
    res_body["status"] = result.status;

    if (result.status == "SUCCESS") {
        res_body["name"] = result.name;
        // 로그인 성공 시 발신 전용 메일(nickmail) 정보도 추가
        res_body["nickmail"] = db.getNickmail(email);
        res_body["start_msg"] = db.getStartingMsg(email);
        res_body["end_msg"] = db.getEndingMsg(email);
        res_body["class"] = db.getClass(email);
        // [로그] 성공 시 이전처럼 로그 출력
        cout << "[LOGIN] " << email << " -> 성공 (" << result.name << "님)" << endl;
    } 
    else if (result.status == "LOCKED") {
        res_body["remaining"] = 0;
        // [로그] 기회 소진으로 잠긴 상태 출력
        cout << "[LOGIN] " << email << " -> " << ANSI_COLOR_RED << "잠김 (비밀번호 재설정 필요)" << ANSI_RESET << endl;
    } 
    // else if (result.status == "FAIL") {
    //     res_body["remaining"] = result.remaining;
    //     // [로그] 실패 시 남은 기회와 함께 출력
    //     cout << "[LOGIN] " << email << " -> 실패 (남은 기회: " << result.remaining << "/5)" << endl;
    // }
    else if (result.status == "NOT_FOUND") {
        cout << "[LOGIN] " << email << " -> 존재하지 않는 이메일" << endl;
    }

    string out = res_body.dump();
    Header head = {LOGIN_RES, (int)out.length()};
    send(fd, &head, sizeof(head), 0);
    send(fd, out.c_str(), head.length, 0);
}

// 관리자 기능 1. 강제 탈퇴
void handleAdminKick(int fd, const json& req) {
    string target_email = req["email"];
    json res;

    // 1. 유저 존재 여부 확인
    if (!db.isEmailExists(target_email)) {
        res["status"] = "not_found";
    } else {
        // 2. 존재한다면 강제 탈퇴 및 차단 로직 수행
        if (db.kickUserByAdmin(target_email)) {

            deleteUserFolder(target_email); // 물리적 저장소 폴더 삭제
            res["status"] = "success";
            cout << "[ADMIN KICK] " << target_email << " 계정이 관리자에 의해 영구 차단됨." << endl;
        } else {
            res["status"] = "fail";
        }
    }

    string out = res.dump();
    Header head = {KICKED_BY_ADMIN_RES, (int)out.length()};
    send(fd, &head, sizeof(head), 0);
    send(fd, out.c_str(), head.length, 0);
}

// 관리자 기능 2. 전체를 대상으로 메시지 보내기
void handleBroadcast(int fd, const json& req) {
    string content = req["content"];
    // 관리자 닉메일은 서버 코드에 하드코딩된 값을 사용하여 보안 강화
    string admin_sender = ADMIN_NICKMAIL;

    // DB 매니저를 통해 단체 발송 실행
    int count = msgDb.broadcastMessage(admin_sender, content);

    json res;
    if (count >= 0) {
        res["status"] = "SUCCESS";
        res["count"] = count;
        cout << "[BROADCAST] 관리자가 전체 유저(" << count << "명)에게 공지 발송" << endl;
    } else {
        res["status"] = "FAIL";
    }

    string out = res.dump();
    Header head = {BROADCAST_MSG_RES, (int)out.length()};
    send(fd, &head, sizeof(head), 0);
    send(fd, out.c_str(), head.length, 0);
}

//  파일 업로드 함수 (추후 구현)
void handleFileUpload(int fd, const json& req) {
    cout << "[FILE] 파일 업로드 로직 실행 예정" << endl;
}

// 수신자 존재 확인 함수
void handleSearchUser(int fd, const json& req) {
    string email = req["email"];
    json res;
    res["status"] = db.isEmailExists(email) ? "SUCCESS" : "FAIL";

    string out = res.dump();
    Header head = {SEARCH_USER_RES, (int)out.length()};
    send(fd, &head, sizeof(head), 0);
    send(fd, out.c_str(), head.length, 0);
}

// 메시지 전송(저장) 함수
void handleSendMessage(int fd, const json& req) {
    string receiver = req["receiver"];  // 받는 사람 실제 이메일
    string sender_nick = req["sender"]; // 보내는 사람의 현재 별칭 (nickmail)
    string content = req["content"];    // 메시지 내용

    // 1. DAO를 통해 차단 여부 확인
    if (blackDB.isBlocked(receiver, sender_nick)) {
        // 차단된 경우: DB에 저장하지 않고 성공한 척 응답만 보냄 (Quiet Block)
        cout << "[차단 알림] " << sender_nick << " -> " << receiver << " (수신 거부되어 저장 생략)" << endl;
        
        json res_body;
        res_body["status"] = "SUCCESS"; 
        string out = res_body.dump();
        Header head = {SEND_MESSAGE_RES, (int)out.length()};
        send(fd, &head, sizeof(head), 0);
        send(fd, out.c_str(), head.length, 0);
        return; // 여기서 함수 종료! (저장 로직으로 내려가지 않음)
    }

    // 2. 차단되지 않은 경우: 정상적으로 DB 저장
    bool success = msgDb.insertMessage(receiver, sender_nick, content);
    
    json res_body;
    res_body["status"] = success ? "SUCCESS" : "FAIL";
    
    string out = res_body.dump();
    Header head = {SEND_MESSAGE_RES, (int)out.length()};
    send(fd, &head, sizeof(head), 0);
    send(fd, out.c_str(), head.length, 0);

    if(success) cout << "[MESSAGE] " << sender_nick << " -> " << receiver << " 전송 완료" << endl;
}

// 메시지 목록 불러오기 함수 (20개 페이징)
void handleMessageList(int fd, const json& req) {
    string email = req["email"];
    int page = req.value("page", 1);
    int offset = (page - 1) * 20;

    json res;
    json list = json::array();

    char q[1024];
    sprintf(q, "SELECT message_num, sender_nickmail, LEFT(message_context, 50), is_read, received_at, "
                "COUNT(*) OVER() AS total_count "  // 쿼리문 추가
               "FROM message_storage WHERE email='%s' ORDER BY received_at DESC LIMIT 20 OFFSET %d", 
               email.c_str(), offset);
    
    mysql_query(db.getConn(), q); 
    MYSQL_RES *result = mysql_store_result(db.getConn());
    int total_count =0; // 변수 추가
    while (MYSQL_ROW row = mysql_fetch_row(result)) {
        json item;
        item["num"] = row[0];
        item["sender"] = row[1];
        
        // 여기서 안전하게 20바이트 자르기 적용
        string original_msg = row[2] ? row[2] : "";
        item["snippet"] = safe_substr_bytes(original_msg, 20);         
        item["is_read"] = atoi(row[3]);
        item["date"] = row[4];
        total_count = atoi(row[5]); // 추가
        list.push_back(item);
    }
    mysql_free_result(result);

    res["status"] = "SUCCESS";
    res["list"] = list;
    res["total_count"] = total_count; // 추가

    string out = res.dump();
    Header head = {MESSAGE_LIST_RES, (int)out.length()};
    send(fd, &head, sizeof(head), 0);
    send(fd, out.c_str(), head.length, 0);
}

// 선택 메시지 열기 (상세 보기 + 읽음 표시 업데이트)
void handleMessageRead(int fd, const json& req) {
    int m_num = req["num"];
    char q[512];
    
    // 1. 필요한 모든 정보(보낸이, 받는이, 내용, 날짜)를 한 번에 조회
    snprintf(q, sizeof(q), 
        "SELECT sender_nickmail, message_context, received_at FROM message_storage WHERE message_num=%d", 
        m_num);
    
    if (mysql_query(db.getConn(), q)) {
        return; 
    }
    
    MYSQL_RES *res_set = mysql_store_result(db.getConn());
    json res;
    
    if (res_set && mysql_num_rows(res_set) > 0) {
        MYSQL_ROW row = mysql_fetch_row(res_set);
        
        // JSON 객체에 데이터 담기
        res["sender"] = row[0] ? row[0] : "Unknown";
        res["content"] = row[1] ? row[1] : "";
        res["date"] = row[2] ? row[2] : "";

        // 2. 읽음 표시(is_read=1)와 새 메시지 알림 해제(is_new=0) 처리
        char u[256];
        snprintf(u, sizeof(u), "UPDATE message_storage SET is_read=1, is_new=0 WHERE message_num=%d", m_num);
        mysql_query(db.getConn(), u);
    }
    mysql_free_result(res_set);

    string out = res.dump();
    Header head = {MESSAGE_READ_RES, (int)out.length()};
    send(fd, &head, sizeof(head), 0);
    send(fd, out.c_str(), head.length, 0);
}

// 선택 메시지 삭제 함수
void handleMessageDelete(int fd, const json& req) {
    int m_num = req["num"];
    char q[256];
    sprintf(q, "DELETE FROM message_storage WHERE message_num=%d", m_num);
    bool success = (mysql_query(db.getConn(), q) == 0);

    json res;
    res["status"] = success ? "SUCCESS" : "FAIL";
    string out = res.dump();
    Header head = {MESSAGE_DELETE_RES, (int)out.length()};
    send(fd, &head, sizeof(head), 0);
    send(fd, out.c_str(), head.length, 0);
}

// 실시간 메시지 처리
void handlePollingCheck(int fd, const json& req) {
    if (!req.contains("email")) return; // 방어 코드 추가

    string email = req["email"];
    json res;

    // 1순위: 유저 존재 여부 확인
    if (!db.isEmailExists(email)) {
        // 진짜 차단된 계정일 때만 KICKED 응답
        if (db.isBlockedEmail(email)) {
            res["status"] = "KICKED";
        } else {
            res["status"] = "DELETED"; // 자진 탈퇴 등 일반 소멸 상태
        }
        string out = res.dump();
        Header head = {POLLING_CHECK_RES, (int)out.length()};
        send(fd, &head, sizeof(head), 0);
        send(fd, out.c_str(), head.length, 0);
        return; 
    }

    // 2순위: 존재할 때만 메시지 카운트 조회
    int unread_count = msgDb.getUnreadCount(email);
    res["status"] = "SUCCESS";
    res["unread"] = unread_count;

    string out = res.dump();
    Header head = {POLLING_CHECK_RES, (int)out.length()};
    
    // 헤더 전송
    send(fd, &head, sizeof(head), 0);
    // 바디 전송 (head.length 뒤의 () 제거됨)
    send(fd, out.c_str(), head.length, 0);
    
    cout << "[Polling Response] " << email << "에게 안읽은 메시지 " << unread_count << "개 응답함" << endl;
}

// 팝업 확인 버튼 클릭 시 호출
void handlePollingClear(int fd, const json& req) {
    string email = req["email"];
    char q[512];
    // 현재 시점까지의 모든 신규 알림 상태를 해제
    snprintf(q, sizeof(q), "UPDATE message_storage SET is_new = 0 WHERE email='%s' AND is_new = 1", email.c_str());
    mysql_query(db.getConn(), q);
    cout << "[Polling] " << email << " 팝업 확인 완료 (is_new -> 0)" << endl;
}

// 메시지 메뉴 진입 시 '읽지 않은 메시지 있음' 멘트용
void handleUnreadStatus(int fd, const json& req) {
    string email = req["email"];
    char q[512];
    snprintf(q, sizeof(q), "SELECT COUNT(*) FROM message_storage WHERE email='%s' AND is_read = 0", email.c_str());
    
    int count = 0;
    if (mysql_query(db.getConn(), q) == 0) {
        MYSQL_RES *res = mysql_store_result(db.getConn());
        if (res) {
            MYSQL_ROW row = mysql_fetch_row(res);
            if (row) count = atoi(row[0]);
            mysql_free_result(res);
        }
    }

    json res_json;
    res_json["unread_exists"] = (count > 0);
    string out = res_json.dump();
    Header head = {UNREAD_STATUS_RES, (int)out.length()};
    send(fd, &head, sizeof(head), 0);
    send(fd, out.c_str(), head.length, 0);
}

// 이름 변경(개인설정메뉴 - 개인정보 변경(이름 변경))
void handleNameAlt(int fd, const json& req) {
    string email = req["email"];
    string new_name = req["name"];
    
    // DB 업데이트 실행
    bool success = db.updateName(email, new_name);

    json res_body;
    res_body["status"] = success ? "SUCCESS" : "FAIL";
    
    string out = res_body.dump();
    Header head = {NAME_ALT_RES, (int)out.length()}; //
    send(fd, &head, sizeof(head), 0);
    send(fd, out.c_str(), head.length, 0);
    
    if(success) cout << "[UPDATE] " << email << " -> 이름 변경 성공 (" << new_name << ")" << endl;
}

// 비밀번호 변경 시 기존 비밀번호 맞는지 확인
void handleVerifyPW(int fd, const json& req) {
    bool match = db.verifyPassword(req["email"], req["pw"]);
    json res;
    res["status"] = match ? "SUCCESS" : "FAIL";
    
    string out = res.dump();
    Header head = {VERIFY_PW_RES, (int)out.length()};
    send(fd, &head, sizeof(head), 0);
    send(fd, out.c_str(), head.length, 0);
}

// 비밀번호 변경(개인설정메뉴 - 개인정보 변경(비밀번호 변경))
void handlePWAlt(int fd, const json& req) {
    bool success = db.updatePassword(req["email"], req["pw"]);
    json res;
    res["status"] = success ? "SUCCESS" : "FAIL";
    
    string out = res.dump();
    Header head = {PW_ALT_RES, (int)out.length()};
    send(fd, &head, sizeof(head), 0);
    send(fd, out.c_str(), head.length, 0);
    if(success) cout << "[UPDATE] " << req["email"] << " 비밀번호 변경 완료" << endl;
}

// // 요금제 정보 조회 
// void handleServiceCheck(int fd, const json& req) {
//     string email = req["email"];
//     char q[512];
//     sprintf(q, "SELECT class FROM users WHERE email='%s'", email.c_str()); //
    
//     mysql_query(db.getConn(), q);
//     MYSQL_RES *res_set = mysql_store_result(db.getConn());
//     string current_class = "FREE"; 
    
//     if (res_set && mysql_num_rows(res_set) > 0) {
//         MYSQL_ROW row = mysql_fetch_row(res_set);
//         current_class = row[0] ? row[0] : "FREE";
//     }
//     mysql_free_result(res_set);

//     json res;
//     res["current_class"] = current_class;
//     string out = res.dump();
//     Header head = {SERVICE_CHECK_RES, (int)out.length()}; // 502 응답
//     send(fd, &head, sizeof(head), 0);
//     send(fd, out.c_str(), head.length, 0);
// }

// 요금제 업데이트 핸들러
void handleServiceAlt(int fd, const json& req) {
    string email = req["email"];
    string new_class = req["new_class"];
    
    char q[512];
    // users 테이블의 class 필드를 실제 등급명(STANDARD 등)으로 업데이트
    sprintf(q, "UPDATE users SET class='%s' WHERE email='%s'", new_class.c_str(), email.c_str());
    
    bool success = (mysql_query(db.getConn(), q) == 0);
    
    if (!success) {
        cerr << "[DB ERROR] 요금제 변경 실패: " << mysql_error(db.getConn()) << endl;
    }
    
    json res;
    res["status"] = success ? "SUCCESS" : "FAIL";
    string out = res.dump();
    Header head = {SERVICE_ALT_RES, (int)out.length()}; // 504 응답
    send(fd, &head, sizeof(head), 0);
    send(fd, out.c_str(), head.length, 0);
    
    if(success) cout << "[UPDATE] " << email << " 님의 요금제가 " << new_class << " 로 변경됨" << endl;
}

// 기존의 보여지는 이메일 보여주기
void handleNickmailCheck(int fd, const json& req) {
    string nick = db.getNickmail(req["email"]);
    json res;
    res["nickmail"] = nick;
    string out = res.dump();
    Header head = {S_MAIL_CHECK_RES, (int)out.length()};
    send(fd, &head, sizeof(head), 0);
    send(fd, out.c_str(), head.length, 0);
}

// 보여지는 이메일 변경하기 (사칭 방지 로직 추가)
void handleNickmailAlt(int fd, const json& req) {
    string email = req["email"];
    string new_nick = req["new_nickmail"];
    json res;

    // [보안 강화] 관리자 전용 닉메일 사칭 방지 체크
    if (new_nick == ADMIN_NICKMAIL) {
        res["status"] = "FAIL"; 
        cout << "[SECURITY] " << email << " 님의 관리자 닉메일 사칭 시도 거부" << endl;
    } 
    else {
        // 관리자 닉메일이 아닐 때만 DB 업데이트 수행
        bool success = db.updateNickmail(email, new_nick);
        res["status"] = success ? "SUCCESS" : "FAIL";
        
        if(success) {
            cout << "[UPDATE] " << email << " 님의 발신칭호 변경: " << new_nick << endl;
        }
    }

    // 결과 전송
    string out = res.dump();
    Header head = {S_MAIL_ALT_RES, (int)out.length()};
    send(fd, &head, sizeof(head), 0);
    send(fd, out.c_str(), head.length, 0);
}

// 시작 메시지 수정
void handleSMessageAlt(int fd, const json& req) {
    bool success = db.updateStartingMsg(req["email"], req["msg"]);
    json res;
    res["status"] = success ? "SUCCESS" : "FAIL";
    string out = res.dump();
    Header head = {S_MESSAGE_ALT_RES, (int)out.length()};
    send(fd, &head, sizeof(head), 0);
    send(fd, out.c_str(), head.length, 0);
}

// 끝 메시지 수정
void handleEMessageAlt(int fd, const json& req) {
    bool success = db.updateEndingMsg(req["email"], req["msg"]);
    json res;
    res["status"] = success ? "SUCCESS" : "FAIL";
    string out = res.dump();
    Header head = {E_MESSAGE_ALT_RES, (int)out.length()};
    send(fd, &head, sizeof(head), 0);
    send(fd, out.c_str(), head.length, 0);
}

// 수신 거부 명단 조회
void handleBlackList(int fd, const json& req) {
    string email = req["email"]; // 나의 로그인 계정
    
    vector<BlackListInfo> list = blackDB.getList(email);

    json res;
    res["type"] = BLACK_LIST_RES; // 410
    res["list"] = json::array();

    for (const auto& info : list) {
        json item;
        item["list_num"] = info.list_num;
        item["target_nickmail"] = info.target_email; // nickmail임을 명시적으로 표현
        item["target_name"] = info.target_name;
        res["list"].push_back(item);
    }

    string s = res.dump();
    Header head = { BLACK_LIST_RES, (int)s.length() };
    send(fd, &head, sizeof(head), 0);
    send(fd, s.c_str(), s.length(), 0);
    
    cout << "[조회] 계정: " << email << " (수신 거부 목록 반환)" << endl;
}

// 수신 거부 명단 추가
void handleAddBlackList(int fd, const json& req) {
    // 1. 요청 데이터 추출
    // 클라이언트의 키값에 따라 유연하게 대응 (기본은 target_nickmail)
    string my_email = req["email"]; 
    string target_nick;
    
    if (req.contains("target_nickmail")) {
        target_nick = req["target_nickmail"];
    } else if (req.contains("target_email")) {
        target_nick = req["target_email"];
    }
    
    // DAO 내부 검증 순서: 본인(email/nickmail) -> 존재여부(user_setting) -> 중복여부(black_list)
    int result = blackDB.addTarget(my_email, target_nick);

    // 3. 응답 JSON 구성
    json res;
    res["type"] = ADD_BLACK_LIST_RES; // 412
    
    switch (result) {
        case 1:
            res["status"] = "success";
            break;
        case -1:
            res["status"] = "not_found"; // user_setting 테이블에 해당 nickmail 없음
            break;
        case -2:
            res["status"] = "duplicate"; // 이미 black_list 테이블에 존재함
            break;
        default:
            res["status"] = "fail";      // 기타 DB 연결 오류 등
            break;
    }

    // 4. 패킷 전송
    string s = res.dump();
    Header head = { ADD_BLACK_LIST_RES, (int)s.length() };
    
    if (send(fd, &head, sizeof(head), 0) == -1) {
        perror("send head error");
    }
    if (send(fd, s.c_str(), s.length(), 0) == -1) {
        perror("send body error");
    }

    // 5. 서버 콘솔 로그 (디버깅용)
    cout << "[BlackList ADD] 요청자: " << my_email 
         << " | 대상: " << target_nick 
         << " | 결과: " << res["status"] << endl;
}

// 수신 거부 명단 삭제
void handleSubBlackList(int fd, const json& req) {
    int list_num = req["list_num"]; // 화면 번호와 맵핑된 DB PK
    string my_email = req["email"];
    
    bool success = blackDB.removeTarget(list_num, my_email);

    json res;
    res["type"] = SUB_BLACK_LIST_RES; // 414
    res["status"] = success ? "success" : "fail";

    string s = res.dump();
    Header head = { SUB_BLACK_LIST_RES, (int)s.length() };
    send(fd, &head, sizeof(head), 0);
    send(fd, s.c_str(), s.length(), 0);

    cout << "[삭제] 계정: " << my_email << ", 리스트 PK: " << list_num << " 삭제 완료" << endl;
}

// 회원 탈퇴
void handleDeleteAccount(int fd, const json& req) {

    string email = req["email"];
    
    // 1. DB에서 계정 삭제
    bool result = db.deleteAccount(email);

    json res;
    res["type"] = DEL_ACCOUNT_RES;
    res["status"] = result ? "success" : "fail";

    if (result) {
        
        // 2. 물리적 저장소 폴더 삭제
        deleteUserFolder(email);
        cout << "[탈퇴] " << email << " 계정이 삭제되었습니다." << endl;
    } else {
        
        res["message"] = "계정을 찾을 수 없거나 삭제에 실패했습니다.";
        cout << "[오류] " << email << " 탈퇴 처리 중 문제 발생" << endl;
    }

    string s = res.dump();
    Header head = { DEL_ACCOUNT_RES, (int)s.length() };
    send(fd, &head, sizeof(head), 0);
    send(fd, s.c_str(), s.length(), 0);
}

// 클라이언트의 파일 업로드 메타데이터를 받아 용량 제한을 검사하고 수신 세션을 준비하는 함수
void handleFileUploadReq(int fd, const json& req) {
    FileSession& fs_sess = file_sessions[fd];
    if (fs_sess.fp) { fclose(fs_sess.fp); fs_sess.fp = nullptr; }

    string email = req["email"];
    string originalName = req["fileName"];
    long fileSize = req["fileSize"];
    string targetFolder = req["targetFolder"];

    // 상대 경로(..)를 이용해 서버의 상위 시스템 폴더를 해킹하려는 시도 차단
    if (targetFolder.find("..") != string::npos || originalName.find("..") != string::npos) {
        cout << "[보안 경고] 비정상적인 경로 접근 시도: " << email << endl;
        fs_sess.active = false;
        
        json res_body = {{"status", "FAIL"}, {"msg", "잘못된 경로 또는 파일명입니다. (상위 폴더 접근 불가)"}};
        string out = res_body.dump();
        Header head = {FILE_UPLOAD_REJ, (int)out.length()}; 
        send(fd, &head, sizeof(head), 0);
        send(fd, out.c_str(), head.length, 0);
        return; 
    }
    
    // 사용자가 개인 설정에서 변경한 '파일 1개당 최대 크기 제한' 초과 여부 확인
    long userLimit = 0;
    char q_limit[512];
    snprintf(q_limit, sizeof(q_limit), "SELECT max_file_size FROM user_setting WHERE email='%s'", email.c_str());
    if (mysql_query(db.getConn(), q_limit) == 0) {
        MYSQL_RES *res = mysql_store_result(db.getConn());
        if (res && mysql_num_rows(res) > 0) {
            MYSQL_ROW row = mysql_fetch_row(res);
            if (row[0]) userLimit = atol(row[0]);
        }
        if (res) mysql_free_result(res);
    }

    if (userLimit > 0 && fileSize > userLimit) {
        cout << "[거부] 파일 크기 제한 초과: " << email << " (요청: " << fileSize << " bytes)" << endl;
        fs_sess.active = false; 
        json res_body = {{"status", "FAIL"}, {"msg", "설정하신 개별 파일 크기 제한을 초과했습니다."}};
        string out = res_body.dump();
        Header head = {FILE_UPLOAD_REJ, (int)out.length()}; 
        send(fd, &head, sizeof(head), 0);
        send(fd, out.c_str(), head.length, 0);
        return; 
    }

    // 클라우드 전체 할당 용량을 넘지 않는지 서버 측에서 마지막으로 한 번 더 검사
    if (!db.checkCapacity(email, fileSize)) {
        cout << "[거부] 전체 용량 초과: " << email << endl;
        fs_sess.active = false; 
        json res_body = {{"status", "FAIL"}, {"msg", "클라우드 남은 용량이 부족합니다."}};
        string out = res_body.dump();
        Header head = {FILE_UPLOAD_REJ, (int)out.length()}; 
        send(fd, &head, sizeof(head), 0);
        send(fd, out.c_str(), head.length, 0);
        return; 
    }

    string baseDir = BASE_STORAGE_DIR;
    string userDir = baseDir + "/" + email + (targetFolder == "/" ? "" : targetFolder);
    
    // 클라이언트가 지정한 서버 측 폴더가 물리적으로 없으면 새로 생성함
    if (!fs::exists(userDir)) fs::create_directories(userDir);

    string fullPath = userDir + "/" + originalName;

    fs_sess.email = email; 
    fs_sess.fileName = originalName; 
    fs_sess.totalSize = fileSize; 
    fs_sess.receivedSize = 0; 
    fs_sess.active = true;
    fs_sess.fp = fopen(fullPath.c_str(), "wb");

    if (fs_sess.fp) {
        json res_body = {{"status", "SUCCESS"}, {"msg", "업로드 승인"}};
        string out = res_body.dump();
        Header head = {TRANSFER_RES, (int)out.length()}; 
        send(fd, &head, sizeof(head), 0);
        send(fd, out.c_str(), head.length, 0);
    }
    else { 
        fs_sess.active = false;
        json res_body = {{"status", "FAIL"}, {"msg", "서버 파일 생성 실패"}};
        string out = res_body.dump();
        Header head = {FILE_UPLOAD_REJ, (int)out.length()};
        send(fd, &head, sizeof(head), 0);
        send(fd, out.c_str(), head.length, 0);
        return;
    }
}

// epoll 이벤트에서 수신된 바이너리 조각들을 이어 붙여 실제 디스크에 쓰는 함수
// [handlers.cpp] handleFileData 수정
void handleFileData(int fd, int length) {
    FileSession& fs = file_sessions[fd];
    if (!fs.active || !fs.fp) { // 데이터 꼬이지 않게 버리는 처리 추가
        char* trash = new char[length];
        int total = 0;
        while (total < length) {
            int n = recv(fd, trash + total, length - total, 0);
            if (n <= 0) break;
            total += n;
        }
        delete[] trash;
        return;
    }

    char* buf = new char[length];
    int total_recv = 0;
    
    // 🌟 [핵심] 정해진 length를 다 채울 때까지 소켓에서 계속 읽어야 해!
    while (total_recv < length) {
        int n = recv(fd, buf + total_recv, length - total_recv, 0);
        if (n > 0) {
            total_recv += n;
        } else if (n == 0) {
            // 클라이언트가 연결을 끊어버린 경우
            break; 
        } else {
            // 에러 발생 시 (EAGAIN 등) 잠시 쉬었다가 재시도
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                usleep(100); 
                continue;
            }
            break;
        }
    }

    if (total_recv > 0) { 
        fwrite(buf, 1, total_recv, fs.fp); 
        fs.receivedSize += total_recv;
        
        // 🌟 대용량 파일은 100MB마다 디스크 버퍼를 강제로 비워줘야 해 (안정성)
        if (fs.receivedSize % (1024 * 1024 * 100) == 0) {
            fflush(fs.fp);
        }
    }

    // 🌟 파일 전체 수신 완료 체크
    if (fs.receivedSize >= fs.totalSize) { 
        fflush(fs.fp);
        fclose(fs.fp); 
        fs.fp = nullptr; 
        fs.active = false;

        string finalPath = BASE_STORAGE_DIR + "/" + fs.email + "/" + fs.fileName;
        db.registerFileInfo(fs.email, fs.fileName, finalPath, fs.totalSize);

        cout << "[완료] 파일 수신 및 DB 등록 완료! " << fs.fileName << endl << flush;

        // 클라이언트에게 "진짜 끝났다"고 응답 전송
        json res_final = {{"status", "SUCCESS"}};
        string out = res_final.dump();
        Header h = {COMPLETE_RES, (int)out.length()}; // 105번
        send(fd, &h, sizeof(h), 0);
        send(fd, out.c_str(), out.length(), 0);
    }
    
    delete[] buf;
}

// 클라이언트가 서버에 있는 자신의 디렉토리(폴더) 목록을 요청할 때 응답하는 함수
void handleDirListReq(int fd, const json& req) {
    string email = req["email"]; 
    
    // 🌟 1. 경로 조립 시 슬래시(/)를 확실하게 넣어줍니다.
    string userRootPath = BASE_STORAGE_DIR + "/" + email; 
    
    json dirList = json::array(); 
    dirList.push_back("/"); // 유저 기준의 최상위 폴더 표시

    // 🌟 2. 유저 전용 폴더가 존재하는지 확인
    if (fs::exists(userRootPath) && fs::is_directory(userRootPath)) {
        for (const auto& entry : fs::recursive_directory_iterator(userRootPath)) {
            if (entry.is_directory()) {
                // 전체 물리 경로에서 '유저 루트 경로' 길이를 잘라내어 상대 경로만 추출
                string relPath = entry.path().string().substr(userRootPath.length());
                
                // 윈도우 스타일(\) 경로 구분자를 리눅스 스타일(/)로 통일 (Zenity 호환성)
                std::replace(relPath.begin(), relPath.end(), '\\', '/');
                
                // 잘라낸 경로가 비어있지 않다면 리스트에 추가
                if (!relPath.empty()) {
                    dirList.push_back(relPath);
                }
            }
        }
    }

    // 🌟 3. 응답 JSON 구성 (status와 type을 모두 포함)
    json res;
    res["status"] = "SUCCESS";
    res["dirs"] = dirList;
    res["type"] = DIR_LIST_RES; // protocol.h에 정의된 매크로 사용

    string out = res.dump(); 
    // 🌟 4. 헤더 타입도 REQ_DIR_LIST_RES(112)로 맞춰야 클라이언트가 정상적으로 응답을 처리함
    Header h = { DIR_LIST_RES, (int)out.length() };
    
    send(fd, &h, sizeof(h), 0); 
    send(fd, out.c_str(), out.length(), 0);
}

// 클라이언트가 다운로드 팝업이나 중복 검사를 위해 서버의 파일 목록을 요청할 때 응답하는 함수
void handleFileListReq(int fd, const json& req) {
    string email = req["email"]; 
    string userRootPath = BASE_STORAGE_DIR + "/" + email;
    json fileList = json::array();
    if (fs::exists(userRootPath) && fs::is_directory(userRootPath)) {
        for (const auto& entry : fs::recursive_directory_iterator(userRootPath)) {
            if (entry.is_regular_file()) { 
                string relPath = entry.path().string().substr(userRootPath.length());
                std::replace(relPath.begin(), relPath.end(), '\\', '/');
                fileList.push_back(relPath);
            }
        }
    }
    json res = { {"status", "SUCCESS"}, {"files", fileList} };
    string out = res.dump(); Header h = {FILE_LIST_RES, (int)out.length()};
    send(fd, &h, sizeof(h), 0); send(fd, out.c_str(), h.length, 0);
}

// 클라이언트가 지정한 서버 파일을 읽어들여 바이너리 스트림으로 쪼개서 보내주는 다운로드 제공 함수
void handleFileDownloadReq(int fd, const json& req) {
    FileSession& fs_sess = file_sessions[fd];
    if (fs_sess.fp) { fclose(fs_sess.fp); fs_sess.fp = nullptr; }
   
    string email = req["email"];
    string targetFile = req["targetFile"];
    
    // 1. 보안 검사 (상위 폴더 접근 공격 차단)
    if (targetFile.find("..") != string::npos) {
        cout << "[보안 경고] 비정상적인 다운로드 경로 접근 시도: " << email << endl;
        json res = {{"status", "FAIL"}, {"msg", "보안 경고: 비정상적인 경로입니다."}}; 
        string out = res.dump();
        Header h = {TRANSFER_RES, (int)out.length()};
        send(fd, &h, sizeof(h), 0); 
        send(fd, out.c_str(), out.length(), 0);
        return;
    }

    // 2. 물리 경로 조립 (슬래시 규칙 적용!)
    string fullPath = BASE_STORAGE_DIR + "/" + email + targetFile;

    // 3. 파일 존재 여부 확인
    if (!fs::exists(fullPath) || !fs::is_regular_file(fullPath)) {
        cout << "[실패] 다운로드 불가 (파일 없음): " << fullPath << endl;
        json res = {{"status", "FAIL"}, {"msg", "파일을 찾을 수 없습니다."}}; 
        string out = res.dump();
        Header h = {TRANSFER_RES, (int)out.length()};
        send(fd, &h, sizeof(h), 0); 
        send(fd, out.c_str(), h.length, 0);
        return;
    }

    // 4. 사용자가 개인 설정에서 변경한 '파일 1개당 최대 크기 제한' 초과 여부 확인
    long fileSize = (long)fs::file_size(fullPath);
    long userLimit = 0;
    char q_limit[512];
    snprintf(q_limit, sizeof(q_limit), "SELECT max_file_size FROM user_setting WHERE email='%s'", email.c_str());
    if (mysql_query(db.getConn(), q_limit) == 0) {
        MYSQL_RES *res = mysql_store_result(db.getConn());
        if (res && mysql_num_rows(res) > 0) {
            MYSQL_ROW row = mysql_fetch_row(res);
            if (row[0]) userLimit = atol(row[0]);
        }
        if (res) mysql_free_result(res);
    }

    if (userLimit > 0 && fileSize > userLimit) {
        cout << "[거부] 파일 크기 제한 초과: " << email << " (요청: " << fileSize << " bytes)" << endl;
        fs_sess.active = false; 
        json res_body = {{"status", "FAIL"}, {"msg", "설정하신 개별 파일 크기 제한을 초과했습니다."}};
        string out = res_body.dump();
        Header head = {FILE_DOWNLOAD_REJ, (int)out.length()};
        send(fd, &head, sizeof(head), 0);
        send(fd, out.c_str(), head.length, 0);
        return; 
    }

    // 5. 파일 정보(메타데이터) 먼저 전송
    string fileName = fs::path(fullPath).filename().string();
    json res = {{"status", "SUCCESS"}, {"fileName", fileName}, {"fileSize", fileSize}};
    string out = res.dump(); 
    Header h = {TRANSFER_RES, (int)out.length()}; // 114번
    send(fd, &h, sizeof(h), 0); 
    send(fd, out.c_str(), out.length(), 0);

    // 🌟 1단계 핵심 포인트:
    // [!] epoll 환경에서 스레드를 분리하면 소켓 관리 권한이 꼬여서 Broken Pipe가 생길 수 있어.
    // 우선은 함수 내에서 직접(동기적으로) 보내서 로직이 맞는지부터 확인해보자!
    
    // FILE* fp = fopen(fullPath.c_str(), "rb");
    // if (fp) {
    //     char buf[4096]; 
    //     size_t bytes;
    //     long total_sent = 0;

    //     cout << "[시작] 다운로드 데이터 전송: " << fileName << endl;

    //     while ((bytes = fread(buf, 1, sizeof(buf), fp)) > 0) {
    //         Header data_head = {TYPE_FILE_DATA, (int)bytes}; // 1002번
            
    //         // 헤더와 데이터를 순차적으로 전송
    //         if (send(fd, &data_head, sizeof(data_head), 0) <= 0) break;
    //         if (send(fd, buf, bytes, 0) <= 0) break;

    //         total_sent += bytes;
    //         usleep(500); // 딜레이를 약간 줘서 클라이언트가 처리할 시간을 줌
    //     }
    //     fclose(fp);

    //     // 🌟 [중요] 전송 종료 신호 추가 (TYPE_FILE_END: 1003번)
    //     Header end_head = {TYPE_FILE_END, 0};
    //     send(fd, &end_head, sizeof(end_head), 0);

    //     cout << "[완료] 다운로드 전송 완료. (총 " << total_sent << " bytes)" << endl;
    // }
    string fullPathCopy = fullPath;
    thread([fd, fullPathCopy, fileName]() {
        FILE* fp = fopen(fullPathCopy.c_str(), "rb");
        if (fp) {
            char buf[65536];
            size_t bytes;
            long total_sent = 0;

            cout << "[시작] 다운로드 데이터 전송: " << fileName << endl;

            while ((bytes = fread(buf, 1, sizeof(buf), fp)) > 0) {
                Header data_head = {TYPE_FILE_DATA, (int)bytes};
                if (send(fd, &data_head, sizeof(data_head), 0) <= 0) break;
                if (send(fd, buf, bytes, 0) <= 0) break;
                total_sent += bytes;
                usleep(500);
            }
            fclose(fp);
            Header end_head = {TYPE_FILE_END, 0};
            send(fd, &end_head, sizeof(end_head), 0);
            cout << "[완료] 다운로드 전송 완료. (총 " << total_sent << " bytes)" << endl;
        }
    }).detach();
}

// 클라이언트가 요청한 특정 파일을 서버 디스크와 DB 테이블에서 영구 삭제하는 함수
void handleFileDeleteReq(int fd, const json& req) {
    string email = req["email"];
    string targetFile = req["targetFile"]; // 클라이언트가 보낸 이름 (예: "/memo.txt")
    string fullPath = BASE_STORAGE_DIR + "/" + email + targetFile;

    // 🌟 [1] DB 검색용 파일명 정제 (앞의 '/' 제거: "/a.txt" -> "a.txt")
    string dbFileName = targetFile;
    if (!dbFileName.empty() && dbFileName[0] == '/') {
        dbFileName = dbFileName.substr(1);
    }

    bool fileDeleted = false;
    bool dbDeleted = false;

    // 🌟 [2] 실제 물리 파일 삭제 (존재할 때만)
    if (fs::exists(fullPath)) {
        fs::remove(fullPath);
        fileDeleted = true;
    }

    // 🌟 [3] DB 정보 삭제 (변수 dbFileName 사용!!)
    dbDeleted = db.deleteFileInfo(email, dbFileName);

    // 🌟 [4] 서버 터미널 로그 출력 (무조건 찍히도록 if 밖으로 뺌)
    cout << "\n" << ANSI_COLOR_YELLOW << "[FILE DELETE PROCESS]" << ANSI_RESET << endl;
    cout << ">> User       : " << email << endl;
    cout << ">> Target     : " << dbFileName << endl;
    cout << ">> File System: " << (fileDeleted ? "DELETED" : "NOT FOUND") << endl;
    cout << ">> Database   : " << (dbDeleted ? "SUCCESS" : "FAIL") << endl;
    cout << "------------------------------------------" << endl << flush;

    // 🌟 [5] 클라이언트 응답 (DB까지 잘 지워졌을 때 성공으로 간주)
    json res;
    if (dbDeleted) {
        res["status"] = "SUCCESS";
    } else {
        res["status"] = "FAIL";
        res["msg"] = "DB 정보 삭제 실패";
    }

    string out = res.dump();
    Header h = {FILE_DELETE_RES, (int)out.length()};
    send(fd, &h, sizeof(h), 0);
    send(fd, out.c_str(), h.length, 0);
}

// DB를 조회하여 계정에 할당된 요금제 총용량과 현재 저장된 파일들의 총용량을 반환하는 함수
void handleCloudCheck(int fd, const json& req) {
    string email = req["email"];
    long totalStorage = 104857600; 
    long currentUsage = 0;
    char q[1024];

    snprintf(q, sizeof(q), "SELECT c.storage FROM users u JOIN cloud_class c ON u.class = c.class WHERE u.email='%s'", email.c_str());
    if (mysql_query(db.getConn(), q) == 0) {
        MYSQL_RES *res = mysql_store_result(db.getConn());
        if (res && mysql_num_rows(res) > 0) {
            MYSQL_ROW row = mysql_fetch_row(res);
            if (row[0]) totalStorage = atol(row[0]); 
        }
        if (res) mysql_free_result(res);
    }

    snprintf(q, sizeof(q), "SELECT SUM(file_size) FROM file_info WHERE email='%s'", email.c_str());
    if (mysql_query(db.getConn(), q) == 0) {
        MYSQL_RES *res = mysql_store_result(db.getConn());
        if (res && mysql_num_rows(res) > 0) {
            MYSQL_ROW row = mysql_fetch_row(res);
            if (row[0]) currentUsage = atol(row[0]); 
        }
        if (res) mysql_free_result(res);
    }

    json res = {{"status", "SUCCESS"}, {"total", totalStorage}, {"used", currentUsage}};
    string out = res.dump();
    Header h = {CLOUD_CHECK_RES, (int)out.length()};
    send(fd, &h, sizeof(h), 0);
    send(fd, out.c_str(), h.length, 0);
}

// 클라이언트가 개인 설정에서 변경한 파일 업로드 최대 크기 제한을 DB에 업데이트하는 함수
void handleFileSizeAlt(int fd, const json& req) {
    string email = req["email"];
    long limitBytes = req["limitBytes"];
    bool ok = db.updateUserSetting(email, "max_file_size", to_string(limitBytes), false);
    json res; res["status"] = ok ? "SUCCESS" : "FAIL";
    string out = res.dump();
    Header h = {FILE_SIZE_ALT_RES, (int)out.length()};
    send(fd, &h, sizeof(h), 0);
    send(fd, out.c_str(), h.length, 0);
}

// 클라이언트가 변경한 파일 다운로드 기본 위치를 DB에 업데이트하는 함수
void handleDownPathAlt(int fd, const json& req) {
    string email = req["email"];
    string downPath = req["downPath"];
    bool ok = db.updateUserSetting(email, "download_path", downPath, true);
    json res; res["status"] = ok ? "SUCCESS" : "FAIL";
    string out = res.dump();
    Header h = {DOWN_PATH_ALT_RES, (int)out.length()};
    send(fd, &h, sizeof(h), 0);
    send(fd, out.c_str(), h.length, 0);
}

// 사용자가 지정한 서버 경로 아래에 새로운 빈 디렉토리를 물리적으로 만들어주는 함수
void handleCreateFold(int fd, const json& req) {
    string email = req["email"];
    string targetFolder = req["targetFolder"]; // 클라이언트가 선택한 위치 (예: "/")
    string newFoldName = req["newFoldName"];

    // 유저의 전용 폴더 경로를 접두어로 붙임
    string user_root = BASE_STORAGE_DIR + "/" + email;
    
    // 실제 서버상의 물리 경로 조립
    string full_path = BASE_STORAGE_DIR + "/" + email + targetFolder;
    if (full_path.back()!= '/') full_path += "/";
    full_path += newFoldName;

    json res;
    res["type"] = CREATE_FOLD_RES;

    try {
        if (fs::create_directories(full_path)) { // fs는 std::filesystem
            res["status"] = "SUCCESS";
        } else {
            res["status"] = "FAIL";
        }
    } catch (const std::exception& e) {
        res["status"] = "FAIL";
    }

    string out = res.dump();
    Header h = {CREATE_FOLD_RES, (int)out.length()};
    send(fd, &h, sizeof(h), 0);
    send(fd, out.c_str(), h.length, 0);
}

// 지정한 서버 디렉토리가 안에 파일이 없는 빈 상태인지 확인하고 지워주는 함수
void handleDeleteFold(int fd, const json& req) {
    string email = req["email"];
    string targetFolder = req["targetFolder"];
    
    // 비정상적인 폴더명 입력으로 인한 상위 폴더 삭제 시도 방어
    if (targetFolder.find("..") != string::npos) {
        json res = {{"status", "FAIL"}};
        string out = res.dump(); Header h = {DELETE_FOLD_RES, (int)out.length()};
        send(fd, &h, sizeof(h), 0); send(fd, out.c_str(), h.length, 0);
        return;
    }
   
    string fullPath = BASE_STORAGE_DIR +"/"+ email + targetFolder;
    json res;
    
    // 디렉토리 안에 파일이나 하위 폴더가 남아있으면 삭제를 거부함
    if (fs::exists(fullPath) && fs::is_directory(fullPath)) {
        if (fs::is_empty(fullPath)) {
            fs::remove(fullPath);
            res["status"] = "SUCCESS";
        } else {
            res["status"] = "NOT_EMPTY"; 
        }
    } else {
        res["status"] = "FAIL";
    }

    string out = res.dump();
    Header h = {DELETE_FOLD_RES, (int)out.length()};
    send(fd, &h, sizeof(h), 0);
    send(fd, out.c_str(), h.length, 0);
}

// 클라이언트가 파일 다운로드를 위해 기존에 설정해둔 기본 경로를 가져오는 함수
void handleDownPathReq(int fd, const json& req) {
    string email = req["email"];
    string downPath = "Downloads";
    char q[512];
    
    snprintf(q, sizeof(q), "SELECT download_path FROM user_setting WHERE email='%s'", email.c_str());
    if (mysql_query(db.getConn(), q) == 0) {
        MYSQL_RES *res = mysql_store_result(db.getConn());
        if (res && mysql_num_rows(res) > 0) {
            MYSQL_ROW row = mysql_fetch_row(res);
            if (row[0]) downPath = row[0];
        }
        if (res) mysql_free_result(res);
    }

    json res_body = {{"status", "SUCCESS"}, {"downPath", downPath}};
    string out = res_body.dump();
    Header h = {DOWN_PATH_RES, (int)out.length()};
    send(fd, &h, sizeof(h), 0);
    send(fd, out.c_str(), h.length, 0);
}

// 클라이언트가 설정 메뉴에서 확인하기 위해 기존에 저장해둔 파일 크기 제한값을 조회하는 함수
void handleFileSizeReq(int fd, const json& req) {
    string email = req["email"];
    long limitBytes = 0;
    char q[512];
    
    snprintf(q, sizeof(q), "SELECT max_file_size FROM user_setting WHERE email='%s'", email.c_str());
    if (mysql_query(db.getConn(), q) == 0) {
        MYSQL_RES *res = mysql_store_result(db.getConn());
        if (res && mysql_num_rows(res) > 0) {
            MYSQL_ROW row = mysql_fetch_row(res);
            if (row[0]) limitBytes = atol(row[0]);
        }
        if (res) mysql_free_result(res);
    }

    json res_body = {{"status", "SUCCESS"}, {"limitBytes", limitBytes}};
    string out = res_body.dump();
    Header h = {FILE_SIZE_RES, (int)out.length()}; 
    send(fd, &h, sizeof(h), 0);
    send(fd, out.c_str(), h.length, 0);
}
