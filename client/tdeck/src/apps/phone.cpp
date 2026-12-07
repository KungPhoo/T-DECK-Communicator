#include "apps.hpp"
#include "app_runtime.hpp"
#include "../board.hpp"

namespace client {

static uint32_t pendingSubmission = 0;
static std::string submittedNumber, submittedBody;

void finishSmsSubmission() {
    if (!pendingSubmission) {
        return;
    }
    if (hw.modem.lastSentSms() == pendingSubmission) {
        if (view == View::Sms && !editing && modal.empty() && page.values["number"] == submittedNumber && page.values["body"] == submittedBody) {
            device();
        }
    } else if (hw.modem.smsQueued(pendingSubmission)) {
        return;
    }
    pendingSubmission = 0;
    submittedNumber.clear();
    submittedBody.clear();
}

void smsPage(std::string number) {
    pendingSubmission = 0;
    beginView(View::Sms);
    add('g', { "Phone" });
    field('i', "Number", "number", number);
    field('I', "Message", "body", "");
    act("sendSms", "Send SMS");
    act("dial", "Call");
    page.layout();
}

static std::string plain(std::string s) {
    for (char& c : s) {
        if ((unsigned char)c < 32) {
            c = ' ';
        }
    }
    return s;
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
static std::string randomId() {
    char s[33];
    snprintf(s, sizeof(s), "%08lx%08lx%08lx%08lx", (unsigned long)esp_random(),
             (unsigned long)esp_random(), (unsigned long)esp_random(),
             (unsigned long)esp_random());
    return s;
}
static SmsMessage pendingSms;
bool haveSms = false;
void inbox() {
    if (!haveSms) {
        haveSms = hw.modem.pollSms(pendingSms);
    }
    if (!haveSms) {
        return;
    }
    std::string id   = randomId(),
                data = "[message]\nid=" + id + "\nprotocol=sms\nsender=" + plain(pendingSms.phone) + "\ntimestamp=" + std::to_string(pendingSms.timestamp) + "\n\n[body]\n" + pendingSms.body;
    if (disk::save("/incomming/" + id + ".ini", data)) {
        haveSms = false;
        flashMessage();
    } else {
        say("Cannot store incoming SMS");
    }
}
void queues() {
    if (mode != Mode::Normal || !modal.empty() || editing || incomingCall || activeCall || kbdLocked || networkBusy() || !sdOK) {
        return;
    }
    const bool composing = view == View::Sms && (!page.values["number"].empty() || !page.values["body"].empty());
    std::string n        = composing ? "" : firstFile("/incomming"), data;
    if (!n.empty()) {
        std::string p = "/incomming/" + n;
        if (!disk::read(p, data, 32768)) {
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
        std::string dest  = get("endpoint") + "\naccount=" + get("username") + "\nroom=@sms";
        std::string clean = data.substr(0, at) + "\nendpoint=" + dest + "\n[body]\n" + plain(data.substr(at + 8));
        dialog(
            std::string("Save to your SMS room?\n") + data.substr(at + 8),
            [p, n, clean, phone]() {
                if (disk::save("/outgoing/" + n, clean) && SD.remove(p.c_str())) {
                    smsPage(phone);
                } else {
                    say("Queue write failed");
                }
            },
            [p, phone]() {
                if (SD.remove(p.c_str())) {
                    smsPage(phone);
                } else {
                    say("Delete failed");
                }
            });
        return;
    }
    if (negotiatedSmsRoom.empty() || token.empty() || !networkReady()) {
        return;
    }
    std::string expected = "\nendpoint=" + get("endpoint") + "\naccount=" + get("username") + "\nroom=";
    size_t binding = 0, body = 0, sender = 0;
    n = firstFile("/outgoing", [&](const std::string& candidate) {
        auto path = "/outgoing/" + candidate;
        if (!disk::read(path, data, 32768)) {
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
    dialog(title + " " + number + "?", [number, body, target]() {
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
    });
}

} // namespace client
