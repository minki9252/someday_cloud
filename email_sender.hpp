// email_sender.cpp에 사용되는 함수의 프로토타입

#ifndef EMAIL_SENDER_H
#define EMAIL_SENDER_H

#include <string>

// 구글 SMTP를 통해 메일을 보내는 함수 선언
bool sendGmail(const std::string& target_email, const std::string& auth_code);

#endif

//파일 성격상(통신 규약 vs 메일 발송 기능) 분리해 두는 것이 훨씬 전문적인 구조라고 합니다