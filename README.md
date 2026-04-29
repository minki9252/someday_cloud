# ☁️ Someday Cloud

> C/C++ 기반의 TCP 소켓 클라우드 파일 저장 및 메시징 서비스  
> 회원 인증, 파일 업로드/다운로드, 사용자 간 메시지, 개인 설정, 관리자 기능을 포함한 콘솔형 클라이언트-서버 프로젝트입니다.

## 📌 프로젝트 소개

**Someday Cloud**는 사용자가 개인 클라우드 공간에 파일을 업로드하고 내려받을 수 있으며, 사용자 간 메시지를 주고받을 수 있도록 구현한 네트워크 서비스입니다.

서버는 Linux TCP 소켓과 `epoll`을 사용해 여러 클라이언트 요청을 처리하고, 클라이언트는 C 기반 콘솔 UI와 백그라운드 스레드를 통해 파일 전송 및 실시간 메시지 알림을 제공합니다.

## ✨ 주요 기능

### 👤 회원 및 인증

- 이메일 인증 코드 발송 및 검증
- 회원가입 / 로그인 / 회원탈퇴
- 비밀번호 SHA-256 해싱
- 로그인 실패 횟수 관리
- 이름, 비밀번호, 발신 메일명 등 개인 정보 변경

### 📁 클라우드 파일 관리

- 파일 업로드 / 다운로드 / 삭제
- 서버 내 사용자별 저장 공간 관리
- 폴더 생성 및 삭제
- 서버 디렉터리 / 파일 목록 조회
- 사용자 등급별 저장 용량 확인
- 파일 크기 제한 설정
- 다운로드 경로 설정
- 전송 중 비정상 종료 시 불완전 파일 정리

### 💬 메시지 기능

- 사용자 검색
- 1:1 메시지 전송
- 메시지 목록 조회 및 상세 읽기
- 읽음 / 안 읽음 상태 관리
- 신규 메시지 폴링 알림
- 메시지 삭제
- 수신 거부 목록 관리
- 시작 메시지 / 종료 메시지 설정

### 🛠️ 관리자 기능

- 특정 사용자 강제 탈퇴
- 전체 사용자 대상 공지 메시지 발송
- 관리자 계정 분기 처리

## 🧱 기술 스택

| 영역 | 사용 기술 |
| --- | --- |
| Client | C, POSIX Socket, pthread, jansson, OpenSSL |
| Server | C++17, TCP Socket, epoll, nlohmann/json, pthread |
| Database | MariaDB / MySQL |
| Email | SMTP, libcurl |
| Build | CMake |
| OS Target | Linux 환경 기준 |

## 🗂️ 프로젝트 구조

```text
.
├── client_main.c        # 클라이언트 진입점 및 서버 연결
├── client_ui.c/.h       # 회원, 메시지, 설정 등 콘솔 UI
├── client_file.c/.h     # 파일 업로드/다운로드/삭제 처리
├── client_network.c/.h  # JSON 송신 및 메시지 폴링
├── client_util.c/.h     # 입력 검증, 비밀번호 해싱, 유틸 함수
├── client_dialog.c/.h   # zenity 기반 팝업 다이얼로그
├── server_main.cpp      # epoll 기반 서버 진입점
├── handlers.cpp/.hpp    # 요청 타입별 서버 핸들러
├── db_manager.cpp/.hpp  # User/Message/Blacklist DAO
├── email_sender.cpp/.hpp# SMTP 인증 메일 발송
├── protocol.h           # 클라이언트-서버 프로토콜 상수 및 패킷 구조
└── CMakeLists.txt       # 서버/클라이언트 빌드 설정
```

## 🔄 동작 흐름

```mermaid
flowchart LR
    A["Client"] -->|"Header + JSON Request"| B["Server epoll loop"]
    B --> C{"Request Type"}
    C -->|"Auth / User"| D["UserDAO"]
    C -->|"Message"| E["MessageDAO"]
    C -->|"File Meta"| F["File Handler"]
    C -->|"File Binary"| G["File Data Stream"]
    D --> H["MariaDB"]
    E --> H
    F --> I["User Storage"]
    G --> I
    B -->|"Header + JSON Response"| A
```

## 🚀 빌드 및 실행

### 1. 의존성 설치

Linux 환경에서 아래 라이브러리가 필요합니다.

```bash
sudo apt update
sudo apt install -y cmake build-essential libmysqlclient-dev libcurl4-openssl-dev libssl-dev libjansson-dev nlohmann-json3-dev zenity
```

### 2. 빌드

```bash
mkdir -p build
cd build
cmake ..
make
```

빌드가 완료되면 `server`, `client` 실행 파일이 생성됩니다.

### 3. 서버 실행

```bash
./server
```

### 4. 클라이언트 실행

```bash
./client
```

## ⚙️ 실행 전 설정

`protocol.h`에서 서버 접속 정보를 환경에 맞게 수정해야 합니다.

```c
#define PORT 5020
#define SERVER_IP "서버_IP"
```

DB 연결 정보와 SMTP 인증 정보는 현재 코드 내부에서 사용됩니다. GitHub 공개 저장소에 제출하기 전에는 반드시 환경 변수 또는 별도 설정 파일로 분리하는 것을 권장합니다.

## 🧩 핵심 구현 포인트

- **이벤트 기반 서버 구조**  
  `epoll`을 사용해 다중 클라이언트 연결을 효율적으로 감시하고 요청 타입별 핸들러로 분기합니다.

- **JSON + Binary 혼합 프로토콜**  
  일반 요청은 `Header + JSON` 구조로 처리하고, 파일 본문은 별도의 binary stream으로 처리해 파일 전송 안정성을 높였습니다.

- **DAO 기반 DB 접근 분리**  
  사용자, 메시지, 차단 목록 관련 DB 로직을 `UserDAO`, `MessageDAO`, `BlackListDAO`로 분리했습니다.

- **백그라운드 파일 작업**  
  클라이언트에서 파일 업로드/다운로드 작업을 별도 worker thread로 처리해 UI 흐름과 파일 전송을 분리했습니다.

- **실시간 메시지 알림**  
  클라이언트 polling thread가 신규 메시지를 주기적으로 확인하고 읽음/안 읽음 상태를 갱신합니다.

- **사용자별 클라우드 정책**  
  사용자 등급에 따른 저장 용량, 파일 크기 제한, 다운로드 경로 등 개인 설정 기능을 제공합니다.

## 🛡️ 개선 및 보완 예정

- DB 쿼리 prepared statement 적용
- DB / SMTP 인증 정보 환경 변수 분리
- TLS 기반 클라이언트-서버 통신 적용
- 파일 전송 재시도 및 이어받기 기능 강화
- CMake 옵션을 통한 개발/운영 환경 분리
- README에 DB 스키마 및 실행 화면 이미지 추가

## 🙋‍♂️ 담당 역할

- TCP 소켓 기반 클라이언트-서버 통신 설계
- 요청 타입 기반 프로토콜 정의
- 회원 인증 및 로그인 흐름 구현
- 파일 업로드/다운로드/삭제 기능 구현
- 메시지 송수신 및 polling 알림 구현
- MariaDB 연동 DAO 구조 작성
- CMake 기반 서버/클라이언트 빌드 구성

## 📎 포트폴리오 요약

**Someday Cloud**는 C/C++ 네트워크 프로그래밍, Linux 시스템 콜, 멀티스레딩, DB 연동, 파일 I/O를 종합적으로 다룬 클라우드 서비스 프로젝트입니다.  
단순 CRUD를 넘어 파일 binary 전송, 실시간 메시지 polling, 사용자별 저장 정책, 관리자 기능까지 구현하며 실제 서비스 구조에 가까운 클라이언트-서버 아키텍처를 경험했습니다.
