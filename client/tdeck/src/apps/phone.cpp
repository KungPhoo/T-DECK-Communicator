#include "apps.hpp"
#include "app_runtime.hpp"
#include "../board.hpp"
#include <esp_system.h>
#include <ctime>

namespace client {

static uint32_t pendingSubmission = 0;
static std::string submittedNumber, submittedBody;

void finishSmsSubmission() {
    if (!pendingSubmission) {
        return;
    }
    if (hw.modem.lastSentSms() == pendingSubmission) {
        if (view == View::Sms && !editing && !dialogShowing() && page.values["number"] == submittedNumber && page.values["body"] == submittedBody) {
            device();
        }
    } else if (hw.modem.smsQueued(pendingSubmission)) {
        return;
    }
    pendingSubmission = 0;
    submittedNumber.clear();
    submittedBody.clear();
}

void layoutPhone() {
    auto& number = page.values["number"];
    if (number.empty()) {
        page.layout();
        return;
    }
    auto label = phoneLabel(number);
    number.swap(label);
    page.layout();
    number.swap(label);
}

void smsPage(std::string number) {
    pendingSubmission = 0;
    pushView(View::Sms);
    add('g', { "SMS" });
    field('i', "Number", "number", number);
    field('I', "Message", "body", "");
    act("sendSms", "Send SMS");
    layoutPhone();
}

void callPage(std::string number) {
    pushView(View::Call);
    add('g', { "Calls" });
    field('i', "Number", "number", number);
    act("dial", "Call");
    layoutPhone();
}

static std::string plain(std::string s) {
    for (char& c : s) {
        if ((unsigned char)c < 32) {
            c = ' ';
        }
    }
    return s;
}
void saveMissedCall(const std::string& number) {
    uint8_t bytes[16];
    esp_fill_random(bytes, sizeof(bytes));
    const char* hex = "0123456789abcdef";
    std::string id;
    for (auto byte : bytes) {
        id += hex[byte >> 4];
        id += hex[byte & 15];
    }
    const auto now = time(nullptr);
    
    std::string record = "[message]\nid=" + id + "\nprotocol=missed_call\nsender=" + plain(number)
                       + "\ntimestamp=" + std::to_string(now) + "\n\n[body]\nMissed call";
    if (!sdOK || !disk::save("/incomming/" + id + ".ini", record)) {
        say("Missed call save failed");
        return;
    }
    flashMessage(true);
    say("Missed call " + phoneLabel(number));
}

static void showMissedCall(const std::string& path, const std::string& phone, const std::string& header) {
    std::string text = "Missed call\n" + phoneLabel(phone);
    auto pos = header.find("\ntimestamp=");
    if (pos != header.npos) {
        time_t stamp = strtoll(header.c_str() + pos + 11, nullptr, 10);
        struct tm local {};
        char date[24];
        if (stamp > 1672531200 && localtime_r(&stamp, &local) && strftime(date, sizeof(date), "%Y-%m-%d %H:%M", &local)) {
            text += std::string("\n") + date;
        }
    }
    auto dismiss = [path]() {
        if (!SD.remove(path.c_str())) {
            say("Delete failed");
            return false;
        }
        return true;
    };
    showDialog(text, { { "Phone", [dismiss, phone]() {
        if (dismiss()) {
            callPage(phone);
        }
    } }, { "Dismiss", dismiss } }, 0, 1);
}

static std::string
firstFile(const char* dir,
          const std::function<bool(const std::string&)>& eligible = { }) {
    File root = SD.open(dir);
    for (File f = root.openNextFile(); f; f = root.openNextFile()) {
        std::string n = f.name();
        if (!f.isDirectory() && n.size() == 36 && n.substr(32) == ".ini" && n.substr(0, 32).find_first_not_of("0123456789abcdef") == n.npos && (!eligible || eligible(n))) {
            return n;
        }
    }
    return { };
}
void queues() {
    if (mode != Mode::Normal || dialogShowing() || editing || incomingCall || activeCall || kbdLocked || networkBusy() || !sdOK) {
        return;
    }
    const bool composing = view == View::Sms && (!page.values["number"].empty() || !page.values["body"].empty());
    std::string n        = composing ? "" : firstFile("/incomming"), data;
    if (!n.empty()) {
        std::string p = "/incomming/" + n;
        if (!disk::read(p, data, 131072)) {
            return;
        }
        auto at = data.find("\n[body]\n");
        if (at == data.npos) {
            say("Invalid SMS file");
            return;
        }
        auto sender = data.find("\nsender=");
        std::string phone;
        if (sender != data.npos && sender < at) {
            sender += 8;
            phone = data.substr(sender, data.find('\n', sender) - sender);
        }

        // show missed call as if it was an SMS
        // if (data.find("\nprotocol=missed_call\n") < at) {
        //     showMissedCall(p, phone, data.substr(0, at));
        //     return;
        // }
        std::string dest  = get("endpoint") + "\naccount=" + get("username") + "\nroom=@sms";
        std::string clean = data.substr(0, at) + "\nendpoint=" + dest + "\n[body]\n" + plain(data.substr(at + 8));
        showDialog(
            std::string("Save to your SMS room?\n") + phoneLabel(phone) + "\n" + data.substr(at + 8),
            { { "Save", [p, n, clean, phone]() {
                if (disk::save("/outgoing/" + n, clean) && SD.remove(p.c_str())) {
                    smsPage(phone);
                } else {
                    say("Queue write failed");
                }
            } },
            { "Delete", [p, phone]() {
                if (SD.remove(p.c_str())) {
                    smsPage(phone);
                } else {
                    say("Delete failed");
                }
            } } }, 0, 1);
        return;
    }
    if (negotiatedSmsRoom.empty() || token.empty() || !networkReady()) {
        return;
    }
    std::string expected = "\nendpoint=" + get("endpoint") + "\naccount=" + get("username") + "\nroom=";
    size_t binding = 0, body = 0, sender = 0;
    n = firstFile("/outgoing", [&](const std::string& candidate) {
        auto path = "/outgoing/" + candidate;
        if (!disk::read(path, data, 131072)) {
            return false;
        }
        body   = data.find("\n[body]\n");
        sender = data.find("\nsender=");
        if (body == data.npos || sender >= body) {
            return false;
        }
        binding = data.rfind(expected, body);
        return binding != data.npos && binding + expected.size() <= body;
    });
    if (n.empty()) {
        return;
    }
    outFile          = "/outgoing/" + n;
    std::string room = data.substr(binding + expected.size(), body - binding - expected.size());
    if (room != "@sms" && room != negotiatedSmsRoom) {
        if (room.empty() || room.find_first_not_of("0123456789") != room.npos) {
            say("Invalid SMS destination");
            return;
        }
        std::string migrated = data.substr(0, binding + expected.size()) + "@sms" + data.substr(body);
        dialog("Move queued SMS from room " + room + " to your SMS room?",
               [path = outFile, migrated]() {
                   if (!disk::save(path, migrated)) {
                       say("SMS queue write failed");
                   }
               });
        return;
    }
    sender += 8;
    std::string phone = data.substr(sender, data.find('\n', sender) - sender);
    startRequest(Job::Forward, {
                                   { "route", "op=sms_import" },
                                   { "room_id", negotiatedSmsRoom },
                                   { "title", "SMS " + phone },
                                   { "body", data.substr(body + 8) },
                                   { "sms_receipt", n.substr(0, 32) }
    });
}

void phoneAction(const std::string& target, const std::string& title) {
    std::string number = page.values["number"], body = page.values["body"];
    auto submit = [number, body, target]() {
        if (target == "dial") {
            stopMusic();
            say(hw.modem.dial(number) ? "Dialing" : "Call unavailable");
        } else {
            if (pendingSubmission && number == submittedNumber && body == submittedBody) {
                say("Sending SMS");
            } else if (hw.modem.sendSms(number, body)) {
                pendingSubmission = hw.modem.lastQueuedSms();
                submittedNumber   = number;
                submittedBody     = body;
                say("Sending SMS");
            } else {
                say("SMS unavailable");
            }
        }
    };
    if (target == "sendSms" && get("confirm_submit") == "0") {
        submit();
    } else {
        dialog(title + " " + phoneLabel(number) + "?", std::move(submit));
    }
}

} // namespace client
