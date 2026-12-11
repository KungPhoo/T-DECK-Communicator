#include "apps.hpp"
#include "app_runtime.hpp"
#include "../board.hpp"

namespace client {

void webHome() {
    ca.clear();
    autoOpen = false;
    if (token.empty()) {
        startRequest(Job::Login, {
                                     {       "op",         "login" },
                                     {     "user", get("username") },
                                     { "password", get("password") }
        });
    } else {
        startRequest(Job::Page, {
                                    { "op", "open" }
        });
    }
}

void webAction(const std::string& target, const std::string& title) {
    if (target.rfind("tel:", 0) == 0 || target.rfind("sms:", 0) == 0) {
        auto number = target.substr(4);
        bool dial   = target[0] == 't';
        dialog((dial ? "Dial " : "Compose SMS to ") + phoneLabel(number) + "?",
               [number, dial]() {
                   if (dial) {
                       stopMusic();
                       say(hw.modem.dial(number) ? "Dialing" : "Call unavailable");
                   } else {
                       smsPage(number);
                   }
               });
        return;
    }
    auto send = [target]() {
        Fields f   = page.values;
        f["route"] = target;
        startRequest(Job::Page, std::move(f));
    };
    if (enabled("confirm_submit")) {
        dialog(title + "?", send);
    } else {
        send();
    }
}

} // namespace client
