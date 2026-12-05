#include "board.hpp"
#include "board/PinMap.h"
#include "music.hpp"
#include "lock_screen.hpp"
#include "network.hpp"
#include "http_message.hpp"
#include "reader.hpp"
#include "terminal.hpp"
#include "usb_drive.hpp"
#include "transport_choice.hpp"
#include <Arduino.h>
#include <ArduinoJson.h>
#include <BLEDevice.h>
#include <Preferences.h>
#include <WiFi.h>
#include <cmath>
#include <driver/gpio.h>
#include <esp_sleep.h>
#include <esp_heap_caps.h>
#include <mbedtls/x509_crt.h>
#include <time.h>
using namespace term;


namespace {
Hardware hw;
Preferences prefs;
Music music;
Page page;
Editor editor;
Reader reader;
Keyboard keyboard;
disk::Ini settings, translations;
enum class View { Device,
                  Web,
                  Settings,
                  Files,
                  Reader,
                  Sms,
                  Modes,
                  Info };
enum class Job { Login,
                 Page,
                 Poll,
                 Sync,
                 Forward };
View view = View::Device;
Job job;
std::unique_ptr<Request> request;
std::string token, userId, revision, ca, notice, filename, folder = "/",
                                                           outFile;
std::vector<std::string> files, infoRows;
Text lockedText;
size_t selected = 0, editTop = 0;
bool dirty = true, kbdLocked = false, editing = false, secret = false,
     choosing = false, sdOK = false, configured = false;
std::string negotiatedSmsRoom;
bool homePollPending = false;
bool autoOpen  = true;
bool wasOnline = false, btOn = false, charging = false;
enum class Mode : uint8_t { Normal,
                            Bedtime,
                            Quiet };
Mode mode = Mode::Normal;
bool radiosAllowed() { return mode != Mode::Bedtime; }
bool quiet() { return mode == Mode::Quiet; }
uint32_t lightDuration = 0, keyboardDuration = 0, flashAt = 0, pollInterval = 15000;
uint8_t frontDuty = 80, keyboardDuty = 80;
bool lightsActivated = false, notificationPending = false;
enum class AudioUse { Playlist,
                      Notification,
                      Ringtone };
AudioUse audioUse   = AudioUse::Playlist;
bool resumePlaylist = false;
bool flashing = false, restartModem = false;
std::vector<uint64_t> unreadIds;
bool enabled(const char* key);
void flashMessage() {
    flashAt  = millis();
    flashing = true;
    notificationPending = !quiet() && !enabled("mute");
}
int lastMinute = -1;
int editId = -1, unread = 0, battery = -1;
uint32_t lastInput = 0, lastPoll = 0, lastStats = 0, lastQueue = 0;
std::string editTitle, modal, caller, settingsPath             = "/device.ini";
disk::Ini documentSettings, documentTranslations;
bool incomingCall = false, activeCall = false, callMinimized = false;
bool callVisible() { return (incomingCall || activeCall) && !callMinimized; }
std::function<void()> yes, no;
size_t dialogOffset = 0, dialogNext = 0;
const int dialogButtonRow = footer - 2;
std::vector<std::string> playlist;
size_t track = 0;
std::string get(const std::string& name) {
    for (auto& r : settings) {
        if (r.key.substr(0, r.key.find("__")) == name) {
            return r.value;
        }
    }
    return { };
}
bool enabled(const char* key) { return get(key) == "1"; }
std::string httpDetails;
void say(std::string s) {
    httpDetails.clear();
    notice = std::move(s);
    dirty  = true;
}
void dialog(std::string title, std::function<void()> confirm,
            std::function<void()> cancel = { }) {
    dialogOffset = dialogNext = 0;
    modal                     = std::move(title);
    yes                       = std::move(confirm);
    no                        = std::move(cancel);
    dirty                     = true;
}
void decide(bool accept) {
    notice.clear();
    auto cb = accept ? std::move(yes) : std::move(no);
    yes     = { };
    no      = { };
    modal.clear();
    if (cb) {
        cb();
    }
    dirty = true;
}
void beginView(View v) {
    static bool firstView = true;
    if (firstView || v != view || v == View::Web) {
        firstView = false;
        hw.display.onViewChange(enabled("view_refresh_only"));
    }
    homePollPending = v == View::Device;
    view    = v;
    page    = Page { };
    editing = choosing = false;
    modal.clear();
    yes = { };
    no  = { };
    notice.clear();
    dirty = true;
    keyboard.untoggleAllKeys();
}
void add(char op, std::initializer_list<std::string> args) {
    page.records.push_back({ op, args });
    if (op != 'g' && op != 'h') {
        page.records.push_back({ 'n', { } });
    }
}
void act(std::string id, std::string label) { add('a', { id, label }); }
void field(char op, std::string label, std::string name, std::string value) {
    add(op, { label, name, value });
    if (op != 'b' || value == "1") {
        page.values[name] = value;
    }
}
void device() {
    beginView(View::Device);
    add('g', { "Communicator" });
    act("web", "Open server");
    act("settings", "Device settings");
    act("files", "Documents");
    act("sms", "SMS and calls");
    act("modes", "Modes");
    act("usb", "USB drive");
    act("info", "Info");
    page.layout();
}
std::string label(std::string key) {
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
    act("save", "Save settings");
    page.layout();
}
void smsPage(std::string number = { }) {
    beginView(View::Sms);
    add('g', { "Phone" });
    field('i', "Number", "number", number);
    field('I', "Message", "body", "");
    act("sendSms", "Send SMS");
    act("dial", "Call");
    page.layout();
}
void modesPage() {
    beginView(View::Modes);
    add('g', { "Modes" });
    const char* names[] = { "Normal", "Bedtime", "Do not disturb" };
    for (int i = 0; i < 3; ++i) {
        act("mode" + std::to_string(i),
            std::string(int(mode) == i ? " ▶" : "  ") + names[i]);
    }
    act("poweroff", "  Power off");
    page.layout();
}
void stopMusic();
unsigned settingNumber(const char* name, unsigned fallback, unsigned minimum, unsigned maximum) {
    auto value  = get(name);
    char* end   = nullptr;
    long parsed = strtol(value.c_str(), &end, 10);
    if (value.empty() || *end || parsed < long(minimum) || parsed > long(maximum)) {
        return fallback;
    }
    return unsigned(parsed);
}
bool always80MHz         = false;
bool radiosPaused        = false;
bool waitingForWifi      = false;
uint32_t wifiWindowStart = 0;
bool wifiWindowFailed    = false;
uint32_t modemActivity   = 0;

void configureWifi(bool on) {
    if (!on) {
        WiFi.mode(WIFI_OFF);
        return;
    }
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    if (!get("ssid").empty()) {
        WiFi.begin(get("ssid").c_str(), get("wifi_password").c_str());
    }
}

void configureBluetooth(bool on) {
    if (btOn == on) {
        return;
    }
    btOn = on;
    if (on) {
        BLEDevice::init("Communicator");
    } else {
        BLEDevice::deinit(false);
    }
}

void setIdleClock(bool idle);
void applySettings() {
    always80MHz = enabled("always_80_mhz");
    setIdleClock(false);
    lightDuration    = settingNumber("backlight_seconds", 15, 0, 600) * 1000;
    keyboardDuration = settingNumber("keyboard_seconds", 10, 0, 600) * 1000;
    frontDuty        = (settingNumber("frontlight_percent", 31, 0, 100) * 255 + 50) / 100;
    keyboardDuty     = (settingNumber("keyboard_percent", 31, 0, 100) * 255 + 50) / 100;
    pollInterval     = settingNumber("poll_seconds", 15, 0, 86400) * 1000;
    hw.modem.setApn(get("apn"));
    if (enabled("mute") || (quiet() && audioUse != AudioUse::Playlist)) {
        notificationPending = resumePlaylist = false;
        stopMusic();
    }
    keyboard.german = get("language") == "de";
    configureWifi(!radiosPaused && radiosAllowed() && enabled("wifi"));
    if (radiosAllowed() && enabled("cellular")) {
        restartModem = hw.modem.shuttingDown();
        hw.modem.begin();
    } else {
        restartModem = false;
        hw.modem.shutdown();
    }
    hw.io.set(board::leg::kRadioPower, (radiosAllowed() && enabled("lora")));
    hw.io.set(board::leg::kGnssPower, (radiosAllowed() && enabled("gps")));
    hw.io.set(board::leg::kMotionRail, enabled("gyroscope"));
    configureBluetooth(!radiosPaused && radiosAllowed() && enabled("bluetooth"));
    hw.transport.muteCalls(quiet() || enabled("mute"));
    hw.modem.setMicrophone(enabled("microphone"));
    hw.modem.setCallVolume((quiet() || enabled("mute")) ? 0 : 4);
}
void filesPage();
void saveSettings() {
    if (request) {
        say("Network request in progress");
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
        prefs.remove("token");
        prefs.remove("userId");
        token.clear();
        unreadIds.clear();
        negotiatedSmsRoom.clear();
        userId.clear();
        revision.clear();
    }
    ca.clear();
    applySettings();
    device();
    say("");
}
std::string childPath(const std::string& name) {
    return folder == "/" ? folder + name : folder + "/" + name;
}
constexpr size_t fileRows = height - 2;
size_t fileTop() { return selected / fileRows * fileRows; }
void filesPage() {
    beginView(View::Files);
    files.clear();
    File dir = SD.open(folder.c_str());
    if (!dir || !dir.isDirectory()) {
        say("Cannot open folder on SD");
        return;
    }
    for (File f = dir.openNextFile(); f && files.size() < 512;
         f      = dir.openNextFile()) {
        std::string n = f.name();
        if (n != "." && n != ".." && disk::basenameOK(n)) {
            files.push_back(n + (f.isDirectory() ? "/" : ""));
        }
    }
    std::sort(files.begin(), files.end());
    if (folder != "/") {
        files.insert(files.begin(), "..");
    }
    if (selected >= files.size()) {
        selected = 0;
    }
}
bool audioFile(const std::string& s) {
    auto p = s.rfind('.');
    if (p == s.npos) {
        return false;
    }
    auto e = s.substr(p);
    for (auto& c : e) {
        c = tolower(c);
    }
    return e == ".mp3" || e == ".wav";
}
void stopMusic() {
    if (music.decoder) {
        music.stop();
        hw.io.set(board::leg::kAmplifier, false);
    }
}
void play() {
    resumePlaylist = false;
    audioUse       = AudioUse::Playlist;
    if (track >= playlist.size()) {
        stopMusic();
        say("");
        return;
    }
    std::string p = playlist[track];
    auto ext      = p.substr(p.rfind('.'));
    for (char& c : ext) {
        c = tolower(c);
    }
    if (activeCall || incomingCall || enabled("mute") || !music.start(p, ext == ".mp3")) {
        stopMusic();
        say("Audio unavailable");
        return;
    }
    hw.io.set(board::leg::kAudioSelect, false);
    hw.io.set(board::leg::kAmplifier, true);
    if (view == View::Files) {
        auto entry = std::find_if(files.begin(), files.end(), [&](const auto& name) {
            return childPath(name) == p;
        });
        if (entry != files.end()) {
            selected = entry - files.begin();
        }
    }
    say("Playing " + p);
}
bool startAlert(AudioUse use) {
    if (quiet() || enabled("mute") || activeCall) {
        return false;
    }
    const char* path = use == AudioUse::Ringtone ? "/ringtone.wav" : "/notification.wav";
    if (!disk::exists(path)) {
        return false;
    }
    if (music.decoder && audioUse == AudioUse::Playlist) {
        resumePlaylist = true;
    }
    stopMusic();
    if (!music.start(path, false)) {
        return false;
    }
    audioUse = use;
    hw.io.set(board::leg::kAudioSelect, false);
    hw.io.set(board::leg::kAmplifier, true);
    return true;
}
void stopRing() {
    if (audioUse == AudioUse::Ringtone) {
        stopMusic();
        audioUse = AudioUse::Playlist;
        hw.transport.restoreCallAudio();
    }
}
void startEdit(int id, std::string title, std::string value, bool multi,
               bool hide = false) {
    Editor next;
    if (!decode(value, next.text)) {
        say("Invalid UTF-8");
        return;
    }
    if (next.text.size() > 1048576) {
        say("Editor limit exceeded");
        return;
    }
    next.multi = multi;
    editor     = std::move(next);
    editId     = id;
    editTitle  = title;
    secret     = hide && !enabled("show_passwords");
    editing    = true;
    notice.clear();
    dirty = true;
}
void parentFolder() {
    auto split = folder.rfind('/');
    auto child = folder.substr(split + 1) + "/";
    folder.resize(std::max<size_t>(1, split));
    selected = 0;
    filesPage();
    auto entry = std::find(files.begin(), files.end(), child);
    if (entry != files.end()) {
        selected = entry - files.begin();
    }
}
void openFile(bool edit) {
    if (files.empty()) {
        return;
    }
    auto name        = files[selected];
    if (name == "..") {
        if (!edit) {
            parentFolder();
        }
        return;
    }
    std::string path = childPath(name);
    if (name.back() == '/') {
        if (edit) {
            return;
        }
        folder   = path.substr(0, path.size() - 1);
        selected = 0;
        filesPage();
        return;
    }
    if (!edit && name.size() > 4 && name.substr(name.size() - 4) == ".ini") {
        std::string contents;
        if (!disk::read(path, contents, 16384)) {
            say("INI file too large or unreadable");
            return;
        }
        documentSettings = disk::parse(contents);
        documentTranslations.clear();
        if (disk::read(path + ".tra", contents, 16384)) {
            documentTranslations = disk::parse(contents);
        }
        settingsPath = path;
        settingsPage();
        return;
    }
    if (audioFile(name) && !edit) {
        playlist.clear();
        for (size_t i = selected; i < files.size(); ++i) {
            if (audioFile(files[i])) {
                playlist.push_back(childPath(files[i]));
            }
        }
        track = 0;
        play();
        return;
    }
    if (edit) {
        Editor next;
        bool trimmed = false;
        if (!disk::readText(path, next.text, trimmed)) {
            say("Cannot open UTF-8 editor");
            return;
        }
        next.multi = true;
        editor     = std::move(next);
        filename   = path;
        editId     = -2;
        editTitle  = name;
        editing    = true;
        secret     = false;
        dirty      = true;
        if (trimmed) {
            say("Trimmed to 1M characters");
        }
        return;
    }
    if (!reader.open(path)) {
        say("Cannot read UTF-8 text or save position");
        return;
    }
    beginView(View::Reader);
}
void commitEdit() {
    if (editId == -2) {
        if (!disk::saveText(filename, editor.text)) {
            say("Save failed");
            return;
        }
        editor = Editor { };
        filesPage();
        return;
    }
    if (view == View::Web && editor.text.size() > 32000) {
        say("Server limit: 32000 characters");
        return;
    }
    auto v = encode(editor.text);
    if (editId == -1) {
        if (!disk::basenameOK(v) || disk::exists(childPath(v))) {
            say("Use a new ASCII filename");
            return;
        }
        if (!disk::save(childPath(v), "")) {
            say("Create failed");
            return;
        }
        filesPage();

    } else {
        auto& r = page.records[editId];
        notice.clear();
        page.values[r.args[1]] = v;
        page.layout();
        editing = false;
        keyboard.untoggleAllKeys();
    }
    editor = Editor { };
    dirty  = true;
}
bool dataReady() {
    return (radiosAllowed() && enabled("cellular")) && hw.modem.packetAvailable();
}
uint32_t wifiRetryAt = 0;
bool wifiCooling     = false;
bool networkReady() {
    if (!radiosAllowed()) {
        return false;
    }
    return selectTransport(WiFi.status() == WL_CONNECTED, dataReady(), false) != Transport::Offline;
}
constexpr uint32_t idleClockDelayMs = 30000;
void setIdleClock(bool idle) {
    constexpr uint32_t activeMHz = F_CPU / 1000000;
    static uint32_t currentMHz   = getCpuFrequencyMhz();
    static uint32_t retryAt      = 0;
    static bool retryPending     = false;
    const uint32_t targetMHz     = (always80MHz || idle) ? 80 : activeMHz;
    if (currentMHz == targetMHz || (retryPending && int32_t(millis() - retryAt) < 0)) {
        return;
    }
    if (setCpuFrequencyMhz(targetMHz)) {
        currentMHz   = targetMHz;
        retryPending = false;
    } else {
        retryPending = true;
        retryAt      = millis() + 5000;
        Serial.printf("CPU clock change to %u MHz failed\n", unsigned(targetMHz));
    }
}
void dispatchRequest() {
    if (!request || request->started || request->done.load()) {
        return;
    }
    if (request->cellular && !hw.modem.canLendSerial()) {
        hw.modem.wake();
        if (!dataReady() || millis() - request->queuedAt > 15000) {
            request->reply.error = "Cellular data unavailable or modem busy";
            request->done.store(true);
        }
        return;
    }
    setIdleClock(false);
    request->started = true;
    if (xTaskCreate(postTask, "communicator-http", 20480, request.get(), 1,
                    nullptr)
        != pdPASS) {
        request->reply.error = "Insufficient network memory";
        request->done.store(true);
    }
}
bool startRequest(Job kind, Fields fields) {
    if (request) {
        if (kind != Job::Poll) {
            say("Network request in progress");
        }
        return false;
    }
    if (!radiosAllowed()) {
        say("Bedtime: networks off");
        return false;
    }
    if (!networkReady()) {
        say("Waiting for Wi-Fi or cellular");
        return false;
    }
    auto url = endpointURL(get("endpoint"));
    if (url.empty()) {
        say("Invalid HTTPS endpoint");
        return false;
    }
    if (ca.empty()) {
        if (!disk::exists("/ca.pem")) {
            say("Missing /ca.pem on SD");
            return false;
        }
        std::string pem;
        if (!disk::read("/ca.pem", pem, 65536)) {
            say("CA unreadable or over 64 KiB");
            return false;
        }
        if (pem.compare(0, 3, "\xef\xbb\xbf") == 0) {
            pem.erase(0, 3);
        }
        mbedtls_x509_crt chain;
        mbedtls_x509_crt_init(&chain);
        bool valid = pem.find("-----BEGIN CERTIFICATE-----") != pem.npos && mbedtls_x509_crt_parse(&chain, reinterpret_cast<const unsigned char*>(pem.c_str()), pem.size() + 1) == 0;
        mbedtls_x509_crt_free(&chain);
        if (valid) {
            ca = std::move(pem);
        } else {
            say("Invalid PEM in /ca.pem");
            return false;
        }
    }
    if (time(nullptr) < 1672531200) {
        say("Waiting for network time");
        return false;
    }
    auto r = std::make_unique<Request>();
    if (wifiCooling && int32_t(millis() - wifiRetryAt) >= 0) {
        wifiCooling = false;
    }
    r->cellular = selectTransport(WiFi.status() == WL_CONNECTED, dataReady(),
                                  wifiCooling)
               == Transport::Cellular;
    r->queuedAt = millis();
    r->url      = url;
    r->cert     = ca;
    if (kind == Job::Poll) {
        r->url = r->url.substr(0, r->url.rfind('/') + 1) + "poll.php";
    } else {
        fields["native_layout"] = "grid1";
        fields["format"]        = "native";
        fields["width"]         = "30";
        fields["height"]        = std::to_string(height);
        fields.erase("bearer");
        if (kind != Job::Login) {
            r->token         = token;
            fields["bearer"] = token;
        }
    }
    r->fields = std::move(fields);
    job       = kind;
    request   = std::move(r);
    dispatchRequest();
    if (kind == Job::Page || kind == Job::Login) {
        dirty = true;
    }
    return true;
}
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
void complete() {
    if (!request || !request->done.load()) {
        return;
    }
    // HTTPClient returns this code only when connect failed, before it wrote a
    // request.
    if (!request->cellular && request->reply.code == HTTPC_ERROR_CONNECTION_REFUSED && dataReady()) {
        wifiCooling       = true;
        wifiRetryAt       = millis() + 45000;
        request->cellular = true;
        request->started  = false;
        request->queuedAt = millis();
        request->reply    = { };
        request->done.store(false);
        dispatchRequest();
        return;
    }
    auto r = std::move(request);
    for (auto& line : r->modemEvents) {
        hw.modem.resumeNotification(line);
    }
    auto& rep = r->reply;
    if (!r->detached && (job == Job::Page || job == Job::Login)) {
        dirty = true;
    }
    if (rep.code == 401 && job != Job::Poll) {
        token.clear();
        unreadIds.clear();
        negotiatedSmsRoom.clear();
        userId.clear();
        revision.clear();
        prefs.remove("userId");
        prefs.remove("token");
        if (job != Job::Login) {
            if (r->detached) {
                return;
            }
            say("Session expired. Open server to sign in");
            return;
        }
    }
    if (!rep.error.empty() || rep.code < 200 || rep.code >= 300) {
        if (r->detached) {
            return;
        }
        std::string why = rep.error.empty() ? httpMessage(rep.body, rep.type) : rep.error;
        if (rep.code <= 0) {
            say(why.empty() ? "Connection failed" : why);
        } else {
            const char* operation = job == Job::Login ? "Login" : job == Job::Page ? "Page"
                                                            : job == Job::Poll     ? "Poll"
                                                            : job == Job::Forward  ? "SMS upload"
                                                                                   : "Sync";
            std::string summary   = std::string(operation) + " HTTP " + std::to_string(rep.code);
            say(summary + " - tap for details");
            httpDetails = summary + "\n" + (why.empty() ? "No readable server message." : why) + "\nPOST " + r->url;
            if ((job == Job::Login || job == Job::Page) && modal.empty() && !editing) {
                dialog(httpDetails, { });
            }
        }
        return;
    }
    if (!rep.user.empty() && job != Job::Poll) {
        if (userId != rep.user) {
            userId = rep.user;
            prefs.putString("userId", userId.c_str());
        }
    }
    if (rep.code == 204 && job == Job::Poll) {
        return;
    }
    if (job == Job::Page) {
        if (rep.code == 204 && r->fields["route"] == "op=logout") {
            prefs.remove("token");
            prefs.remove("userId");
            token.clear();
            unreadIds.clear();
            negotiatedSmsRoom.clear();
            userId.clear();
            revision.clear();
            if (!r->detached) {
                device();
            }
            return;
        }
        if (r->detached) {
            return;
        }
        Page next;
        if (rep.type.find("text/plain") != 0 || !next.parse(rep.body)) {
            say("Invalid native page");
            return;
        }
        negotiatedSmsRoom = next.values["device_sms_room"];
        if (negotiatedSmsRoom.empty() || negotiatedSmsRoom.size() > 10 || negotiatedSmsRoom.find_first_not_of("0123456789") != std::string::npos || negotiatedSmsRoom == "0") {
            negotiatedSmsRoom.clear();
        }
        for (auto& rec : next.records) {
            if (rec.op == 's' && rec.args[0] == "sms") {
                const auto& id = rec.args[1];
                if (id.size() == 32 && id.find_first_not_of("0123456789abcdef") == id.npos) {
                    std::string data;
                    if (disk::read("/incomming/" + id + ".ini", data, 32768) || disk::read("/outgoing/" + id + ".ini", data, 32768)) {
                        auto body = data.find("\n[body]\n");
                        if (body != data.npos) {
                            rec = { 'T', { data.substr(body + 8) } };
                        }
                    }
                }
            }
        }
        next.layout();
        beginView(View::Web);
        page = std::move(next);
        return;
    }
    if (job == Job::Forward) {
        Page ack;
        if (rep.type.find("text/plain") != 0 || !ack.parse(rep.body) || ack.values["sms_ack"] != r->fields["sms_receipt"]) {
            say("Unconfirmed SMS upload");
            return;
        }
        if (!SD.remove(outFile.c_str())) {
            say("SMS uploaded; queue removal failed");
        }
        return;
    }
    JsonDocument json;
    if (rep.type.find("application/json") != 0 || deserializeJson(json, rep.body)) {
        say("Invalid server JSON");
        return;
    }
    if (job == Job::Poll) {
        if (json["sync"] == true) {
            startRequest(Job::Sync, {
                                        { "op", "sync" }
            });
        }
        return;
    }
    if (job == Job::Sync) {
        if (!json["unread"].is<JsonArray>() || !json["revision"].is<const char*>()) {
            say("Invalid sync reply");
            return;
        }
        revision = json["revision"].as<std::string>();
        dirty |= (unread == 0) != (json["unread"].size() == 0);
        unread = json["unread"].size();
        std::vector<uint64_t> ids;
        bool newMessage = false;
        for (JsonObject item : json["unread"].as<JsonArray>()) {
            uint64_t id = item["id"].as<uint64_t>();
            ids.push_back(id);
            newMessage |= std::find(unreadIds.begin(), unreadIds.end(), id) == unreadIds.end();
        }
        unreadIds = std::move(ids);
        if (newMessage) {
            flashMessage();
            say(json["unread"][0]["title"] | "Unread message");
        }
        return;
    }
    if (!json["bearer"].is<const char*>()) {
        if (!r->detached) {
            say("Login returned no bearer");
        }
        return;
    }
    token = json["bearer"].as<std::string>();
    prefs.remove("token");
    prefs.putString("identity",
                    (get("endpoint") + "\n" + get("username")).c_str());
    prefs.putString("token", token.c_str());
    if (r->detached) {
        return;
    }
    startRequest(Job::Page, {
                                { "op", "open" }
    });
}
std::string plain(std::string s) {
    for (char& c : s) {
        if ((unsigned char)c < 32) {
            c = ' ';
        }
    }
    return s;
}
std::string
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
std::string randomId() {
    char s[33];
    snprintf(s, sizeof(s), "%08lx%08lx%08lx%08lx", (unsigned long)esp_random(),
             (unsigned long)esp_random(), (unsigned long)esp_random(),
             (unsigned long)esp_random());
    return s;
}
SmsMessage pendingSms;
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
    if (mode != Mode::Normal || !modal.empty() || editing || incomingCall || activeCall || kbdLocked || request || !sdOK) {
        return;
    }
    std::string n = firstFile("/incomming"), data;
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
        std::string dest  = get("endpoint") + "\naccount=" + get("username") + "\nroom=@sms";
        std::string clean = data.substr(0, at) + "\nendpoint=" + dest + "\n[body]\n" + plain(data.substr(at + 8));
        dialog(
            std::string("Save to your SMS room?\n") + data.substr(at + 8),
            [p, n, clean]() {
                if (disk::save("/outgoing/" + n, clean) && SD.remove(p.c_str())) {
                    say("");
                } else {
                    say("Queue write failed");
                }
            },
            [p]() {
                if (!SD.remove(p.c_str())) {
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
void draw();
void powerOff() {
    if (request || haveSms || hw.modem.hasPendingSms() || incomingCall || activeCall || hw.modem.state() == ModemState::Dialing) {
        say("Device busy. Try again.");
        return;
    }
    uint8_t address = 0, id, input=0, control;
    for (auto chip : { board::i2c::kChargerSy6970, board::i2c::kChargerBq25896 }) {
        if (hw.bus.readRegister(chip, 0x14, id) && ((id >> 3) & 7) == (chip == board::i2c::kChargerSy6970 ? 1 : 0)) {
            address = chip;
            break;
        }
    }
    if (!address || !hw.bus.readRegister(address, 0x11, input) || !hw.bus.readRegister(address, 0x09, control)) {
        say("Charger unavailable");
        return;
    }
    if (input & 0x80) {
        say("Power off was blockes. Try again.");
        return;
    }
    say("Powering off...");
    draw();
    stopMusic();
    resumePlaylist = notificationPending = false;
    hw.modem.shutdown();
    auto start = millis();
    while (hw.modem.state() != ModemState::Off && millis() - start < 15000) {
        hw.modem.poll();
        delay(10);
    }
    if (hw.modem.state() == ModemState::Off && hw.bus.readRegister(address, 0x11, input) && !(input & 0x80)) {
        // Both MAX charger variants use REG09[5] for BATFET disable; clear the delay bit.
        if (hw.bus.writeRegister(address, 0x09, (control & ~0x08) | 0x20)) {
            delay(1000);
        }
    }
    applySettings();
    say("Power off failed; check USB");
}
int wifiPercent() {
    if (WiFi.status() != WL_CONNECTED) {
        return -1;
    }
    return std::clamp(2 * (int(WiFi.RSSI()) + 100), 0, 100);
}

std::string percent(int value) {
    return value < 0 ? "unavailable" : std::to_string(value) + "%";
}

int freePercent(uint64_t available, uint64_t total) {
    return total && available <= total ? int((available * 100 + total / 2) / total) : -1;
}

const char* modemStatus(ModemState state) {
    switch (state) {
    case ModemState::Off:          return "off";
    case ModemState::PoweringOn:   return "starting";
    case ModemState::Initializing: return "initializing";
    case ModemState::Registering:  return "registering";
    case ModemState::Ready:        return hw.modem.inRegisteredSleep() ? "registered, asleep" : "registered";
    case ModemState::Dialing:      return "dialing";
    case ModemState::RingingIn:    return "ringing";
    case ModemState::InCall:       return "in call";
    case ModemState::Error:        return "error";
    }
    return "unknown";
}

void refreshInfo() {
    auto sdTotal = sdOK ? SD.totalBytes() : 0;
    auto sdUsed  = sdTotal ? SD.usedBytes() : 0;
    auto wifi    = wifiPercent();
    std::vector<std::string> rows {
        "Battery: " + percent(battery) + (charging ? " (charging)" : ""),
        "Internal RAM free: " + percent(freePercent(ESP.getFreeHeap(), ESP.getHeapSize())),
        "PSRAM free: " + percent(freePercent(ESP.getFreePsram(), ESP.getPsramSize())),
        "SD free: " + percent(freePercent(sdTotal - sdUsed, sdTotal)),
        "Wi-Fi: " + (wifi >= 0 ? percent(wifi) : std::string(WiFi.getMode() == WIFI_OFF ? "off" : "disconnected")),
        "Cell signal: " + percent(hw.modem.signalPercent()),
        std::string("Modem: ") + modemStatus(hw.modem.state()),
        "CPU: " + std::to_string(getCpuFrequencyMhz()) + " MHz",
        std::string("Mode: ") + (quiet() ? "Do not disturb" : radiosAllowed() ? "Normal"
                                                                              : "Bedtime"),
        "Polling: " + (mode != Mode::Normal ? std::string("paused") : pollInterval ? std::to_string(pollInterval / 1000) + " s"
                                                                                   : "on home entry"),
        std::string("Bluetooth: ") + (btOn ? "on" : "off"),
        std::string("GPS: ") + (radiosAllowed() && enabled("gps") ? "on" : "off") + "   LoRa: " + (radiosAllowed() && enabled("lora") ? "on" : "off"),
        std::string("Motion sensor: ") + (enabled("gyroscope") ? "on" : "off"),
        std::string("Sound: ") + (enabled("mute") ? "muted" : "on"),
        "Unread: " + std::to_string(unread)
    };
    if (rows != infoRows) {
        infoRows = std::move(rows);
        dirty    = true;
    }
}

void activate(int id) {
    if (id < 0 || size_t(id) >= page.records.size()) {
        return;
    }
    Record r = page.records[id];
    auto& a  = r.args;
    if (r.op == 'b') {
        if (page.values.count(a[1])) {
            page.values.erase(a[1]);
        } else {
            page.values[a[1]] = "1";
        }
        page.layout();
        dirty = true;
        return;
    }
    if (r.op != 'a') {
        auto c = std::find_if(page.controls.begin(), page.controls.end(),
                              [&](const Control& c) { return c.record == size_t(id); });
        if (c != page.controls.end()) {
            page.offset = std::min(
                c->row, std::max(0, int(page.cells.size() / width) - height));
        }
        bool hide  = a[1].find("password") != std::string::npos;
        auto value = page.values[a[1]];

        startEdit(id, a[0], value, r.op == 'I', hide);
        return;
    }
    std::string target = a[0];
    if (view == View::Web) {
        if (target.rfind("tel:", 0) == 0 || target.rfind("sms:", 0) == 0) {
            auto number = target.substr(4);
            bool dial   = target[0] == 't';
            dialog((dial ? "Dial " : "Compose SMS to ") + number + "?",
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
            dialog(a[1] + "?", send);
        } else {
            send();
        }
        return;
    }
    if (view == View::Modes && target == "poweroff") {
        dialog("Power off the device?", powerOff);
        return;
    }
    if (view == View::Modes && target.size() == 5 && target.compare(0, 4, "mode") == 0) {
        if (request) {
            say("Request active. Try again.");
            return;
        }
        mode = static_cast<Mode>(target[4] - '0');
        prefs.putUChar("mode", static_cast<uint8_t>(mode));
        applySettings();
        modesPage();
        return;
    }
    if (target == "usb") {
        dialog("Share the entire SD card with the computer? Calls and apps pause.", []() {
            if (!sdOK || request || haveSms || incomingCall || activeCall || hw.modem.state() == ModemState::Dialing) {
                say(sdOK ? "Device busy. Try again." : "No SD card mounted");
                return;
            }
            stopMusic();
            hw.font.close();
            SD.end();
            usbDrive::nextBoot = usbDrive::bootTag;
            ESP.restart();
        });
    } else if (target == "info") {
        beginView(View::Info);
        refreshInfo();
    } else if (target == "modes") {
        modesPage();
    } else if (target == "settings") {
        settingsPath = "/device.ini";
        settingsPage();
    } else if (target == "web") {
        webHome();
    } else if (target == "files") {
        folder   = "/documents";
        selected = 0;
        filesPage();
    } else if (target == "sms") {
        callMinimized = false;
        smsPage();
    } else if (target == "save") {
        dialog("Save settings?", saveSettings);
    } else if (target == "sendSms" || target == "dial") {
        std::string number = page.values["number"], body = page.values["body"];
        dialog(a[1] + " " + number + "?", [number, body, target]() {
            if (target == "dial") {
                stopMusic();
                say(hw.modem.dial(number) ? "Dialing" : "Call unavailable");
            } else {
                say(hw.modem.sendSms(number, body) ? "" : "SMS unavailable");
            }
        });
    }
}
//                     abcdefghijklmnopqrstuvwxyz
const Text symbols = U"äöüÄÖÜß€°★❤→←↑↓☺😀😂🤣👍😭🙏😘🥰😍😊";

void home() {
    autoOpen = false;
    if (request && (job == Job::Page || job == Job::Login)) {
        request->detached = true;
    }
    callMinimized = incomingCall || activeCall;
    device();
}
bool frontlightOn(uint32_t now) {
    return !kbdLocked && lightsActivated && frontDuty && now - lastInput < lightDuration;
}
void updateLights(uint32_t now) {
    static int oldFront = -1, oldKeyboard = -1;
    auto age  = now - lastInput;
    int front = frontlightOn(now) ? frontDuty : 0;
    int keys  = !kbdLocked && lightsActivated && age < keyboardDuration ? keyboardDuty : 0;
    if (flashing) {
        auto elapsed = now - flashAt;
        flashing     = elapsed < 1200;
        if (flashing && !kbdLocked) {
            keys = elapsed % 400 < 200 ? 255 : 0;
        }
    }
    if (keys != oldKeyboard) {
        analogWrite(board::pin::kKeyboardBacklight, keys);
        oldKeyboard = keys;
    }
    if (front != oldFront) {
        analogWrite(board::pin::kFrontlight, front);
        oldFront = front;
    }
    if (age >= std::max(lightDuration, keyboardDuration)) {
        lightsActivated = false;
    }
}
void activity() {
    setIdleClock(false);
    lastInput = millis();
    lightsActivated = true;
    updateLights(lastInput);
}
void key(uint32_t c) {
    if (c == term::lock) {
        kbdLocked = !kbdLocked;
        if (kbdLocked) {
            lightsActivated = flashing = false;
            updateLights(millis());
            File file;
            if (sdOK && SD.exists("/lock.txt")) {
                file = SD.open("/lock.txt");
            }
            if (file && !file.isDirectory()) {
                lockedText = readLockScreen([&]() { return file.read(); });
            }
            if (lockedText.empty()) {
                lockedText = U"Keyboard locked";
            }
        } else {
            Text().swap(lockedText);
            hw.modem.wake();
            if (radiosPaused) {
                if (!waitingForWifi) {
                    configureWifi(radiosAllowed() && enabled("wifi"));
                }
                configureBluetooth(radiosAllowed() && enabled("bluetooth"));
                radiosPaused = waitingForWifi = wifiWindowFailed = false;
            }
            // Acknowledge a report left by a touch while the keyboard was locked.
            board::cst66xx::Report stale;
            ui::Input ignored;
            if (hw.touch.poll(stale)) {
                hw.decoder.decode(stale, ignored);
            }
            activity();
        }
        dirty = true;
        keyboard.untoggleAllKeys();
        return;
    }
    if (kbdLocked) {
        return;
    }
    activity();
    dirty = true;
    if (!c) {
        return;
    }
    if ((c == 'q' || c == 'Q') && ((!editing && !choosing) || callVisible() || !modal.empty())) {
        home();
        return;
    }
    if (callVisible()) {
        if (incomingCall && (c == ok || c == '\r')) {
            stopRing();
            hw.modem.answer();
        }
        if (c == 'n' || c == 'N' || c == 27) {
            stopRing();
            hw.modem.hangup();
        }
        return;
    }
    if (!modal.empty()) {
        if (c == ' ' && (dialogNext || dialogOffset)) {
            dialogOffset = dialogNext;
            return;
        }
        if (c == ok || c == '\r') {
            decide(true);
        } else if (c == 'n' || c == 'N') {
            decide(false);
        } else if (c == 27) {
            modal.clear();
            yes = { };
            no  = { };
        }
        return;
    }
    if (choosing) {
        if (c == 27 || c == '\b') {
            choosing = false;
            keyboard.untoggleAllKeys();
        } else if (c >= 'a' && c < 'a' + symbols.size()) {
            editor.key(symbols[c - 'a']);
            choosing = false;
            keyboard.untoggleAllKeys();
        }
        return;
    }
    if (editing) {
        if (c == previous) {
            c = ' ';
        }
        if (c == picker) {
            choosing = true;
            return;
        }
        if (c == ok) {
            commitEdit();
            return;
        }
        if (c == 27) {
            editing = false;
            keyboard.untoggleAllKeys();
            editor  = Editor { };
            return;
        }
        editor.key(c);
        return;
    }
    if (request && !request->detached && (job == Job::Page || job == Job::Login)) {
        return;
    }
    if (c == mute) {
        for (auto& r : settings) {
            if (r.key == "mute__bool") {
                r.value = r.value == "1" ? "0" : "1";
            }
        }
        stopMusic();
        notificationPending = resumePlaylist = false;
        hw.transport.muteCalls(quiet() || enabled("mute"));
        hw.modem.setCallVolume((quiet() || enabled("mute")) ? 0 : 4);
        disk::save("/device.ini", disk::serialize(settings));
        return;
    }
    if (c == '\r' && view == View::Web && page.controls.size() == 1) {
        activate(page.controls.front().record);
        return;
    }
    if (view == View::Reader) {
        if (c == '\b' || c == 27) {
            filesPage();
            auto entry = std::find_if(files.begin(), files.end(), [&](const auto& name) {
                return childPath(name) == reader.path;
            });
            if (entry != files.end()) {
                selected = entry - files.begin();
            }
            return;
        }
        if (c == ' ' || c == previous) {
            if (!reader.turn(c == previous)) {
                say("Read failed");
            }
        }
        return;
    }
    if (c == 27) {
        if (view == View::Files && folder != "/") {
            parentFolder();
        } else {
            stopMusic();
            device();
        }
        return;
    }
    if (view == View::Files) {
        if (c == 'n' || c == 'N') {
            startEdit(-1, "New filename", "", false);
            return;
        }
        if (c == ' ' || c == previous || c == up || c == down) {
            if (!files.empty()) {
                selected = (selected + ((c == ' ' || c == down) ? 1 : files.size() - 1)) % files.size();
            }
            return;
        }
        if (c == 'e' || c == 'E') {
            openFile(true);
            return;
        }
        if (c == '\r') {
            openFile(false);
            return;
        }
        if (c == 8 && !files.empty()) {
            std::string n = files[selected];
            if (n == ".." || n.back() == '/') {
                say("Select a regular file");
                return;
            }
            dialog("Delete " + n + "?", [n]() {
                bool done = SD.remove((childPath(n)).c_str());
                filesPage();
                if (!done) {
                    say("Delete failed");
                }
            });
            return;
        }
    }
    if (c == ' ' || c == previous || c == up || c == down) {
        page.scroll(c == ' ' || c == down ? 1 : -1);
        return;
    }
    if (c < 128) {
        activate(page.shortcut(toupper(c)));
    }
}
void touchInput(ui::Input in) {
    if (kbdLocked) {
        return;
    }
    dirty = true;
    if (in.kind == ui::Input::Kind::Key) {
        if (in.key == ui::Key::Compose) {
            if (editing || callVisible() || !modal.empty()) {
                key(ok);
            } else if (view == View::Reader) {
                key('\b');
            } else if (!request) {
                smsPage();
            }
        } else if (in.key == ui::Key::Inbox) {
            if (!editing && !choosing) {
                home();
            }
        } else if (view == View::Web && !editing && modal.empty() && !callVisible() && !request) {
            for (size_t i = 0; i < page.records.size(); ++i) {
                if (page.records[i].op == 'a' && page.records[i].args[0] == "op=star") {
                    activate(i);
                    break;
                }
            }
        }
        return;
    }
    if (in.y < margin || in.y >= 320 - margin) {
        return;
    }
    int x = in.x / 8, y = (in.y - margin) / cellHeight;
    if (callVisible() || !modal.empty()) {
        if (!callVisible() && y == footer && (dialogNext || dialogOffset)) {
            key(' ');
        }
        if (y == dialogButtonRow) {
            key(x < 15 ? '\r' : 'n');
        }
        return;
    }
    if (choosing) {
        int i = (y - 3) * 2 + (x >= 15);
        if (y >= 3 && i < (int)symbols.size()) {
            key('a' + i);
        }
        return;
    }
    if (editing) {
        if (y == footer) {
            key(ok);
        } else if (y >= 3) {
            editor.position(editTop + y - 3, x);
        }
        return;
    }
    if (request && !request->detached && (job == Job::Login || job == Job::Page)) {
        return;
    }
    if (y == 1) {
        if (!notice.empty() && !httpDetails.empty()) {
            dialog(httpDetails, { });
        }
        return;
    }
    if (y == 0) {
        if (x < 3) {
            home();
        } else {
            device();
        }
        return;
    }
    if (view == View::Reader && y == footer && x < 9) {
        key('\b');
        return;
    }
    if (view == View::Files && x > 0 && x < 29) {
        if (y >= 4 && y < footer) {
            size_t i = fileTop() + y - 4;
            if (i < files.size()) {
                selected = i;
                openFile(false);
            }
        }
        return;
    }
    if (x == 0 || x == 29) {
        key(x == 0 ? previous : ' ');
        return;
    }
    if (view != View::Reader) {
        activate(page.hit(x, y - 2));
    }
}

void line(int y, const Text& t, bool inv = false) {
    for (int x = 0; x < width; ++x) {
        hw.cell(x, y, (x < int(t.size()) ? t[x] : U' ') | (inv ? inverse : 0));
    }
}
void line(int y, const std::string& str, bool inv = false) {
    static Text t;
    decode(str, t);
    line(y, t, inv);
}

const std::string& scrollFooterText(){
    static std::string scrollMsg(u8"SPC ⏷ ⍙SPC ⏶ ");
    static std::string lockedMsg(u8"⎇↲: 🔓 ");
    return kbdLocked?lockedMsg : scrollMsg;
}


void drawDialog(const std::string& message, const std::string& buttons) {
    Text text;
    decode(message, text);
    int x = 1, y = 4;
    size_t offset = callVisible() ? 0 : dialogOffset;
    size_t i      = offset;
    for (; i < text.size() && y < dialogButtonRow; ++i) {
        auto c = text[i];
        if (c == '\n') {
            ++y;
            x = 1;
            continue;
        }
        hw.cell(x++, y, c);
        if (x == width - 1) {
            x = 1;
            ++y;
        }
    }
    if (!callVisible()) {
        dialogNext = i < text.size() ? i : 0;
        if (dialogNext || dialogOffset) {
            line(footer, scrollFooterText(), true);
        }
    }
    for (int row = 3; row <= footer - 1; ++row) {
        hw.cell(0, row, row == 3 ? U'╭' : row == footer - 1 ? U'╰'
                                                            : U'│');
        hw.cell(width - 1, row, row == 3 ? U'╮' : row == footer - 1 ? U'╯'
                                                                    : U'│');
    }
    term::decode(buttons, text);
    for (int col = 1; col < width - 1; ++col) {
        hw.cell(col, 3, U'─');
        hw.cell(col, footer - 1, U'─');
        hw.cell(col, footer - 2,
                inverse | (col <= int(text.size()) ? text[col - 1] : U' '));
    }
}

const char* barSymbol(int percent) {
    if (percent < 0) {
        return u8"☒";
    }
    if (percent > 90) {
        return u8"█";
    }
    if (percent > 80) {
        return u8"▇";
    }
    if (percent > 70) {
        return u8"▆";
    }
    if (percent > 60) {
        return u8"▅";
    }
    if (percent > 50) {
        return u8"▄";
    }
    if (percent > 40) {
        return u8"▃";
    }
    if (percent > 30) {
        return u8"▂";
    }
    if (percent > 20) {
        return u8"▁";
    }
    return u8"!";
}

void draw() {
    dirty = false;
    hw.display.beginFrame();
    if (kbdLocked) {
        if (callVisible()) {
            drawDialog((incomingCall ? "Incoming call\n" : "Call connected\n") + caller, "Unlock for call controls");
        } else {
            for (size_t i = 0; i < lockedText.size(); ++i) {
                hw.cell(i % width, i / width, lockedText[i]);
            }
        }
        line(footer, "Alt + Enter to unlock", true);
        hw.display.endFrame();
        return;
    }
    char clockText[8] { };
    time_t now = time(nullptr);
    struct tm t { };
    gmtime_r(&now, &t);
    strftime(clockText, sizeof(clockText), "%H:%M  ", &t);

    static Text statusText;
    char bar[80];
    snprintf(
        bar,
        sizeof(bar),
        u8" %s 📶%s 📱%s 🔋%s%s  %s%s%s%s%s%s %s",
        unread != 0 ? "🔔" : "",
        barSymbol(wifiPercent()),
        barSymbol((int)hw.modem.signalBars() /*0..5*/ * 20),
        barSymbol(battery),
        charging ? u8"🔌" : " ",
        clockText,
        u8"🔓",
        keyboard.shift ? u8"⍙" : " ",
        keyboard.alt ? u8"⎇" : " ",
        keyboard.mic ? u8"🎙" : " ",
        keyboard.sym ? u8"⎈" : " ",
        enabled("mute") ? "🔇" : u8"♪");

    decode(bar, statusText);
    line(0, statusText);
    line(1, notice);
    if (callVisible() || !modal.empty()) {
        drawDialog(callVisible() && incomingCall ? "Incoming call\n" + caller
                   : callVisible() && activeCall ? "Call connected\n" + caller
                                                 : modal,
                   callVisible() && incomingCall ? "↲ Answer   N Decline"
                   : callVisible() && activeCall ? "               N End call"
                   : modal.rfind("Save to your SMS room?", 0) == 0
                       ? "↲ Save     N Delete"
                       : "↲ Confirm  N Decline");
    } else if (choosing) {
        line(2, "Select a character");
        for (size_t i = 0; i < symbols.size(); ++i) {
            int x = (i % 2) * 15, y = 3 + i / 2;
            hw.cell(x, y, 'a' + i);
            hw.cell(x + 2, y, symbols[i]);
        }
    } else if (editing) {
        line(2, editTitle);
        auto focus   = editor.location(editor.cursor);
        editTop      = focus.row >= height - 1 ? focus.row - height + 2 : 0;
        size_t start = editor.rowStart(editTop);
        for (int y = 0; y < height - 1; ++y) {
            size_t end = editor.rowEnd(start);
            for (size_t col = 0; col < width && start + col <= end; ++col) {
                size_t index = start + col;
                char32_t c   = index < end && editor.text[index] != '\n'
                                 ? (secret ? '*' : editor.text[index])
                                 : ' ';
                hw.cell(col, 3 + y,
                        c | (index == editor.cursor && editTop + y == focus.row ? inverse : 0));
            }
            if (end == start || (end == editor.text.size() && focus.row <= editTop + y)) {
                break;
            }
            start = end;
        }
        line(footer, "⎈↲ save | ⎈⇦ exit", true);
    } else if (view == View::Info) {
        line(2, "Info", true);
        for (size_t i = 0; i < infoRows.size() && 3 + i < footer; ++i) {
            line(3 + i, infoRows[i]);
        }
        line(footer, "Q 🏠", true);
    } else if (view == View::Files) {
        line(2, folder, true);
        line(3, "↲ open  N new  E edit  ⇦ del");
        for (size_t i = fileTop(); i < files.size() && i < fileTop() + fileRows;
             ++i) {
            line(4 + i - fileTop(), files[i], i == selected);
        }
        line(footer, files.size() > 1 ? scrollFooterText()+" | Q 🏠" : "Q 🏠", true);
    } else {
        for (int y = 0; y < height; y++) {
            for (int x = 0; x < width; x++) {
                int i      = y * width + x;
                char32_t c = view == View::Reader
                               ? (size_t(i) < reader.visible.size() ? reader.visible[i] : ' ')
                               : page.cell(x, y);
                hw.cell(x, y + 2, c);
            }
        }
        line(footer,
             request && !request->detached && (job == Job::Page || job == Job::Login)
                 ? (request->cellular ? "Connecting over cellular..."
                                      : "Connecting over Wi-Fi...")
             : view == View::Reader
                 ? (reader.next || !reader.history.empty() ? "Del Files | SPC ⏷ ⍙SPC ⏶ | Q 🏠"
                                                           : "Del Files | Q 🏠")
             : page.cells.size() > width * height ? scrollFooterText() + " | Q 🏠"
                                                  : "Q 🏠",
             true);
    }
    hw.display.endFrame();
}
} // namespace
void setup() {
    usbDrive::running  = esp_reset_reason() == ESP_RST_SW && usbDrive::nextBoot == usbDrive::bootTag;
    usbDrive::nextBoot = 0;
    if (usbDrive::running) {
        hw.begin(false);
        hw.display.beginFrame();
        line(0, "USB drive", true);
        line(3, "Connect USB to your computer.");
        line(5, "Eject the card on the computer");
        line(6, "before unplugging or resetting.");
        hw.display.endFrame();
        if (!usbDrive::begin()) {
            hw.display.beginFrame();
            line(0, "USB drive", true);
            line(3, "USB or SD setup failed.");
            line(5, "Press Enter to return.");
            hw.display.endFrame();
            usbDrive::ejected.store(true);
        }
        return;
    }
    Serial.begin(115200);
    if (psramFound()) {
        heap_caps_malloc_extmem_enable(1024);
    }
    sdOK = hw.begin();
    // Keep the board pull-ups and the modem DTR output in their active pin
    // configurations while the ESP32's digital peripherals are sleeping.
    for (auto pin : { board::pin::kKeyboardInterrupt, board::pin::kModemRing, board::pin::kModemDtr }) {
        gpio_sleep_sel_dis(static_cast<gpio_num_t>(pin));
    }
    prefs.begin("communicator", false);
    std::string ini, tra;
    configured = disk::read("/device.ini", ini, 16384);
    if (configured) {
        settings = disk::parse(ini);
    }
    settings.erase(std::remove_if(settings.begin(), settings.end(),
                                  [](const disk::Setting& item) {
                                      return item.key.substr(0,
                                                             item.key.find("__"))
                                          == "sms_room";
                                  }),
                   settings.end());
    if (configured && std::none_of(settings.begin(), settings.end(), [](const auto& item) {
            return item.group == "network" && item.key == "apn";
        })) {
        auto end = std::find_if(settings.begin(), settings.end(),
                                [](const auto& item) { return item.group != "network"; });
        settings.insert(end, { "network", "apn", "" });
    }
    if (disk::read("/device.ini.tra", tra, 16384)) {
        translations = disk::parse(tra);
    }
    if (configured && std::none_of(settings.begin(), settings.end(), [](const auto& row) {
            return row.key == "show_passwords__bool";
        })) {
        settings.push_back({ "device", "show_passwords__bool", "0" });
    }
    if (configured) {
        for (auto& row : settings) {
            if (row.key == "poll_seconds__int_1_86400") {
                row.key = "poll_seconds__int_0_86400";
            }
        }
        const disk::Ini defaults = {
            { "network",     "poll_seconds__int_0_86400", "15" },
            {  "device",   "keyboard_seconds__int_0_600", "10" },
            {  "device", "frontlight_percent__int_0_100", "31" },
            {  "device",   "keyboard_percent__int_0_100", "31" },
            {  "device",       "view_refresh_only__bool",  "1" },
            {  "device",           "always_80_mhz__bool",  "0" },
        };
        for (const auto& option : defaults) {
            if (std::none_of(settings.begin(), settings.end(), [&](const auto& row) { return row.key == option.key; })) {
                auto pos = std::find_if(settings.rbegin(), settings.rend(), [&](const auto& row) { return row.group == option.group; });
                settings.insert(pos == settings.rend() ? settings.end() : pos.base(), option);
            }
        }
    }
    auto savedMode = prefs.getUChar("mode", 0);
    if (savedMode <= uint8_t(Mode::Quiet)) {
        mode = static_cast<Mode>(savedMode);
    }
    if (sdOK) {
        SD.mkdir("/documents");
        SD.mkdir("/incomming");
        SD.mkdir("/outgoing");
    }
    if (std::string(prefs.getString("identity").c_str()) == get("endpoint") + "\n" + get("username")) {
        token = prefs.getString("token").c_str();
        if (!token.empty()) {
            userId = prefs.getString("userId").c_str();
        }
    }
    applySettings();
    configTime(0, 0, "pool.ntp.org", "time.cloudflare.com");
    device();
    if (!configured) {
        say("Copy sd/ and ca.pem to card");
    }
}
// This Arduino build has no tickless power management. Stop the on-chip
// radios before manual light sleep; the cellular modem stays registered.
bool pollDue(uint32_t now) {
    return mode == Mode::Normal && !token.empty() && !userId.empty() && (homePollPending || (pollInterval && now - lastPoll >= pollInterval));
}

bool pollTransportReady(uint32_t now) {
    if (radiosPaused && enabled("wifi") && !get("ssid").empty()) {
        if (wifiWindowFailed && now - wifiWindowStart < 30000) {
            return dataReady();
        }
        if (!waitingForWifi) {
            wifiWindowFailed = false;
            configureWifi(true);
            waitingForWifi  = true;
            wifiWindowStart = now;
            return false;
        }
        if (WiFi.status() != WL_CONNECTED || time(nullptr) <= 1672531200) {
            if (now - wifiWindowStart < 10000) {
                return false;
            }
            wifiWindowFailed = true;
        }
    }
    return networkReady();
}

void lockedStandby(uint32_t now) {
    static uint32_t lastSleepAttempt = 0;
    static bool attempted            = false;
    const auto state                 = hw.modem.state();
    const bool busy                  = request || music.decoder || incomingCall || activeCall || hw.modem.hasPendingSms() || hw.modem.shuttingDown() || restartModem;
    if (busy) {
        return;
    }
    if (state == ModemState::Ready && !hw.modem.inRegisteredSleep() && (kbdLocked || now - lastInput >= idleClockDelayMs) && now - modemActivity >= 2000 && (!attempted || now - lastSleepAttempt >= 5000)) {
        hw.modem.sleep();
        attempted        = true;
        lastSleepAttempt = now;
    }
    if (!kbdLocked || (state != ModemState::Off && state != ModemState::Error && !hw.modem.inRegisteredSleep())) {
        return;
    }
    if (waitingForWifi && pollDue(now) && now - wifiWindowStart < 10000) {
        return;
    }
    if (!radiosPaused || waitingForWifi || WiFi.getMode() != WIFI_OFF) {
        configureWifi(false);
        configureBluetooth(false);
        radiosPaused   = true;
        waitingForWifi = false;
    }
    if (WiFi.getMode() != WIFI_OFF || btOn) {
        return;
    }
    const auto keyPin    = static_cast<gpio_num_t>(board::pin::kKeyboardInterrupt);
    const auto ringPin   = static_cast<gpio_num_t>(board::pin::kModemRing);
    const bool watchRing = state == ModemState::Ready;
    if (!digitalRead(keyPin) || (watchRing && (!digitalRead(ringPin) || Serial1.available()))) {
        return;
    }
    uint32_t nap = 5000;
    if (mode == Mode::Normal && !token.empty() && !userId.empty() && pollInterval && now - lastPoll < pollInterval) {
        nap = std::min(nap, pollInterval - (now - lastPoll));
    }
    if (gpio_wakeup_enable(keyPin, GPIO_INTR_LOW_LEVEL) == ESP_OK && (!watchRing || gpio_wakeup_enable(ringPin, GPIO_INTR_LOW_LEVEL) == ESP_OK) && esp_sleep_enable_gpio_wakeup() == ESP_OK && esp_sleep_enable_timer_wakeup(uint64_t(nap) * 1000) == ESP_OK && esp_light_sleep_start() == ESP_OK && watchRing && esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_GPIO) {
        // RI can already be high by the time execution resumes. Keep the
        // modem awake long enough to read its unsolicited notification.
        hw.modem.wakeForRing();
        modemActivity = millis();
    }
    gpio_wakeup_disable(keyPin);
    if (watchRing) {
        gpio_wakeup_disable(ringPin);
    }
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_GPIO);
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_TIMER);
}

void loop() {
    if (usbDrive::running) {
        static bool showedExit      = false;
        static bool readyOnLastLoop = false;
        bool ready                  = usbDrive::ejected.load();
        if (ready && !showedExit) {
            if (usbDrive::sectors && usbDrive::deviceReady) {
                hw.display.beginFrame();
                line(0, "USB drive", true);
                line(3, "SD card ejected.");
                line(5, "Press Enter to return.");
                hw.display.endFrame();
            }
            showedExit = true;
        }
        board::KeyEvent event;
        while (hw.keys.next(event)) {
            if (ready && readyOnLastLoop && event.pressed && keyboard.press(event.code) == '\r') {
                ESP.restart();
            }
        }
        readyOnLastLoop = ready;
        delay(20);
        return;
    }
    uint32_t now = millis();
    if (!request || !request->cellular || !request->started) {
        if (restartModem && hw.modem.state() == ModemState::Off) {
            restartModem = false;
            hw.modem.begin();
        }
        if (hw.modem.state() != ModemState::Off && !digitalRead(board::pin::kModemRing)) {
            modemActivity = now;
            hw.modem.wakeForRing();
        }
        hw.modem.poll();
    }
    if (time(nullptr) < 1672531200) {
        at::NetworkTime stamp;
        if (hw.modem.networkTime(stamp)) {
            timeval utc { (time_t)stamp.epochUtc, 0 };
            settimeofday(&utc, nullptr);
        }
    }
    dispatchRequest();
    CallEvent event;
    while (hw.modem.pollCallEvent(event)) {
        if (event.type == CallEventType::Incoming || (!incomingCall && !activeCall) || (event.type != CallEventType::Incoming && event.type != CallEventType::Connected)) {
            callMinimized = false;
        }
        caller       = event.phone;
        incomingCall = event.type == CallEventType::Incoming;
        activeCall   = event.type == CallEventType::Connected;
        if (incomingCall) {
            if (audioUse != AudioUse::Ringtone || !music.decoder) {
                if (!startAlert(AudioUse::Ringtone)) {
                    stopMusic();
                    hw.transport.restoreCallAudio();
                }
            }
        } else if (activeCall) {
            stopMusic();
            audioUse = AudioUse::Playlist;
            hw.transport.restoreCallAudio();
        } else {
            stopRing();
            say(event.reason);
        }
        dirty = true;
    }
    SmsFailure failure;
    if (hw.modem.pollSendFailure(failure)) {
        say("SMS failed " + failure.reason);
    }
    if (notificationPending && !incomingCall && !activeCall && hw.modem.state() != ModemState::Dialing && hw.modem.state() != ModemState::RingingIn && hw.modem.state() != ModemState::InCall) {
        notificationPending = false;
        startAlert(AudioUse::Notification);
    }
    if (music.finished()) {
        auto finished = audioUse;
        stopMusic();
        audioUse = AudioUse::Playlist;
        if (finished == AudioUse::Playlist) {
            ++track;
            play();
        } else if (finished == AudioUse::Ringtone && incomingCall) {
            if (!startAlert(AudioUse::Ringtone)) {
                hw.transport.restoreCallAudio();
            }
        }
    }
    if (resumePlaylist && !music.decoder && !incomingCall && !activeCall && hw.modem.state() != ModemState::Dialing) {
        resumePlaylist = false;
        play();
    }
    board::KeyEvent k;
    for (int i = 0; i < 12 && hw.keys.next(k); ++i) {
        if (k.pressed) {
            key(keyboard.press(k.code));
        }
    }
    board::cst66xx::Report report;
    ui::Input in;
    if (!kbdLocked && hw.touch.poll(report)) {
        if (hw.decoder.decode(report, in) && frontlightOn(millis())) {
            activity();
            touchInput(in);
        }
    }
    complete();
    now = millis();
    updateLights(now);
    if (now - lastStats >= 5000) {
        lastStats = now;
        uint16_t level, current;
        int minute = time(nullptr) / 60;
        if (!kbdLocked && minute != lastMinute) {
            dirty      = true;
            lastMinute = minute;
        }
        if (hw.bus.readRegister16(board::i2c::kFuelGauge, 0x0c, current)) {
            bool state = int16_t(current) > 0;
            if (state != charging) {
                charging = state;
                dirty    = true;
            }
        }

        if (hw.bus.readRegister16(board::i2c::kFuelGauge, 0x2c, level) && level <= 100 && battery != level) {
            battery = level;
            dirty   = true;
        }
        if (view == View::Info && !kbdLocked) {
            refreshInfo();
        }
        bool online = networkReady();
        if (mode == Mode::Normal && autoOpen && online && !request && configured && !get("username").empty() && time(nullptr) > 1672531200 && view == View::Device && !lastInput && !kbdLocked && modal.empty()) {
            webHome();
        }
        if (online != wasOnline) {
            wasOnline = online;
            dirty     = true;
        }
    }
    if (now - lastQueue >= 5000) {
        lastQueue = now;
        inbox();
        queues();
    }
    if (!request && pollDue(now) && pollTransportReady(now) && time(nullptr) > 1672531200) {
        homePollPending = false;
        lastPoll = now;
        startRequest(Job::Poll, {
                                    {  "user_id",   userId },
                                    { "revision", revision }
        });
    }
    if (dirty) {
        draw();
    }
    const ModemState modemState = hw.modem.state();
    const bool modemIdle        = modemState == ModemState::Off || modemState == ModemState::Ready || modemState == ModemState::Error;
    setIdleClock(millis() - lastInput >= idleClockDelayMs && modemIdle && !incomingCall && !activeCall && !music.decoder && !request);
    lockedStandby(millis());
    delay(2);
}
