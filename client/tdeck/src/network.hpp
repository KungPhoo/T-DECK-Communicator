#pragma once
#include "cellular_tls.hpp"
#include "endpoint.hpp"
#include "terminal.hpp"
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <atomic>
struct Reply {
    int code = 0;
    std::string body, type, user, error;
};
struct Request {
    std::string url, cert, token;
    term::Fields fields;
    Reply reply;
    bool cellular = false, started = false;
    bool detached     = false; // UI-thread only: Home was pressed during this request.
    uint32_t queuedAt = 0;
    std::vector<std::string> modemEvents;
    std::atomic<bool> done { false };
};
class BoundedBody : public Stream {
public:
    std::string data;
    bool overflow = false;
    size_t write(uint8_t c) override { return write(&c, 1); }
    size_t write(const uint8_t* p, size_t n) override {
        if (data.size() + n > 131072) {
            overflow = true;
            return 0;
        }
        data.append((const char*)p, n);
        return n;
    }
    int available() override { return 0; }
    int read() override { return -1; }
    int peek() override { return -1; }
    void flush() override { }
};
inline void transmit(Request& r, WiFiClient& tls) {
    HTTPClient http;
    http.setConnectTimeout(8000);
    http.setTimeout(12000);
    http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
    if (http.begin(tls, r.url.c_str())) {
        const char* headers[] = { "Content-Type", "X-Communicator-User-Id" };
        http.collectHeaders(headers, 2);
        http.addHeader("Content-Type", "application/x-www-form-urlencoded");
        if (!r.token.empty()) {
            http.addHeader("Authorization", ("Bearer " + r.token).c_str());
        }
        std::string data = term::form(r.fields);
        r.reply.code     = http.POST((uint8_t*)data.data(), data.size());
        r.reply.type     = http.header(headers[0]).c_str();
        r.reply.user     = http.header(headers[1]).c_str();
        if (r.reply.code > 0 && r.reply.code != 204) {
            BoundedBody sink;
            if (http.getSize() > 131072) {
                r.reply.error = "Server reply exceeds 128 KiB";
            } else if (http.writeToStream(&sink) < 0 || sink.overflow) {
                r.reply.error = "Incomplete or oversized reply";
            } else {
                r.reply.body = std::move(sink.data);
            }
        } else if (r.reply.code < 0) {
            r.reply.error = HTTPClient::errorToString(r.reply.code).c_str();
        }
        http.end();
    } else {
        r.reply.error = "Invalid HTTPS endpoint";
    }
}
inline void postTask(void* arg) {
    auto& r = *static_cast<Request*>(arg);
    if (r.cellular) {
        CellularTLS tls(r.cert, r.modemEvents);
        transmit(r, tls);
        if (!tls.connectError.empty() && r.reply.code <= 0) {
            r.reply.error = tls.connectError;
        }
        if (tls.failed && r.reply.code != 204 && r.reply.body.empty()) {
            r.reply.error = "Cellular TLS read failed";
        }
    } else {
        WiFiClientSecure tls;
        tls.setCACert(r.cert.c_str());
        tls.setHandshakeTimeout(10);
        transmit(r, tls);
        if (r.reply.code < 0) {
            char detail[128] = { };
            int err          = tls.lastError(detail, sizeof(detail));
            if (err == MBEDTLS_ERR_X509_CERT_VERIFY_FAILED) {
                r.reply.error = "TLS certificate check failed";
            } else if (err < -1) {
                r.reply.error = std::string("TLS: ") + detail;
            }
        }
    }
    r.done.store(true);
    vTaskDelete(nullptr);
}
