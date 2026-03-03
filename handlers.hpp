// 핸들러 함수의 프로토타입 모음
// 기존 파일의 거의 모든 함수는 여기에

#ifndef HANDLERS_HPP
#define HANDLERS_HPP

#include <nlohmann/json.hpp>
#include <map>
#include <filesystem>
#include <algorithm>
#include "protocol.h"
#include "db_manager.hpp"

using json = nlohmann::json;
using namespace std;
namespace fs = std::filesystem; // 파일 시스템 관리를 위한 네임스페이스

struct FileSession {
    string email;
    bool active = false;
    string fileName;
    size_t totalSize = 0;
    size_t receivedSize = 0;
    FILE* fp = nullptr;
};

// [1] 전역 객체 및 저장소 선언 (다른 파일과 공유)
extern map<string, string> auth_storage;
extern UserDAO db;
extern MessageDAO msgDb;
extern BlackListDAO blackDB;
extern map<int, FileSession> file_sessions;
extern string BASE_STORAGE_DIR;

// [2] 유틸리티 함수 (핸들러에서 사용)
string safe_substr_bytes(string str, size_t max_bytes);

// [3] 모든 요청 처리 핸들러 함수 원형
void deleteUserFolder(const string& email);             // 유저 폴더 강제 삭제 함수
void handleJoinAuth(int fd, const json& req);           // 이메일 중복 검사 + 중복 아니라면 인증번호 요청
void handleVerifyCode(int fd, const json& req);         // 이메일 인증번호 맞는지 확인 함수
void ensure_storage_path();                             // 저장소 경로를 보장하는 함수
void handleSignUp(int fd, const json& req);             // 회원가입 함수
void handleLogin(int fd, const json& req);              // 로그인 함수
void handleDeleteAccount(int fd, const json& req);      // 회원 탈퇴
void handleAdminKick(int fd, const json& req) ;         // 관리자 기능 1. 강제 탈퇴
void handleBroadcast(int fd, const json& req);          // 관리자 기능 2. 전체 메시지 보내기
void handleSearchUser(int fd, const json& req);         // 수신자 존재 확인 함수
void handleSendMessage(int fd, const json& req);        // 메시지 전송(저장) 함수
void handleMessageList(int fd, const json& req);        // 메시지 목록 불러오기 함수 (20개 페이징)
void handleMessageRead(int fd, const json& req);        // 선택 메시지 열기 (상세 보기 + 읽음 표시 업데이트)
void handleMessageDelete(int fd, const json& req);      // 선택 메시지 삭제 함수
void handlePollingCheck(int fd, const json& req);       // 실시간 메시지 처리
void handlePollingClear(int fd, const json& req);       // 팝업 확인 버튼 클릭 시 호출
void handleUnreadStatus(int fd, const json& req);       // 메시지 메뉴 진입 시 '읽지 않은 메시지 있음' 멘트용
void handleNameAlt(int fd, const json& req);            // 이름 변경(개인설정메뉴 - 개인정보 변경(이름 변경))
void handleVerifyPW(int fd, const json& req);           // 비밀번호 변경 시 기존 비밀번호 맞는지 확인
void handlePWAlt(int fd, const json& req);              // 비밀번호 변경(개인설정메뉴 - 개인정보 변경(비밀번호 변경))
void handleServiceCheck(int fd, const json& req);       // 요금제 정보 조회 
void handleServiceAlt(int fd, const json& req);         // 요금제 업데이트
void handleNickmailCheck(int fd, const json& req);      // 기존의 보여지는 이메일 보여주기
void handleNickmailAlt(int fd, const json& req);        // 보여지는 이메일 변경하기
void handleSMessageAlt(int fd, const json& req);        // 시작 메시지 수정
void handleEMessageAlt(int fd, const json& req);        // 끝 메시지 수정
void handleBlackList(int fd, const json& req);          // 수신 거부 명단 조회
void handleAddBlackList(int fd, const json& req);       // 수신 거부 명단 추가
void handleSubBlackList(int fd, const json& req);       // 수신 거부 명단 삭제
// [추가] 파일 처리 관련 함수 프로토타입
void handleFileUploadReq(int fd, const json& req);      // 파일 업로드
void handleFileData(int fd, int length);                // 파일 용량 확인                 
void handleDirListReq(int fd, const json& req);         // 폴더 목록 요청
void handleFileListReq(int fd, const json& req);        // 파일 목록 요청
void handleFileDownloadReq(int fd, const json& req);    // 파일 다운로드
void handleFileDeleteReq(int fd, const json& req);      // 파일 삭제
// [추가] 파일 설정 관련 핸들러
void handleCloudCheck(int fd, const json& req);         // 클라우드 용량 확인
void handleFileSizeReq(int fd, const json& req);        // 파일 크기 제한 확인
void handleFileSizeAlt(int fd, const json& req);        // 파일 크기 제한 변경
void handleDownPathReq(int fd, const json& req);        // 다운로드 경로 확인
void handleDownPathAlt(int fd, const json& req);        // 다운로드 경로 변경
void handleCreateFold(int fd, const json& req);         // 폴더 생성
void handleDeleteFold(int fd, const json& req);         // 폴더 삭제
#endif