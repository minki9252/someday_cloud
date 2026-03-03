// DB에 직접적으로 연관되어있는 함수.
// DAO 내의 함수에 실제 내용에 해당

#include "db_manager.hpp"
#include "protocol.h"

// --- UserDAO 구현 ---
UserDAO::UserDAO() {
    conn = mysql_init(NULL);
    if (!mysql_real_connect(conn, "localhost", "WAN", "1234", "someday_cloud", 0, NULL, 0)) {
        cerr << "DB 연결 실패!" << endl;
    }
}

MYSQL* UserDAO::getConn() { return conn; }

// 이메일 중복 확인 함수
bool UserDAO::isEmailExists(string email) {
    char q[512];
    sprintf(q, "SELECT email FROM users WHERE email='%s'", email.c_str());
    mysql_query(conn, q);
    MYSQL_RES *res = mysql_store_result(conn);
    bool exists = (res && mysql_num_rows(res) > 0);
    if(res) mysql_free_result(res);
    return exists;
}

// 회원가입 시도 시 차단 여부 확인
bool UserDAO::isBlockedEmail(string email) {
    char q[512];
    // blocked_users 테이블에서 해당 이메일 조회
    sprintf(q, "SELECT blocked_email FROM blocked_users WHERE blocked_email='%s'", email.c_str());
    mysql_query(conn, q);
    MYSQL_RES *res = mysql_store_result(conn);
    bool blocked = (res && mysql_num_rows(res) > 0);
    if(res) mysql_free_result(res);
    return blocked;
}

// 회원가입 후 DB에 저장하기 (user_setting 초기화 포함)
bool UserDAO::signUp(string e, string p, string n) {
    // 1. 트랜잭션 시작 (둘 중 하나라도 실패하면 안 됨)
    mysql_autocommit(conn, 0); 

    char q1[1024];
    // users 테이블 저장 (ERD에 따라 class 기본값 'FREE' 가정)
    sprintf(q1, "INSERT INTO users (email, password, name, class) VALUES ('%.64s', '%.255s', '%.32s', 'STANDARD')", 
            e.c_str(), p.c_str(), n.c_str());
    
    if (mysql_query(conn, q1) != 0) {
        cerr << "[DB 에러] users 삽입 실패: " << mysql_error(conn) << endl;
        mysql_rollback(conn);
        mysql_autocommit(conn, 1);
        return false;
    }

    // [핵심 로직 추가] 관리자 계정 여부에 따른 초기 닉메일 설정
    string initial_nick = e; // 기본값은 본인 이메일
    if (e == ADMIN_EMAIL) {
        initial_nick = ADMIN_NICKMAIL; // 관리자 계정이면 'manager@...'로 설정
    }

    char q2[1024];
    // 2. user_setting 테이블 저장 (sender_nickmail의 기본값을 email로 설정)
    // download_path 등은 DB의 DEFAULT 값('Downloads')이 자동으로 들어감
    sprintf(q2, "INSERT INTO user_setting (email, sender_nickmail) VALUES ('%.64s', '%.64s')", 
            e.c_str(), initial_nick.c_str());

    if (mysql_query(conn, q2) != 0) {
        mysql_rollback(conn);
        mysql_autocommit(conn, 1);
        return false;
    }

    // 3. 모두 성공 시 확정
    mysql_commit(conn);
    mysql_autocommit(conn, 1);
    return true;
}

// 로그인하기
string UserDAO::loginCheckWithName(string e, string p) {
    char q[512];
    // 이메일과 해시된 비밀번호로 이름 조회
    sprintf(q, "SELECT name FROM users WHERE email='%s' AND password='%s'", e.c_str(), p.c_str());
    mysql_query(conn, q);
    MYSQL_RES *res = mysql_store_result(conn);
    
    string name = "";
    if (res && mysql_num_rows(res) > 0) {
        MYSQL_ROW row = mysql_fetch_row(res);
        name = row[0]; // 조회된 이름 저장
    }
    
    if(res) mysql_free_result(res);
    return name;
}

// 관리자 기능 1. 강제 탈퇴하기
bool UserDAO::kickUserByAdmin(string email) {
    mysql_autocommit(conn, 0); // 트랜잭션 시작

    // 1. users 테이블에서 삭제
    char q1[512];
    sprintf(q1, "DELETE FROM users WHERE email='%s'", email.c_str());
    if (mysql_query(conn, q1) != 0) {
        mysql_rollback(conn);
        mysql_autocommit(conn, 1);
        return false;
    }

    // 2. blocked_users 테이블에 차단 이메일 등록
    char q2[512];
    sprintf(q2, "INSERT INTO blocked_users (blocked_email) VALUES ('%s')", email.c_str());
    if (mysql_query(conn, q2) != 0) {
        mysql_rollback(conn);
        return false;
    }

    mysql_commit(conn); // 확정
    mysql_autocommit(conn, 1);
    return true;
}

// 이름 변경
bool UserDAO::updateName(string email, string new_name) {
    char q[512];
    sprintf(q, "UPDATE users SET name='%s' WHERE email='%s'", new_name.c_str(), email.c_str());
    return mysql_query(conn, q) == 0; //
}

// 비밀번호 일치 확인 (로그인 로직 재활용 가능)
bool UserDAO::verifyPassword(string email, string hashed_pw) {
    char q[512];
    sprintf(q, "SELECT email FROM users WHERE email='%s' AND password='%s'", email.c_str(), hashed_pw.c_str());
    mysql_query(conn, q);
    MYSQL_RES *res = mysql_store_result(conn);
    bool match = (res && mysql_num_rows(res) > 0);
    if(res) mysql_free_result(res);
    return match;
}

// 비밀번호 업데이트 시 pw_chance도 반드시 5로 초기화!
bool UserDAO::updatePassword(string email, string new_hashed_pw) {
    char q[512];
    // 비밀번호를 변경함과 동시에 pw_chance를 5로 되돌립니다.
    sprintf(q, "UPDATE users SET password='%s', pw_chance=5 WHERE email='%s'", 
            new_hashed_pw.c_str(), email.c_str());
    return mysql_query(conn, q) == 0;
}

LoginResult UserDAO::loginProcess(string email, string pw) {
    char q[512];
    // 1. 먼저 해당 유저의 pw_chance와 실제 비밀번호를 가져옴
    sprintf(q, "SELECT password, name, pw_chance FROM users WHERE email='%s'", email.c_str());
    mysql_query(conn, q);
    MYSQL_RES *res = mysql_store_result(conn);
    
    if (!res || mysql_num_rows(res) == 0) {
        if(res) mysql_free_result(res);
        return {"NOT_FOUND", "", 0};
    }

    MYSQL_ROW row = mysql_fetch_row(res);
    string db_pw = row[0];
    string name = row[1];
    int chance = atoi(row[2]);
    mysql_free_result(res);

    // 2. 이미 기회를 다 쓴 경우(이미 잠긴 계정인지 확인)
    if (chance <= 0) {
        return {"LOCKED", "", 0};
    }

    // 3. 비밀번호 비교
    if (db_pw == pw) {
        // 로그인 성공 -> 기회 5로 초기화
        sprintf(q, "UPDATE users SET pw_chance=5 WHERE email='%s'", email.c_str());
        mysql_query(conn, q);
        return {"SUCCESS", name, 5};
    } else {
        // 로그인 실패 -> 기회 1 감소
        int new_chance = chance - 1;
        sprintf(q, "UPDATE users SET pw_chance=%d WHERE email='%s'", new_chance, email.c_str());
        mysql_query(conn, q);
        return {"FAIL", "", new_chance};
    }
}

// 기존의 보여지는 이메일 출력을 위한 함수
string UserDAO::getNickmail(string email) {
    char q[512];
    sprintf(q, "SELECT sender_nickmail FROM user_setting WHERE email='%s'", email.c_str());
    mysql_query(conn, q);
    MYSQL_RES *res = mysql_store_result(conn);
    string nickmail = email; // 기본값은 계정 이메일
    if (res && mysql_num_rows(res) > 0) {
        MYSQL_ROW row = mysql_fetch_row(res);
        if(row[0]) nickmail = row[0];
    }
    if(res) mysql_free_result(res);
    return nickmail;
}

// 보여지는 이메일 변경하기
bool UserDAO::updateNickmail(string email, string new_nick) {
    char q[512];
    sprintf(q, "UPDATE user_setting SET sender_nickmail='%s' WHERE email='%s'", new_nick.c_str(), email.c_str());
    return mysql_query(conn, q) == 0;
}

// 시작 메시지 가져오기
string UserDAO::getStartingMsg(string email) {
    char q[512];
    sprintf(q, "SELECT starting_message FROM user_setting WHERE email='%s'", email.c_str());
    mysql_query(conn, q);
    MYSQL_RES *res = mysql_store_result(conn);
    string msg = "";
    if (res && mysql_num_rows(res) > 0) {
        MYSQL_ROW row = mysql_fetch_row(res);
        if(row[0]) msg = row[0];
    }
    if(res) mysql_free_result(res);
    return msg;
}

// 끝 메시지 가져오기 => 왜 굳이 따로가져옴?
string UserDAO::getEndingMsg(string email) {
    char q[512];
    sprintf(q, "SELECT ending_message FROM user_setting WHERE email='%s'", email.c_str());
    mysql_query(conn, q);
    MYSQL_RES *res = mysql_store_result(conn);
    string msg = "";
    if (res && mysql_num_rows(res) > 0) {
        MYSQL_ROW row = mysql_fetch_row(res);
        if(row[0]) msg = row[0];
    }
    if(res) mysql_free_result(res);
    return msg;
}

// 등급 가져오기
string UserDAO::getClass(string email) {
    char q[512];
    sprintf(q, "SELECT class FROM users WHERE email='%s'", email.c_str());
    mysql_query(conn, q);
    MYSQL_RES *res = mysql_store_result(conn);
    string msg = "";
    if (res && mysql_num_rows(res) > 0) {
        MYSQL_ROW row = mysql_fetch_row(res);
        if(row[0]) msg = row[0];
    }
    if(res) mysql_free_result(res);
    return msg;
}

// 시작 메시지 변경
bool UserDAO::updateStartingMsg(string email, string msg) {
    char q[1024]; // 메시지가 512바이트이므로 넉넉하게 잡음
    sprintf(q, "UPDATE user_setting SET starting_message='%s' WHERE email='%s'", msg.c_str(), email.c_str());
    return mysql_query(conn, q) == 0;
}

// 끝 메시지 변경
bool UserDAO::updateEndingMsg(string email, string msg) {
    char q[1024];
    sprintf(q, "UPDATE user_setting SET ending_message='%s' WHERE email='%s'", msg.c_str(), email.c_str());
    return mysql_query(conn, q) == 0;
}

// 회원 탈퇴
bool UserDAO::deleteAccount(const string& email) {
    string sql = "DELETE FROM users WHERE email = '" + email + "'";
    
    if (mysql_query(conn, sql.c_str()) == 0) {
        return (mysql_affected_rows(conn) > 0);
    }
    return false;
}

// 파일 정보를 DB(file_info 테이블)에 저장하는 함수
bool UserDAO::registerFileInfo(string email, string name, string path, long size) {
    char q[1024];
    sprintf(q, "INSERT INTO file_info (email, file_name, stored_path, file_size) "
                "VALUES ('%s', '%s', '%s', %ld)", 
            email.c_str(), name.c_str(), path.c_str(), size);
    
    if (mysql_query(conn, q) != 0) {
        cerr << "DB Insert 에러: " << mysql_error(conn) << endl;
        return false;
    }
    return true;
}

// 클라우드 용량 확인 및 계산 함수
bool UserDAO::checkCapacity(string email, long newFileSize) {
    long maxStorage = 104857600; 
    long currentUsage = 0;
    char q[512];

    sprintf(q, "SELECT c.storage FROM users u JOIN cloud_class c ON u.class = c.class WHERE u.email='%s'", email.c_str());
    if (mysql_query(conn, q) == 0) {
        MYSQL_RES *res = mysql_store_result(conn);
        if (res && mysql_num_rows(res) > 0) {
            MYSQL_ROW row = mysql_fetch_row(res);
            if (row[0]) maxStorage = atol(row[0]);
        }
        if (res) mysql_free_result(res);
    }

    sprintf(q, "SELECT SUM(file_size) FROM file_info WHERE email='%s'", email.c_str());
    if (mysql_query(conn, q) == 0) {
        MYSQL_RES *res = mysql_store_result(conn);
        if (res && mysql_num_rows(res) > 0) {
            MYSQL_ROW row = mysql_fetch_row(res);
            if (row[0]) currentUsage = atol(row[0]); 
        }
        if (res) mysql_free_result(res);
    }

    if (currentUsage + newFileSize > maxStorage) {
        return false; 
    }
    return true; 
}

// DB에서 파일 정보 삭제
bool UserDAO::deleteFileInfo(string email, string fileName) {
    char q[1024];
    // 🌟 [체크] 테이블 이름이 'file_info'가 맞는지, 컬럼명이 'file_name'이 맞는지 확인해!
    sprintf(q, "DELETE FROM file_info WHERE email='%s' AND file_name='%s'", 
            email.c_str(), fileName.c_str());
            
    if (mysql_query(conn, q) != 0) {
        // 쿼리가 실패하면 왜 실패했는지 에러를 상세히 찍어주자!
        fprintf(stderr, "[DB DELETE ERROR] %s\n", mysql_error(conn));
        return false;
    }
    
    // 🌟 [추가] 실제로 삭제된 행이 있는지 확인 (0개면 조건이 안 맞아서 삭제 안 된 것)
    if (mysql_affected_rows(conn) == 0) {
        cout << "[DB 알림] 삭제할 데이터가 없습니다. (Email: " << email << ", File: " << fileName << ")" << endl;
    }
    return true;
}

// 파일 크기 제한 및 다운로드 위치를 DB에 저장
bool UserDAO::updateUserSetting(string email, string col, string val, bool isString) {
    char q[1024];
    // 테이블 제약조건에 맞춰 sender_nickmail에 임시로 이메일을 삽입
    if (isString) {
        snprintf(q, sizeof(q), "INSERT INTO user_setting (email, %s, sender_nickmail) VALUES ('%s', '%s', '%s') "
                    "ON DUPLICATE KEY UPDATE %s='%s'", 
                col.c_str(), email.c_str(), val.c_str(), email.c_str(), col.c_str(), val.c_str());
    } else {
        snprintf(q, sizeof(q), "INSERT INTO user_setting (email, %s, sender_nickmail) VALUES ('%s', %s, '%s') "
                    "ON DUPLICATE KEY UPDATE %s=%s", 
                col.c_str(), email.c_str(), val.c_str(), email.c_str(), col.c_str(), val.c_str());
    }
    return mysql_query(conn, q) == 0;
}


// --- MessageDAO 구현 ---
MessageDAO::MessageDAO(MYSQL *shared_conn) : conn(shared_conn) {}

// 1. 메시지 저장 (전송)
bool MessageDAO::insertMessage(string receiver, string sender, string content) {
    char q[2048];
    sprintf(q, "INSERT INTO message_storage (email, sender_nickmail, message_context) "
               "VALUES ('%s', '%s', '%s')", receiver.c_str(), sender.c_str(), content.c_str());
    return mysql_query(conn, q) == 0;
}

// 2. 메시지 목록 조회 (20개 페이징)
MYSQL_RES* MessageDAO::getMessageList(string email, int offset) {
    char q[1024];
    // LEFT 함수를 사용하여 미리보기용 20바이트만 추출
    sprintf(q, "SELECT message_num, sender_nickmail, LEFT(message_context, 50), is_read, received_at "
                "FROM message_storage WHERE email='%s' ORDER BY received_at DESC LIMIT 20 OFFSET %d", 
            email.c_str(), offset);
    if (mysql_query(conn, q)) return nullptr;
    return mysql_store_result(conn);
}

// 3. 메시지 상세 내용 조회 및 읽음 처리
string MessageDAO::getMessageContent(int m_num) {
    char q[512];
    sprintf(q, "SELECT message_context FROM message_storage WHERE message_num=%d", m_num);
    if (mysql_query(conn, q)) return "";
    
    MYSQL_RES *res = mysql_store_result(conn);
    string content = "";
    if (res && mysql_num_rows(res) > 0) {
        content = mysql_fetch_row(res)[0];
        // 읽음 표시 업데이트 로직 포함
        char u[256];
        sprintf(u, "UPDATE message_storage SET is_read=1, is_new=0 WHERE message_num=%d", m_num);
        mysql_query(conn, u);
    }
    if(res) mysql_free_result(res);
    return content;
}

// 4. 메시지 삭제
bool MessageDAO::deleteMessage(int m_num) {
    char q[256];
    sprintf(q, "DELETE FROM message_storage WHERE message_num=%d", m_num);
    return mysql_query(conn, q) == 0;
}

// 5. 실시간 메시지 알람
int MessageDAO::getUnreadCount(string email) {
    char q[512];
    // is_new가 1인 메시지의 개수를 카운트
    snprintf(q, sizeof(q), "SELECT COUNT(*) FROM message_storage WHERE email='%s' AND is_new=1", email.c_str());
    
    if (mysql_query(conn, q)) return 0;
    
    MYSQL_RES *res = mysql_store_result(conn);
    int count = 0;
    if (res) {
        MYSQL_ROW row = mysql_fetch_row(res);
        if (row) count = atoi(row[0]);
        mysql_free_result(res);
    }
    return count;
}

// 관리자 기능 2. 전체에게 메시지 보내기 (관리자 본인 제외)
int MessageDAO::broadcastMessage(string sender_nick, string content) {
    // 1. 모든 유저의 이메일 리스트 조회 (강제 탈퇴된 유저는 users 테이블에 없으므로 자동 제외)
    string sql = "SELECT email FROM users WHERE email != '" + string(ADMIN_EMAIL) + "'";
    if (mysql_query(conn, sql.c_str())) return -1;

    MYSQL_RES* res_set = mysql_store_result(conn);
    if (!res_set) return -1;

    int send_count = 0;
    MYSQL_ROW row;
    while ((row = mysql_fetch_row(res_set))) {
        string receiver_email = row[0];
        // 기존 insertMessage 함수를 재활용하여 메시지 저장
        if (insertMessage(receiver_email, sender_nick, content)) {
            send_count++;
        }
    }
    mysql_free_result(res_set);
    return send_count; // 성공적으로 보낸 유저 수 반환
}


// 6. 사용자가 여전히 users 테이블에 있는 사람인지 확인하는 쿼리 추가하기

// --- BlackListDAO 구현 ---
BlackListDAO::BlackListDAO(MYSQL* db_conn) : conn(db_conn) {}

// 차단 확인 함수
bool BlackListDAO::isBlocked(const string& my_email, const string& sender_nick) {
    char q[512];
    snprintf(q, sizeof(q), "SELECT COUNT(*) FROM black_list WHERE email='%s' AND sender_nickmail='%s'", 
            my_email.c_str(), sender_nick.c_str());
    mysql_query(conn, q);
    MYSQL_RES *res = mysql_store_result(conn);
    MYSQL_ROW row = mysql_fetch_row(res);
    int count = (row && row[0]) ? atoi(row[0]) : 0;
    mysql_free_result(res);
    return count > 0;
}

// 수신 거부 명단 추가
int BlackListDAO::addTarget(const string& my_email, const string& target_nickmail) {

    // [검증] 차단하려는 nickmail이 user_setting 테이블에 실제로 존재하는지 확인
    string check_nick_sql = "SELECT sender_nickmail FROM user_setting WHERE sender_nickmail = '" + target_nickmail + "'";
    if (mysql_query(conn, check_nick_sql.c_str()) == 0) {
        MYSQL_RES* res = mysql_store_result(conn);
        if (res == nullptr || mysql_num_rows(res) == 0) {
            if (res) mysql_free_result(res);
            return -1; // 존재하지 않는 닉메일 주소
        }
        mysql_free_result(res);
    }

    // [검증] 이미 차단된 명단인지 중복 확인
    string check_dup_sql = "SELECT list_num FROM black_list WHERE email = '" + 
                            my_email + "' AND sender_nickmail = '" + target_nickmail + "'";
    if (mysql_query(conn, check_dup_sql.c_str()) == 0) {
        MYSQL_RES* res = mysql_store_result(conn);
        if (res && mysql_num_rows(res) > 0) {
            mysql_free_result(res);
            return -2; // 이미 추가된 명단
        }
        if (res) mysql_free_result(res);
    }

    // [실행] 모든 검증 통과 후 INSERT
    string insert_sql = "INSERT INTO black_list (email, sender_nickmail) VALUES ('" + 
                            my_email + "', '" + target_nickmail + "')";
    if (mysql_query(conn, insert_sql.c_str()) != 0) return 0;

    return 1; // 최종 성공
}

// 수신 거부 명단 삭제
bool BlackListDAO::removeTarget(int list_num, const string& my_email) {
    string sql = "DELETE FROM black_list WHERE list_num = " + to_string(list_num) + 
                    " AND email = '" + my_email + "'";
    return (mysql_query(conn, sql.c_str()) == 0);
}

// 전체 명단 조회 (이름 필요 없음 - JOIN 제거 버전)
vector<BlackListInfo> BlackListDAO::getList(const string& my_email) {
    vector<BlackListInfo> results;
    
    // 조인 없이 black_list 테이블에서 직접 조회하여 누락 방지
    string sql = "SELECT list_num, sender_nickmail "
                    "FROM black_list "
                    "WHERE email = '" + my_email + "' "
                    "ORDER BY list_num ASC";

    if (mysql_query(conn, sql.c_str()) == 0) {
        MYSQL_RES* res = mysql_store_result(conn);
        if (res) {
            MYSQL_ROW row;
            while ((row = mysql_fetch_row(res))) {
                BlackListInfo info;
                info.list_num = (row[0] ? atoi(row[0]) : 0);
                info.target_email = (row[1] ? row[1] : ""); // DB의 sender_nickmail 값
                info.target_name = ""; // 이름은 필요 없으므로 빈 값 처리
                results.push_back(info);
            }
            mysql_free_result(res);
        }
    }
    return results;
}