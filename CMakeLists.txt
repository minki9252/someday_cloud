cmake_minimum_required(VERSION 3.10)
project(SomedayCloud LANGUAGES C CXX)

# C++17 표준 설정 (std::filesystem 사용을 위해 필수)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 외부 라이브러리 찾기
find_package(Threads REQUIRED) # pthread

# --- [서버 빌드 설정] ---
# 서버 소스 파일들
set(SERVER_SOURCES
    server_main.cpp
    handlers.cpp
    db_manager.cpp
    email_sender.cpp
)

add_executable(server ${SERVER_SOURCES})

# 서버 필요한 라이브러리 연결
# mysqlclient(MariaDB), curl(Email), pthread
target_link_libraries(server 
    mysqlclient 
    curl 
    Threads::Threads
)

# --- [클라이언트 빌드 설정] ---
# 클라이언트 소스 파일들
set(CLIENT_SOURCES
    client_main.c
    client_ui.c
    client_file.c
    client_network.c
    client_util.c
    client_dialog.c
)

add_executable(client ${CLIENT_SOURCES})

# 클라이언트 필요한 라이브러리 연결
# jansson(JSON), ssl/crypto(SHA256), pthread
target_link_libraries(client 
    jansson 
    ssl 
    crypto 
    Threads::Threads
)

# 빌드 후 실행파일 출력 안내
message(STATUS "서버 실행파일: ./server")
message(STATUS "클라이언트 실행파일: ./client")
