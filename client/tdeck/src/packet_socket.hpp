#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

// The modem driver lends its UART only between commands. This adapter keeps
// unsolicited lines separate from length-prefixed TCP data for later delivery.
template <class Port>
class PacketSocket {
    Port& port;
    std::vector<std::string>& events;
    bool opened = false, interrupted = false;
    bool getLine(std::string& line, uint32_t deadline, bool prompt = false) {
        line.clear();
        while (int32_t(deadline - port.now()) > 0) {
            int c = port.read();
            if (c < 0) {
                port.pause();
                continue;
            }
            if (c == '\r') {
                continue;
            }
            if (c == '\n') {
                if (!line.empty()) {
                    return true;
                }
                continue;
            }
            if (line.size() >= 256) {
                return false;
            }
            line += char(c);
            if (prompt && line == ">") {
                return true;
            }
        }
        return false;
    }
    bool wait(const std::string& prefix, std::string& result, uint32_t ms) {
        uint32_t end = port.now() + ms;
        while (getLine(result, end, prefix == ">")) {
            if (result.rfind(prefix, 0) == 0) {
                return true;
            }
            if (result == "ERROR" || result.rfind("+CME ERROR", 0) == 0 || result.rfind("+IP ERROR", 0) == 0) {
                return false;
            }
            if (result == "+CRING: VOICE") {
                result = "RING";
            }
            if (result == "RING" || result == "*ATREADY") {
                interrupted = true;
            }
            if (result != "OK" && result != " " && events.size() < 64 && (result.rfind("+CMTI:", 0) == 0 || result.rfind("+CLIP:", 0) == 0 || result.rfind("+CREG:", 0) == 0 || result == "RING" || result == "NO CARRIER" || result == "*ATREADY" || result.rfind("VOICE CALL:", 0) == 0)) {
                events.push_back(result);
            }
        }
        return false;
    }
    bool expect(const char* exact, uint32_t ms = 3000) {
        std::string line;
        return wait(exact, line, ms) && line == exact;
    }
    void send(const std::string& cmd) {
        auto bytes = cmd + "\r";
        port.write((const uint8_t*)bytes.data(), bytes.size());
    }
    bool command(const char* cmd) {
        send(cmd);
        return expect("OK");
    }

public:
    PacketSocket(Port& stream, std::vector<std::string>& urcs)
        : port(stream)
        , events(urcs) { }
    bool open(const char* host, uint16_t tcpPort) {
        std::string name = host, line;
        if (name.empty() || name.size() > 253 || name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTU"
                                                                        "VWXYZ0123456789-.")
                                                     != name.npos) {
            return false;
        }
        send("AT+NETOPEN?");
        if (!wait("+NETOPEN:", line, 3000) || !expect("OK")) {
            return false;
        }
        int active = -1;
        if (sscanf(line.c_str(), "+NETOPEN: %d", &active) != 1) {
            return false;
        }
        if (!active) {
            if (!command("AT+CIPMODE=0") || !command("AT+CSOCKSETPN=1")) {
                return false;
            }
            send("AT+NETOPEN");
            if (!expect("+NETOPEN: 0", 45000)) {
                return false;
            }
        }
        if (interrupted || !command("AT+CIPRXGET=1")) {
            return false;
        }
        send("AT+CIPOPEN=0,\"TCP\",\"" + name + "\"," + std::to_string(tcpPort));
        // Close even after a timeout: a late successful open must release socket 0.
        opened = true;
        return expect("+CIPOPEN: 0,0", 25000) && !interrupted;
    }
    void close() {
        if (opened) {
            send("AT+CIPCLOSE=0");
            expect("OK", 3000);
            opened = false;
        }
    }
    int write(const uint8_t* src, size_t len) {
        if (interrupted) {
            return -1;
        }
        size_t n = std::min<size_t>(len, 1460);
        send("AT+CIPSEND=0," + std::to_string(n));
        if (!expect(">")) {
            return -1;
        }
        if (port.write(src, n) != n) {
            return -1;
        }
        std::string result;
        unsigned sent = 0, accepted = 0;
        if (!wait("+CIPSEND:", result, 15000) || sscanf(result.c_str(), "+CIPSEND: 0,%u,%u", &sent, &accepted) != 2 || sent != n || accepted != n) {
            return -1;
        }
        return int(n);
    }
    int read(uint8_t* dst, size_t len) {
        if (interrupted) {
            return -1;
        }
        send("AT+CIPRXGET=4,0");
        unsigned pending = 0;
        std::string status;
        if (!wait("+CIPRXGET: 4,", status, 4000) || sscanf(status.c_str(), "+CIPRXGET: 4,0,%u", &pending) != 1 || !expect("OK")) {
            return -1;
        }
        if (!pending) {
            return 0;
        }
        size_t want = std::min<size_t>(std::min<size_t>(1024, len), pending);
        send("AT+CIPRXGET=2,0," + std::to_string(want));
        std::string line;
        unsigned got = 0, remaining = 0;
        if (!wait("+CIPRXGET: 2,", line, 4000) || sscanf(line.c_str(), "+CIPRXGET: 2,0,%u,%u", &got, &remaining) != 2 || got > want) {
            return -1;
        }
        uint32_t end = port.now() + 4000;
        for (unsigned i = 0; i < got;) {
            int c = port.read();
            if (c >= 0) {
                dst[i++] = uint8_t(c);
            } else if (int32_t(end - port.now()) <= 0) {
                return -1;
            } else {
                port.pause();
            }
        }
        return expect("OK") ? int(got) : -1;
    }
};
