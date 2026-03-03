// DB에 직접적으로 접근하는 함수를 DAO 형식으로 객체화 한 부분
// email_sender.cpp에 들어가는 함수의 프로토타입 선언

#ifndef DB_MANAGER_HPP
#define DB_MANAGER_HPP

// #include <mariadb/mysql.h>
#include <mysql/mysql.h> 
#include <string>
#include <vector>
#include <iostream>

using namespace std;

// [1] 결과 및 정보를 담는 구조체 선언
struct LoginResult {
    string status;
    string name;
    int remaining;
};

struct BlackListInfo {
    int list_num;
    string email;
    string target_email;
    string target_name;
    BlackListInfo() : list_num(0) {}
};

// [2] 유저 관련 DB 접근 클래스
class UserDAO {
    MYSQL *conn;
public:
    UserDAO();
    MYSQL* getConn();
    bool isEmailExists(string email);
    bool isBlockedEmail(string email);
    bool signUp(string e, string p, string n);
    string loginCheckWithName(string e, string p);
    bool kickUserByAdmin(string email);
    bool updateName(string email, string new_name);
    bool verifyPassword(string email, string hashed_pw);
    bool updatePassword(string email, string new_hashed_pw);
    LoginResult loginProcess(string email, string pw);
    string getNickmail(string email);
    bool updateNickmail(string email, string new_nick);
    string getStartingMsg(string email);
    string getEndingMsg(string email);
    string getClass(string email);
    bool updateStartingMsg(string email, string msg);
    bool updateEndingMsg(string email, string msg);
    bool deleteAccount(const string& email);
    // 파일 관련 DB 메서드
    bool registerFileInfo(string email, string name, string path, long size);
    bool checkCapacity(string email, long newFileSize);
    bool deleteFileInfo(string email, string fileName);
    bool updateUserSetting(string email, string col, string val, bool isString);
};

// [3] 메시지 관련 DB 접근 클래스
class MessageDAO {
    MYSQL *conn;
public:
    MessageDAO(MYSQL *shared_conn);
    bool insertMessage(string receiver, string sender, string content);
    MYSQL_RES* getMessageList(string email, int offset);
    string getMessageContent(int m_num);
    bool deleteMessage(int m_num);
    int getUnreadCount(string email);
    int broadcastMessage(string sender_nick, string content);
};

// [4] 수신 거부 관련 DB 접근 클래스
class BlackListDAO {
    MYSQL* conn;
public:
    BlackListDAO(MYSQL* db_conn);
    bool isBlocked(const string& my_email, const string& sender_nick);
    int addTarget(const string& my_email, const string& target_nickmail);
    bool removeTarget(int list_num, const string& my_email);
    vector<BlackListInfo> getList(const string& my_email);
};

#endif