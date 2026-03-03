// 인증번호 전송을 위한 함수

#include <curl/curl.h>
#include <cstring>
#include <iostream>
#include "email_sender.hpp"


struct WriteThis {
    const char *readptr;
    size_t sizeleft;
};



static size_t payload_source(char *ptr, size_t size, size_t nmemb, void *userp) {
    struct WriteThis *upload = (struct WriteThis *)userp;
    size_t room = size * nmemb;

    if ((size == 0) || (nmemb == 0) || ((size * nmemb) < 1)) return 0;

    if (upload->sizeleft) {
        size_t len = strlen(upload->readptr);
        if (len > room) len = room;
        memcpy(ptr, upload->readptr, len);
        upload->readptr += len;
        upload->sizeleft -= len;
        return len;
    }
    return 0;
}


// 보내는 인증 메일에 포함되는 내용
bool sendGmail(const std::string& target_email, const std::string& auth_code) {
    CURL *curl;
    CURLcode res = CURLE_OK;
    struct curl_slist *recipients = NULL;
    struct WriteThis upload_ctx;

    std::string from_email = "naji1228@naver.com";
    std::string mail_content = 
        "To: " + target_email + "\r\n" +
        "From: Someday Cloud <" + from_email + ">\r\n" +
        "Subject: [Someday Cloud] 회원가입 인증번호\r\n" +
        "\r\n" +
        "안녕하세요, Someday Cloud입니다.\r\n" +
        "회원가입을 위한 인증번호는 [" + auth_code + "] 입니다.\r\n";

    upload_ctx.readptr = mail_content.c_str();
    upload_ctx.sizeleft = mail_content.length();

    curl = curl_easy_init();
    if (curl) {
        curl_easy_setopt(curl, CURLOPT_URL, "smtps://smtp.naver.com:465");
        curl_easy_setopt(curl, CURLOPT_USERNAME, "naji1228");
        curl_easy_setopt(curl, CURLOPT_PASSWORD, "C1XU7LB3E76T");

        curl_easy_setopt(curl, CURLOPT_MAIL_FROM, from_email.c_str());
        recipients = curl_slist_append(recipients, target_email.c_str());
        curl_easy_setopt(curl, CURLOPT_MAIL_RCPT, recipients);

        curl_easy_setopt(curl, CURLOPT_READFUNCTION, payload_source);
        curl_easy_setopt(curl, CURLOPT_READDATA, &upload_ctx);
        curl_easy_setopt(curl, CURLOPT_UPLOAD, 1L);

        // [추가] 네트워크 지연 시 멈춤 방지를 위한 타임아웃
        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L);
        curl_easy_setopt(curl, CURLOPT_TIMEOUT, 15L);

        res = curl_easy_perform(curl);

        if (res != CURLE_OK) {
            std::cerr << "!!! 메일 발송 에러 발생: " << curl_easy_strerror(res) << std::endl;
        } else {
            std::cout << ">>> [SUCCESS] 메일 발송 완료!" << std::endl;
        }

        curl_slist_free_all(recipients);
        curl_easy_cleanup(curl);
    }
    return (res == CURLE_OK);
}