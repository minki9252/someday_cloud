// 네트워크 입구 관리
// 서버의 main 함수. 초기 연결 등을 담당

#include <iostream>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include <sys/epoll.h>
#include <fcntl.h>
#include <errno.h>
#include "protocol.h"
#include "handlers.hpp"

volatile int is_transfer_cancelled = 0; // 서버용 변수 실체 정의

using namespace std;

#define MAX_EVENTS 100

// 소켓을 논블로킹 모드로 설정하는 유틸리티
void set_nonblocking(int fd) {
    int flags = fcntl(fd, F_GETFL, 0);
    fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

int main() {
    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd < 0) { perror("socket failed"); return -1; }

    int opt = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr = {AF_INET, htons(PORT), INADDR_ANY};
    if (bind(server_fd, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        perror("bind failed");
        close(server_fd);
        return -1;
    }

    if (listen(server_fd, 128) < 0) {
        perror("listen failed");
        return -1;
    }

    set_nonblocking(server_fd);

    int epoll_fd = epoll_create1(0);
    struct epoll_event ev, events[MAX_EVENTS];
    ev.events = EPOLLIN; ev.data.fd = server_fd;
    epoll_ctl(epoll_fd, EPOLL_CTL_ADD, server_fd, &ev);

    cout << "2것이 조다 서버 실행 중..." << endl;

    while (true) {
        int nfds = epoll_wait(epoll_fd, events, MAX_EVENTS, -1);
        for (int n = 0; n < nfds; ++n) {
            int fd = events[n].data.fd;

            if (fd == server_fd) {
                int client_fd = accept(server_fd, NULL, NULL);
                set_nonblocking(client_fd);
                ev.events = EPOLLIN; ev.data.fd = client_fd;
                epoll_ctl(epoll_fd, EPOLL_CTL_ADD, client_fd, &ev);
            } 
            else {
                Header head;
                if (recv(fd, &head, sizeof(head), 0) <= 0) {
                    if (file_sessions[fd].fp) {
                        fclose(file_sessions[fd].fp);
                        
                        // [추가] 다 못 받았는데 끊겼다면, 서버 디스크에서 쓰레기 파일 삭제
                        if (file_sessions[fd].active && file_sessions[fd].receivedSize < file_sessions[fd].totalSize) {
                            string trashFile = BASE_STORAGE_DIR + "/" + file_sessions[fd].email + "/" + file_sessions[fd].fileName;
                            std::filesystem::remove(trashFile);
                            cout << "[서버] 비정상 종료 감지: 쓰다 만 파일(" << trashFile << ")을 삭제했습니다." << endl;
                        }
                    }
                    file_sessions.erase(fd);

                    epoll_ctl(epoll_fd, EPOLL_CTL_DEL, fd, NULL);
                    close(fd);
                    continue;
                }

                // 바이너리 데이터는 JSON 파싱을 거치지 않도록 먼저 빼냅니다.
                if (head.type == TYPE_FILE_DATA) {
                    handleFileData(fd, head.length);
                    continue; 
                }

                if (head.length > 0) {
                    char* buf = new char[head.length + 1];
                    int total_recv = 0;
                    while (total_recv < head.length) {
                        int n = recv(fd, buf + total_recv, head.length - total_recv, 0);
                        if (n <= 0) {
                            if (errno == EAGAIN || errno == EWOULDBLOCK) continue;
                            break;
                        }
                        total_recv += n;
                    }

                    if (total_recv == head.length) {
                        buf[head.length] = '\0';
                        try {
                            json req = json::parse(buf);
                            // [여기!] protocol_2.h의 타입에 따라 분리된 핸들러 호출
                            switch (head.type) {
                                case POLLING_CHECK:   handlePollingCheck(fd, req);     break;   // 실시간 확인
                                case POLLING_CLEAR:   handlePollingClear(fd, req);     break;   // 팝업 확인 처리
                                case UNREAD_STATUS:   handleUnreadStatus(fd, req);     break;   // 메시지 메뉴 상단 멘트 처리
                                case EMAIL_AUTHCODE:  handleJoinAuth(fd, req);         break;   // 이메일 중복 체크 요청 처리
                                case VERIFY_CODE:     handleVerifyCode(fd, req);      break;   // 이메일 인증 코드 맞는지 요청 처리
                                case SIGNUP:          handleSignUp(fd, req);           break;   // 회원가입
                                case LOGIN:           handleLogin(fd, req);            break;   // 로그인
                                case SEARCH_USER:     handleSearchUser(fd, req);       break;   // 메시지 전송 시 수신자 존재 확인
                                case SEND_MESSAGE:    handleSendMessage(fd, req);      break;   // 메시지 전송
                                case MESSAGE_LIST:    handleMessageList(fd, req);      break;   // 메시지 목록 보여주기
                                case MESSAGE_READ:    handleMessageRead(fd, req);      break;   // 특정 메시지 불러오기
                                case MESSAGE_DELETE:  handleMessageDelete(fd, req);    break;   // 메시지 삭제
                                case NAME_ALT:        handleNameAlt(fd, req);          break;   // 개인정보 변경(이름 변경)
                                case VERIFY_PW:       handleVerifyPW(fd, req);         break;   // 비밀번호 변경시 기존 비밀번호 확인
                                case PW_ALT:          handlePWAlt(fd, req);            break;   // 개인정보 변경(비밀번호 변경)
                                // case SERVICE_CHECK:   handleServiceCheck(fd, req);     break;   // 현재 사용자의 등급 출력
                                case SERVICE_ALT:     handleServiceAlt(fd, req);       break;   // 사용자의 등급 변경
                                case S_MAIL_CHECK:    handleNickmailCheck(fd, req);    break;   // 기존 보여지는 이메일 가져오기
                                case S_MAIL_ALT:      handleNickmailAlt(int(fd), req); break;   // 보여지는 이메일 변경
                                case S_MESSAGE_ALT:   handleSMessageAlt(fd, req);      break;   // 시작 메시지 변경
                                case E_MESSAGE_ALT:   handleEMessageAlt(fd, req);      break;   // 끝 메시지 변경
                                case BLACK_LIST:      handleBlackList(fd, req);        break;   // 수신 거부 명단 조회
                                case ADD_BLACK_LIST:  handleAddBlackList(fd, req);     break;   // 수신 거부 명단 추가
                                case SUB_BLACK_LIST:  handleSubBlackList(fd, req);     break;   // 수신 거부 명단 삭제
                                case DEL_ACCOUNT:     handleDeleteAccount(fd, req);    break;   // 회원 탈퇴
                                case KICKED_BY_ADMIN: handleAdminKick( fd, req);       break;   // 관리자 기능 : 강제 탈퇴
                                case BROADCAST_MSG:   handleBroadcast(fd, req);        break;   // 관리자 기능 : 전체 메시지 보내기
                                case FILE_UPLOAD:     handleFileUploadReq(fd, req);    break;   // 파일 업로드
                                case FILE_DOWNLOAD:   handleFileDownloadReq(fd, req);  break;   // 파일 다운로드
                                case FILE_DELETE:     handleFileDeleteReq(fd, req);    break;   // 파일 삭제
                                case DIR_LIST:        handleDirListReq(fd, req);       break;   // 서버 폴더 목록 요청
                                case FILE_LIST:       handleFileListReq(fd, req);      break;   // 서버 파일 목록 요청
                                case CLOUD_CHECK:     handleCloudCheck(fd, req);       break;   // 클라우드 용량 확인
                                case FILE_SIZE:       handleFileSizeReq(fd, req);      break;   // 파일 크기 제한 확인
                                case FILE_SIZE_ALT:   handleFileSizeAlt(fd, req);      break;   // 파일 크기 제한 변경
                                case DOWN_PATH:       handleDownPathReq(fd, req);      break;   // 다운로드 경로 확인
                                case DOWN_PATH_ALT:   handleDownPathAlt(fd, req);      break;   // 다운로드 경로 변경
                                case CREATE_FOLD:     handleCreateFold(fd, req);       break;   // 폴더 생성
                                case DELETE_FOLD:     handleDeleteFold(fd, req);       break;   // 폴더 삭제
                                default: cout << "알 수 없는 타입: " << head.type << endl;
                            }
                        } catch (json::parse_error& e) {
                            // JSON 문법 자체가 틀렸을 때 (예: 데이터가 잘렸을 때)
                            cerr << "[파싱 실패 원본]: " << buf << endl; // 깨진 데이터 정체 확인용
                            cerr << "[에러 메시지]: " << e.what() << endl;
                        } catch (json::type_error& e) {
                            // 데이터 타입이 맞지 않을 때 (예: 문자열을 기대했는데 숫자가 왔을 때)
                            cerr << "\n[JSON 타입 에러] 메시지: " << e.what() << endl;
                        } catch (const std::exception& e) {
                            // 그 외 일반적인 에러
                            cerr << "\n[일반 예외 발생] " << e.what() << endl;
                        } catch (...) {
                            cerr << "\n[알 수 없는 치명적 에러 발생]" << endl;
                        }
                    }
                    delete[] buf;
                }
            }
        }
    }
    return 0;
}