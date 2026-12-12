#pragma once
#include "packet_socket.hpp"
#include <WiFiClient.h>
#include <array>
#include <ctime>
#include <esp_system.h>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/net_sockets.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>

struct ModemSerial {
    uint32_t now() const { return millis(); }
    void pause() const { delay(1); }
    int read() { return Serial1.read(); }
    size_t write(const uint8_t* p, size_t n) { return Serial1.write(p, n); }
};

// HTTPClient accepts WiFiClient as its stream interface. Only the HTTP parser
// is shared: this implementation takes every TLS byte over the modem socket.
class CellularTLS final : public WiFiClient {
    ModemSerial uart;
    PacketSocket<ModemSerial> tcp;
    mbedtls_ssl_context ssl;
    mbedtls_ssl_config config;
    mbedtls_x509_crt roots;
    const std::string& pem;
    mbedtls_entropy_context entropy;
    mbedtls_ctr_drbg_context drbg;
    bool live         = false;
    uint32_t lastData = 0, startedAt = 0;
    static int checkDates(void*, mbedtls_x509_crt* cert, int, uint32_t* flags) {
        auto stamp = [](const mbedtls_x509_time& d) {
            return std::array<int, 6> { d.year, d.mon, d.day, d.hour, d.min, d.sec };
        };
        time_t epoch = time(nullptr);
        struct tm t { };
        gmtime_r(&epoch, &t);
        std::array<int, 6> now { t.tm_year + 1900, t.tm_mon + 1, t.tm_mday,
                                 t.tm_hour, t.tm_min, t.tm_sec };
        if (now < stamp(cert->valid_from)) {
            *flags |= MBEDTLS_X509_BADCERT_FUTURE;
        }
        if (now > stamp(cert->valid_to)) {
            *flags |= MBEDTLS_X509_BADCERT_EXPIRED;
        }
        return 0;
    }
    uint8_t plain[1024];
    size_t beginAt = 0, endAt = 0;
    static int sendBytes(void* self, const unsigned char* src, size_t n) {
        int sent = static_cast<CellularTLS*>(self)->tcp.write(src, n);
        return sent < 0 ? MBEDTLS_ERR_NET_SEND_FAILED : sent;
    }
    static int receiveBytes(void* self, unsigned char* dst, size_t n) {
        int count = static_cast<CellularTLS*>(self)->tcp.read(dst, n);
        if (count == 0) {
            return MBEDTLS_ERR_SSL_WANT_READ;
        }
        return count < 0 ? MBEDTLS_ERR_NET_RECV_FAILED : count;
    }
    static bool waiting(int code) {
        return code == MBEDTLS_ERR_SSL_WANT_WRITE || code == MBEDTLS_ERR_SSL_WANT_READ;
    }

public:
    bool failed = false;
    std::string connectError;
    CellularTLS(const std::string& ca, std::vector<std::string>& urcs)
        : tcp(uart, urcs)
        , pem(ca) {
        mbedtls_entropy_init(&entropy);
        mbedtls_ctr_drbg_init(&drbg);
        mbedtls_ssl_init(&ssl);
        mbedtls_ssl_config_init(&config);
        mbedtls_x509_crt_init(&roots);
    }
    ~CellularTLS() {
        stop();
        mbedtls_ctr_drbg_free(&drbg);
        mbedtls_entropy_free(&entropy);
        mbedtls_ssl_free(&ssl);
        mbedtls_ssl_config_free(&config);
        mbedtls_x509_crt_free(&roots);
    }
    int connect(const char* host, uint16_t port, int32_t) override {
        if (time(nullptr) < 1672531200
            || mbedtls_x509_crt_parse(&roots, (const unsigned char*)pem.c_str(), pem.size() + 1) != 0
            || mbedtls_ssl_config_defaults(&config, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT) != 0) {
            return 0;
        }
        mbedtls_ssl_conf_authmode(&config, MBEDTLS_SSL_VERIFY_REQUIRED);
        mbedtls_ssl_conf_ca_chain(&config, &roots, nullptr);
        if (mbedtls_ctr_drbg_seed(&drbg, mbedtls_entropy_func, &entropy, nullptr, 0) != 0) {
            return 0;
        }
        mbedtls_ssl_conf_rng(&config, mbedtls_ctr_drbg_random, &drbg);
        mbedtls_ssl_conf_verify(&config, checkDates, nullptr);
        if (mbedtls_ssl_setup(&ssl, &config) != 0
            || mbedtls_ssl_set_hostname(&ssl, host) != 0) {
            return 0;
        }

        const uint32_t tcpStart = millis();
        const bool opened       = tcp.open(host, port);
        if (!opened) {
            return 0;
        }

        mbedtls_ssl_set_bio(&ssl, this, sendBytes, receiveBytes, nullptr);
        const uint32_t start = millis();
        unsigned waits       = 0;
        int rc;
        do {
            rc = mbedtls_ssl_handshake(&ssl);
            if (waiting(rc)) {
                ++waits;
                delay(10);
            }
        } while (waiting(rc) && millis() - start < 30000);
        Serial.printf("TLS handshake: %lu ms, waits=%u, rc=%d\n",
                      (unsigned long)(millis() - start), waits, rc);

        live = rc == 0 && mbedtls_ssl_get_verify_result(&ssl) == 0;
        if (!live) {
            connectError = rc == MBEDTLS_ERR_X509_CERT_VERIFY_FAILED
                             ? "TLS certificate check failed"
                             : "Cellular TLS handshake failed";
        }
        lastData = startedAt = millis();
        return live;
    }
    int setTimeout(uint32_t seconds) override {
        Stream::setTimeout(seconds * 1000);
        return 0;
    }
    size_t write(const uint8_t* src, size_t n) override {
        size_t sent    = 0;
        uint32_t start = millis();
        while (live && sent < n && millis() - start < 30000) {
            int rc = mbedtls_ssl_write(&ssl, src + sent, std::min<size_t>(1024, n - sent));
            if (rc > 0) {
                sent += rc;
            } else if (waiting(rc)) {
                delay(5);
            } else {
                live = false;
            }
        }
        return sent;
    }
    size_t write(uint8_t c) override { return write(&c, 1); }
    int available() override {
        if (live && (millis() - lastData > 15000 || millis() - startedAt > 120000)) {
            live   = false;
            failed = true;
        }
        if (beginAt == endAt && live) {
            int rc = mbedtls_ssl_read(&ssl, plain, sizeof(plain));
            if (rc > 0) {
                beginAt  = 0;
                endAt    = rc;
                lastData = millis();
            } else if (!waiting(rc)) {
                live   = false;
                failed = rc != MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY && rc != 0;
            }
        }
        return endAt - beginAt;
    }
    int read(uint8_t* dst, size_t n) override {
        size_t count = std::min<size_t>(available(), n);
        if (!count) {
            return -1;
        }
        memcpy(dst, plain + beginAt, count);
        beginAt += count;
        return int(count);
    }
    int read() override {
        uint8_t c;
        return read(&c, 1) == 1 ? c : -1;
    }
    int peek() override { return available() ? plain[beginAt] : -1; }
    uint8_t connected() override { return live || beginAt < endAt; }
    void stop() override {
        live    = false;
        beginAt = endAt = 0;
        tcp.close();
    }
};
