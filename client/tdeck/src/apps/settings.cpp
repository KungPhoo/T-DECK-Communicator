#include "apps.hpp"
#include "app_runtime.hpp"
#include "../endpoint.hpp"
#include <cmath>

namespace client {

static std::string label(std::string key) {
    const auto& names = settingsPath == "/device.ini" ? translations : documentTranslations;
    key               = key.substr(0, key.find("__"));
    for (auto& r : names) {
        if (r.group == get("language") && r.key == key) {
            key = r.value;
            break;
        }
    }
    bool upper = true;
    for (char& c : key) {
        if (c == '_') {
            c     = ' ';
            upper = true;
        } else if (upper) {
            c     = toupper((unsigned char)c);
            upper = false;
        }
    }
    return key;
}
void settingsPage() {
    beginView(View::Settings);
    std::string group;
    for (auto& r :
         (settingsPath == "/device.ini" ? settings : documentSettings)) {
        if (group != r.group) {
            group = r.group;
            add('g', { label(group) });
        }
        auto pos         = r.key.find("__");
        std::string type = pos == r.key.npos ? "" : r.key.substr(pos + 2);
        char op          = type == "bool" ? 'b'
                         : type == "time" ? 't'
                         : type == "date" ? 'd'
                                          : 'i';
        field(op, label(r.key), r.group + "/" + r.key, r.value);
    }
    if (settingsPath == "/device.ini") {
        act("contacts", "Download contacts");
        br();
    }
    act("save", "Save settings");
    page.layout();
}

static bool savePending = false;
static Fields pendingValues;
static std::string pendingPath;

void finishPendingSettingsSave() {
    if (!savePending) {
        return;
    }
    if (view != View::Settings || settingsPath != pendingPath || page.values != pendingValues || editing) {
        savePending = false;
    } else if (!networkBusy()) {
        savePending = false;
        saveSettings();
    }
    if (!savePending) {
        pendingValues.clear();
    }
}

void saveSettings() {
    if (networkBusy()) {
        savePending   = true;
        pendingValues = page.values;
        pendingPath   = settingsPath;
        say("Settings save queued");
        return;
    }
    auto updated = settingsPath == "/device.ini" ? settings : documentSettings;
    for (auto& r : updated) {

        std::string v = page.values[r.group + "/" + r.key];
        if (r.key.find("__bool") != v.npos) {
            v = v.empty() ? "0" : "1";
        }
        if (v.find_first_of("\r\n") != v.npos) {
            say("Values must fit one line");
            return;
        }
        auto at = r.key.find("__int_");
        if (at != r.key.npos) {
            long lo, hi;
            char* end;
            long n = strtol(v.c_str(), &end, 10);
            if (sscanf(r.key.substr(at + 6).c_str(), "%ld_%ld", &lo, &hi) != 2 || v.empty() || *end || n < lo || n > hi) {
                say("Out of range: " + label(r.key));
                return;
            }
        }
        if (settingsPath == "/device.ini" && r.key == "endpoint" && endpointURL(v).empty()) {
            say("Enter an HTTPS server URL");
            return;
        }
        auto suffix      = r.key.find("__");
        std::string type = suffix == r.key.npos ? "" : r.key.substr(suffix + 2);
        if (type == "int" || type == "number" || type.rfind("number_", 0) == 0) {
            char* end    = nullptr;
            double value = strtod(v.c_str(), &end), lo, hi;
            if (v.empty() || *end || !std::isfinite(value) || (type == "int" && v.find_first_of(".eE") != v.npos) || (sscanf(type.c_str(), "number_%lf_%lf", &lo, &hi) == 2 && (value < lo || value > hi))) {
                say("Invalid number: " + label(r.key));
                return;
            }
        }
        if (type == "date" && !v.empty()) {
            int year, month, day;
            char tail;
            bool valid       = sscanf(v.c_str(), "%4d-%2d-%2d%c", &year, &month, &day, &tail) == 3 && v.size() == 10 && v[4] == '-' && v[7] == '-' && month >= 1 && month <= 12 && day >= 1;
            const int days[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
            if (valid) {
                int extra = month == 2 && year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
                valid     = day <= days[month - 1] + extra;
            }
            if (!valid) {
                say("Use YYYY-MM-DD");
                return;
            }
        }
        if (type == "time" && !v.empty()) {
            int h, m;
            char tail;
            if (v.size() != 5 || v[2] != ':' || sscanf(v.c_str(), "%2d:%2d%c", &h, &m, &tail) != 2 || h < 0 || h > 23 || m < 0 || m > 59) {
                say("Use HH:MM");
                return;
            }
        }
        r.value = v;
    }
    if (!disk::save(settingsPath, disk::serialize(updated))) {
        say("Settings write failed");
        return;
    }
    if (settingsPath != "/device.ini") {
        filesPage();
        say("");
        return;
    }
    std::string identity = get("endpoint") + "\n" + get("username");
    settings             = std::move(updated);
    if (identity != get("endpoint") + "\n" + get("username")) {
        clearSession();
    }
    ca.clear();
    applySettings();
    device();
    say("");
}

} // namespace client
