#include "../src/packet_socket.hpp"
#include "../src/transport_choice.hpp"
#include <cassert>
#include <deque>
#include <iostream>
#include <utility>
struct FakePort {
    std::deque<std::pair<std::string, std::string>> script;
    std::string input;
    uint32_t clock = 0;
    void expect(std::string sent, std::string reply) {
        script.emplace_back(std::move(sent), std::move(reply));
    }
    size_t write(const uint8_t* src, size_t len) {
        if (!script.empty() && script.front().first != std::string((const char*)src, len)) {
            std::cerr << "Expected [" << script.front().first << "] got ["
                      << std::string((const char*)src, len) << "]\n";
        }
        assert(!script.empty() && script.front().first == std::string((const char*)src, len));
        input += script.front().second;
        script.pop_front();
        return len;
    }
    int read() {
        if (input.empty()) {
            return -1;
        }
        int c = uint8_t(input.front());
        input.erase(0, 1);
        return c;
    }
    uint32_t now() { return clock; }
    void pause() { ++clock; }
};
int main() {
    static_assert(selectTransport(true, true, false) == Transport::Wifi);
    static_assert(selectTransport(false, true, false) == Transport::Cellular);
    static_assert(selectTransport(true, true, true) == Transport::Cellular);
    static_assert(selectTransport(true, false, true) == Transport::Wifi);
    static_assert(selectTransport(false, false, false) == Transport::Offline);
    FakePort port;
    std::vector<std::string> events;
    PacketSocket<FakePort> sock(port, events);
    assert(!sock.open("bad\"host", 443));
    port.expect("AT+NETOPEN?\r", "+NETOPEN: 0\r\nOK\r\n");
    port.expect("AT+CIPMODE=0\r", "OK\r\n");
    port.expect("AT+CSOCKSETPN=1\r", "OK\r\n");
    port.expect("AT+NETOPEN\r", "OK\r\n+NETOPEN: 0\r\n");
    port.expect("AT+CIPRXGET=1\r", "OK\r\n");
    port.expect("AT+CIPOPEN=0,\"TCP\",\"example.org\",443\r",
                "OK\r\n+CIPOPEN: 0,0\r\n");
    assert(sock.open("example.org", 443));
    const std::string data("\0\r\nRING\r\n", 9);
    port.expect("AT+CIPSEND=0,9\r", "> ");
    port.expect(data, "\r\n+CIPSEND: 0,9,9\r\n");
    assert(sock.write((const uint8_t*)data.data(), data.size()) == 9);
    port.expect("AT+CIPRXGET=4,0\r",
                "+CMTI: \"SM\",2\r\n+CIPRXGET: 4,0,9\r\nOK\r\n");
    port.expect("AT+CIPRXGET=2,0,9\r",
                "+CIPRXGET: 2,0,9,0\r\n" + data + "\r\nOK\r\n");
    uint8_t buf[20];
    assert(sock.read(buf, sizeof(buf)) == 9);
    assert(std::string((char*)buf, 9) == data && events.size() == 1);
    port.expect("AT+CIPRXGET=4,0\r", "RING\r\n+CIPRXGET: 4,0,0\r\nOK\r\n");
    assert(sock.read(buf, sizeof(buf)) == 0);
    assert(sock.read(buf, sizeof(buf)) < 0 && events.back() == "RING");
    port.expect("AT+CIPCLOSE=0\r", "OK\r\n");
    sock.close();
    assert(port.script.empty());
    std::cout << "Packet socket and transport checks passed\n";
}
