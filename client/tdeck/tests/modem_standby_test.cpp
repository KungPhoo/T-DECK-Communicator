#include "../src/phone/drivers/A7682EDriver.h"
#include <cassert>

class ModemPort : public AtTransport {
public:
    void write(const char* data, size_t size) override {
        if (size == 1 && data[0] == '\x1a') {
            input += failSubmit ? "+CMS ERROR: 304\r\n" : "+CMGS: 7\r\nOK\r\n";
            command.clear();
            return;
        }
        command.append(data, size);
        if (command.size() < 2 || command.substr(command.size() - 2) != "\r\n") {
            return;
        }
        command.resize(command.size() - 2);
        if (command.rfind("AT+CMGS=", 0) == 0) {
            input += "> ";
            command.clear();
            return;
        }
        if (command == "AT+CNETLIGHT=0" || command == "AT+CNETLIGHT=1") {
            assert(!dtr);
            ledWrites += command.back();
            if (rejectLed) {
                input += "ERROR\r\n";
                command.clear();
                return;
            }
        }
        if (command == "ATA") {
            input += "VOICE CALL: BEGIN\r\n";
        } else if (command == "AT+CMICGAIN?") {
            if (rejectMicGain) {
                input += "ERROR\r\n";
                command.clear();
                return;
            }
            input += "+CMICGAIN: " + std::to_string(micGain) + "\r\n";
        } else if (command.rfind("AT+CMICGAIN=", 0) == 0) {
            micGain = std::stoi(command.substr(12));
        } else if (command.rfind("AT+COUTGAIN=", 0) == 0) {
            speakerGain = std::stoi(command.substr(12));
        } else if (command == "AT+CREG?") {
            input += "+CREG: 0,1\r\n";
        } else if (command == "AT+CPIN?") {
            input += "+CPIN: READY\r\n";
        } else if (command == "AT+CPMS=\"SM\"") {
            sim = true;
        } else if (command == "AT+CPMS=\"ME\"") {
            sim = false;
        } else if (command == "AT+CMGR=7" && !sim && stored) {
            input += "+CMGR: 1,,22\r\n" + pdu + "\r\n";
        } else if (command.rfind("AT+CMGD=", 0) == 0) {
            assert(command == "AT+CMGD=7" && !sim && stored && committed);
            stored = false;
        } else if (command == "AT+CMGL=4") {
            if (!sim && stored) {
                input += "+CMGL: 7,1,,22\r\n" + pdu + "\r\n";
            }
            ++inboxScans;
        } else if (command == "AT+CPOF") {
            assert(!dtr);
            shutdownSent = true;
        }
        input += "OK\r\n";
        command.clear();
    }
    int read() override {
        if (input.empty()) {
            return -1;
        }
        char c = input.front();
        input.erase(0, 1);
        return c;
    }
    uint32_t now() override { return clock; }
    void power(bool) override { }
    void pwrkeyPulse() override { }
    void setAudioToModem(bool) override { }
    void setDtr(bool high) override { dtr = high; }
    std::string pdu = "00400491214300006221802143650008050003AA020182";
    bool sim = true, stored = false;
    static bool committed;
    std::string command, input;
    std::string ledWrites;
    bool rejectLed = false, failSubmit = false;
    bool rejectMicGain = false;
    int micGain = 4;
    int speakerGain = 4;
    unsigned inboxScans = 0;
    uint32_t clock = 0;
    bool dtr = false, shutdownSent = false;
};

bool ModemPort::committed    = false;
static unsigned received     = 0;
static bool storageAvailable = false;
static bool receive(const sms::Delivery& d) {
    ++received;
    assert(d.sender == "+1234" && d.total == 2 && d.sequence == 1 && d.units == "A");
    ModemPort::committed = storageAvailable;
    return storageAvailable;
}

int main() {
    ModemPort port;
    A7682EDriver modem(port);
    auto until = [&](auto condition) {
        for (int i = 0; i < 1000 && !condition(); ++i) {
            port.clock += 10;
            modem.poll();
        }
        assert(condition());
    };
    modem.begin();
    until([&] { return modem.canLendSerial(); });
    assert(port.speakerGain == 3 && modem.callVolume() == 3 && port.micGain == 1);
    until([&] { return port.ledWrites == "0" && modem.canLendSerial(); });
    assert(modem.netlightReport() == "AT+CNETLIGHT=0 OK");
    modem.setReceiveSink(receive);
    port.stored = true;
    port.input += "+CMTI: \"ME\",7\r\n";
    until([&] { return received == 1; });
    assert(port.stored);
    storageAvailable = true;
    port.clock += 60010;
    until([&] { return !port.stored; });
    assert(received == 2);
    assert(modem.sendSms("+123456", std::string(200, 'a')));
    auto first = modem.lastQueuedSms();
    assert(modem.smsQueued(first) && modem.lastSentSms() != first);
    until([&] { return !modem.smsQueued(first); });
    assert(modem.lastSentSms() == first);
    port.failSubmit = true;
    assert(modem.sendSms("+123456", "test"));
    auto second = modem.lastQueuedSms();
    assert(first != second);
    until([&] { return !modem.smsQueued(second); });
    SmsFailure failure;
    assert(modem.pollSendFailure(failure) && modem.lastSentSms() == first);
    modem.setNotificationLed(true);
    until([&] { return port.ledWrites == "01" && modem.canLendSerial(); });
    modem.sleep();
    modem.poll();
    modem.wake(); // An unlock arrived before CSCLK's acknowledgement.
    modem.poll();
    assert(!port.dtr);

    auto sleep = [&] {
        modem.sleep();
        until([&] { return modem.inRegisteredSleep(); });
        assert(port.dtr && modem.packetAvailable() && !modem.canLendSerial());
    };
    sleep();
    modem.setNotificationLed(false);
    for (int i = 0; i < 10; ++i) {
        modem.poll();
    }
    assert(port.ledWrites == "01" && port.dtr);
    port.rejectLed = true;
    modem.wake();
    until([&] { return modem.canLendSerial(); });
    assert(!port.dtr && port.ledWrites == "010");
    assert(modem.netlightReport() == "AT+CNETLIGHT=0 ERROR");
    modem.setNotificationLed(true);
    sleep();
    assert(port.ledWrites == "010");
    unsigned scans = port.inboxScans;
    modem.wakeForRing();
    until([&] { return modem.canLendSerial(); });
    assert(port.inboxScans > scans);

    sleep();
    modem.wakeForRing();
    port.input += "RING\r\n+CLIP: \"+4912345\",145\r\n";
    CallEvent event;
    bool incoming = false;
    until([&] {
        incoming = incoming || (modem.pollCallEvent(event) && event.type == CallEventType::Incoming);
        return incoming;
    });
    assert(event.phone == "+4912345");
    port.input += "NO CARRIER\r\n";
    until([&] { return modem.canLendSerial(); });
    assert(modem.pollCallEvent(event) && event.type == CallEventType::Missed && event.phone == "+4912345");
    assert(!modem.pollCallEvent(event));

    port.input += "RING\r\n+CLIP: \"+4912345\",145\r\n";
    until([&] { return modem.state() == ModemState::RingingIn; });
    assert(modem.answer());
    until([&] { return modem.state() == ModemState::InCall; });
    modem.readMicrophoneGain();
    assert(modem.microphoneGainBusy());
    until([&] { return !modem.microphoneGainBusy(); });
    assert(modem.microphoneGain() == 1);
    modem.setMicrophoneGain(2);
    until([&] { return !modem.microphoneGainBusy(); });
    assert(port.micGain == 2 && modem.microphoneGain() == 2);
    port.rejectMicGain = true;
    modem.readMicrophoneGain();
    until([&] { return !modem.microphoneGainBusy(); });
    assert(modem.microphoneGain() == -1);
    modem.setMicrophoneGain(3);
    assert(!modem.microphoneGainBusy() && port.micGain == 2);
    port.input += "NO CARRIER\r\n";
    until([&] { return modem.canLendSerial(); });
    sleep();
    modem.shutdown();
    until([&] { return port.shutdownSent; });
}
