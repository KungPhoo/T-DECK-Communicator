#include "apps/apps.hpp"
#include "apps/app_runtime.hpp"
#include "basic.h"
#include "board.hpp"
#include "board/PinMap.h"
#include "music.hpp"
#include "storage.hpp"
#include "lock_screen.hpp"
#include "network.hpp"
#include "http_message.hpp"
#include "terminal.hpp"
#include "date_time_editor.hpp"
#include "transport_choice.hpp"
#include <Arduino.h>
#include <ArduinoJson.h>
#include <BLEDevice.h>
#include <Preferences.h>
#include <WiFi.h>
#include <cmath>
#include <deque>
#include <variant>
#include <driver/gpio.h>
#include <esp_sleep.h>
#include <esp_heap_caps.h>
#include <mbedtls/x509_crt.h>
#include <time.h>
using namespace term;


namespace client {
Hardware hw;
Preferences prefs;
Music music;
Page page;
Editor editor;
static DateTimeEditor dateTimeEditor;
static bool pickingDateTime = false;

static std::tm currentTime() {
    time_t stamp = time(nullptr);
    std::tm now { };
    localtime_r(&stamp, &now);
    return now;
}
Keyboard keyboard;
disk::Ini settings, translations;
View view = View::Device;
Job job;
std::unique_ptr<Request> request;
std::string token, userId, revision, ca, notice, outFile;
Text lockedText;
LockArt loadedArt                = LockArt::Normal;
bool lockedSms                   = false;
int64_t nextEventAt              = -1;
constexpr char defaultTimezone[] = "CET-1CEST,M3.5.0,M10.5.0/3";
bool dirty = true, kbdLocked = false, editing = false, showPasswords = false,
     emojiPicker = false, sdOK = false, configured = false;

// choosing
// Emoji Picker:        ABCDEFGHIJKLMNOPQRSTUVWXYZ
const Text emojiSymbols1 = U"ä😊😉😆€°★❤→←↑↓☺😀ö😂🤣👍ß😭ü🙏😘🥰😍😁";
const Text emojiSymbols2 = U"Ä😀💩😃😎🤠🥶🤢😴😜😗😙😠🤗Ö😮🥲🙂🤔😋Ü😅😄🤩🐎🤷";
static size_t symbolOffset = 0;


std::string negotiatedSmsRoom;
bool homePollPending = false;
bool autoOpen        = true;
bool wasOnline = false, btOn = false, charging = false;
Mode mode = Mode::Normal;
bool radiosAllowed() { return mode != Mode::Bedtime; }
bool quiet() { return mode == Mode::Quiet; }
uint32_t lightDuration = 0, keyboardDuration = 0, flashAt = 0, pollInterval = 15000;
uint8_t frontDuty = 80, keyboardDuty = 80;
bool lightsActivated = false, notificationPending = false;
enum class AudioUse { Playlist,
                      Notification,
                      Ringtone,
                      Alarm };
AudioUse audioUse   = AudioUse::Playlist;
static bool alarmRinging = false;
static bool timerRinging = false;
static uint32_t alarmStartedAt = 0, alarmAudioRetryAt = 0;
bool resumePlaylist = false;
bool flashing = false, restartModem = false;
std::vector<uint64_t> unreadIds;
void flashMessage(bool sms) {
    if (sms && kbdLocked && !lockedSms) {
        lockedSms = true;
        dirty     = true;
    }
    flashAt             = millis();
    flashing            = true;
    notificationPending = !quiet() && !enabled("mute");
}
int lastMinute = -1;
int editId = -1, unread = 0, battery = -1;
uint32_t lastInput = 0, lastPoll = 0, lastStats = 0, lastQueue = 0;
std::string editTitle, caller, settingsPath = "/device.ini";
disk::Ini documentSettings, documentTranslations;
static bool declinedCall = false;
bool incomingCall = false, activeCall = false, callMinimized = false;
static bool callAudioOpen = false;
static size_t callDialogOffset = 0, callDialogNext = 0;
static int callSpeakerLevel = A7682EDriver::kDefaultCallVolume;
bool callVisible() { return (incomingCall || activeCall) && !callMinimized; }


namespace {
struct SuspendedScreen {
    View view;
    Page page;
};
struct DialogScreen {
    Page page;
    std::vector<DialogAction> actions;
    int enter, decline;
};
std::vector<std::variant<SuspendedScreen, DialogScreen>> screens;

DialogScreen* currentDialog() {
    return screens.empty() ? nullptr : std::get_if<DialogScreen>(&screens.back());
}
}

bool dialogShowing() { return currentDialog() != nullptr; }
void resetScreens() { screens.clear(); }


std::vector<std::string> playlist;
size_t track = 0;
struct QueuedRequest {
    Job kind;
    Fields fields;
};
std::deque<QueuedRequest> pendingRequests;
bool networkBusy() { return request || !pendingRequests.empty(); }

void clearSession() {
    pendingRequests.clear();
    prefs.remove("token");
    prefs.remove("userId");
    token.clear();
    unreadIds.clear();
    dirty |= unread != 0;
    unread      = 0;
    nextEventAt = -1;
    negotiatedSmsRoom.clear();
    userId.clear();
    revision.clear();
}

std::string get(const std::string& name) {
    for (auto& r : settings) {
        if (r.key.substr(0, r.key.find("__")) == name) {
            return r.value;
        }
    }
    return { };
}
bool enabled(const char* key) { return get(key) == "1"; }
static ViewTextSize bodyTextSize;
ViewTextSize viewTextSize() { return bodyTextSize; }
static size_t symbolsPerPage() {
    return size_t(editor.textSize.rows() - 1) * 2;
}
std::string httpDetails;
void say(std::string s) {
    httpDetails.clear();
    notice = std::move(s);
    dirty  = true;
}
void showDialog(std::string message, std::vector<DialogAction> actions, int enter, int decline) {
    DialogScreen dialog { Page{}, std::move(actions), enter, decline };
    dialog.page.textSize = viewTextSize();
    dialog.page.records.push_back({ 'g', { "Dialog" } });
    dialog.page.records.push_back({ 'T', { std::move(message) } });
    dialog.page.records.push_back({ 'n', {} });
    for (size_t i = 0; i < dialog.actions.size(); ++i) {
        dialog.page.records.push_back({ 'a', { std::to_string(i), dialog.actions[i].label } });
        dialog.page.records.push_back({ 'n', {} });
    }
    dialog.page.layout();
    screens.emplace_back(std::move(dialog));
    dirty = true;
}

void dialog(std::string title, std::function<void()> confirm,
            std::function<void()> cancel) {
    if (!confirm && !cancel) {
        showDialog(std::move(title), { { "Close", {} } }, 0);
        return;
    }
    showDialog(std::move(title),
               { { "Confirm", std::move(confirm) }, { "Decline", std::move(cancel) } }, 0, 1);
}
void showListHelp(bool files) {
    std::string shortcuts = "SPC: ⏷ | 🗚SPC: ⏶\n"
                            "⇦: top\nW: up\nS: down\n↲: view";
    if (files) {
        shortcuts += "\nN: new file\nE: edit file\nX: delete file";
    }
    shortcuts += "\nQ: home";
    dialog(std::move(shortcuts), { });
}
static void runDialogAction(DialogScreen& dialog, int index) {
    if (index < 0 || size_t(index) >= dialog.actions.size()) {
        return;
    }
    auto action = dialog.actions[index];
    if (!action.keepOpen) {
        screens.pop_back();
    }
    notice.clear();
    if (action.run) {
        action.run();
    }
    dirty = true;
}

static void resetViewInput() {
    editing = emojiPicker = pickingDateTime = false;
    notice.clear();
    dirty = true;
    keyboard.untoggleAllKeys();
}

void beginView(View v) {
    if (view == View::Basic && v != View::Basic) {
        closeBasic();
    }
    homePollPending = v == View::Device;
    view = v;
    page = Page { };
    page.textSize = viewTextSize();
    while (dialogShowing()) {
        screens.pop_back();
    }
    resetViewInput();
}

void pushView(View v) {
    if (view != View::Basic && (view != v || dialogShowing())) {
        screens.emplace_back(SuspendedScreen { view, std::move(page) });
    }
    beginView(v);
}

void backView() {
    if (dialogShowing()) {
        screens.pop_back();
        dirty = true;
        return;
    }
    if (request && (job == Job::Page || job == Job::Login)) {
        request->detached = true;
        pendingRequests.clear();
    }
    if (screens.empty()) {
        device();
        return;
    }
    if (view == View::Basic) {
        closeBasic();
    }
    auto previous = std::move(std::get<SuspendedScreen>(screens.back()));
    screens.pop_back();
    view = previous.view;
    page = std::move(previous.page);
    homePollPending = view == View::Device;
    resetViewInput();
}
void br() {
    page.records.push_back({ 'n', { } });
}
void add(char op, std::initializer_list<std::string> args) {
    if (op != 'a' && op != 'h' && op != 'n' && op != 'g') {
        auto previous = std::find_if(page.records.rbegin(), page.records.rend(),
                                     [](const Record& r) { return r.op != 'h'; });
        if (previous != page.records.rend() && previous->op == 'a') {
            br();
        }
    }
    page.records.push_back({ op, args });
    if (op != 'g' && op != 'h' && op != 'a' && op != 'n') {
        br();
    }
}
void act(std::string id, std::string label) { add('a', { id, label }); }
void field(char op, std::string label, std::string name, std::string value) {
    add(op, { label, name, value });
    if (op != 'b' || value == "1") {
        page.values[name] = value;
    }
}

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
static std::string deviceTimezone() {
    auto zone = get("timezone");
    return zone.empty() ? defaultTimezone : zone;
}

void applySettings() {
    loadContacts();
    bodyTextSize.large = enabled("large_view_text");
    setenv("TZ", deviceTimezone().c_str(), 1);
    tzset();
    resetAlarmSchedule();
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
    hw.transport.muteCalls(quiet() || enabled("mute") || callSpeakerLevel == 0);
    hw.modem.setMicrophone(enabled("microphone"));
    hw.modem.setCallVolume((quiet() || enabled("mute")) ? 0 : callSpeakerLevel);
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
        selectFile(p);
    }
    say("Playing " + p);
}
bool startAlert(AudioUse use) {
    const bool alarm = use == AudioUse::Alarm;
    if (activeCall || (!alarm && (quiet() || enabled("mute")))) {
        return false;
    }
    const char* path = use == AudioUse::Ringtone ? "/ringtone.wav" : "/notification.wav";
    const bool customAlarm = alarm && disk::exists("/alarm.wav");
    if (!customAlarm && !disk::exists(path)) {
        return false;
    }
    if (music.decoder && audioUse == AudioUse::Playlist) {
        resumePlaylist = true;
    }
    stopMusic();
    const bool playedCustomAlarm = customAlarm && music.start("/alarm.wav", false);
    if (!playedCustomAlarm && !music.start(path, false)) {
        return false;
    }
    audioUse = use;
    hw.io.set(board::leg::kAudioSelect, false);
    hw.io.set(board::leg::kAmplifier, true);
    return true;
}

static void dismissAlarm() {
    alarmRinging = false;
    if (audioUse == AudioUse::Alarm) {
        stopMusic();
        audioUse = AudioUse::Playlist;
    }
    dirty = true;
}

static void serviceAlarmAudio(uint32_t now) {
    if (!alarmRinging) {
        return;
    }
    if (now - alarmStartedAt >= 120000) {
        dismissAlarm();
        return;
    }
    const auto state = hw.modem.state();
    if (incomingCall || activeCall || state == ModemState::Dialing || state == ModemState::RingingIn
        || state == ModemState::InCall || (music.decoder && audioUse == AudioUse::Alarm)) {
        return;
    }
    if (int32_t(now - alarmAudioRetryAt) >= 0 && !startAlert(AudioUse::Alarm)) {
        alarmAudioRetryAt = now + 1000;
    }
}
void stopRing() {
    if (audioUse == AudioUse::Ringtone) {
        stopMusic();
        audioUse = AudioUse::Playlist;
        hw.transport.restoreCallAudio();
    }
}
void startEdit(int id, std::string title, std::string value, bool multi,
               bool hide) {
    Editor next;
    if (id != basicEditId) {
        next.textSize = viewTextSize();
    }
    if (!decode(value, next.text)) {
        say("Invalid UTF-8");
        return;
    }
    if (next.text.size() > 1048576) {
        say("Editor limit exceeded");
        return;
    }
    next.multi    = multi;
    editor        = std::move(next);
    editId        = id;
    editTitle     = title;
    showPasswords = hide && !enabled("show_passwords");
    editing       = true;
    notice.clear();
    dirty = true;
}
void commitEdit() {
    if (editId == basicEditId) {
        submitBasic();
        return;
    }
    if (editId < 0) {
        commitFileEdit();
        return;
    }
    if (view == View::Web && editor.text.size() > 32000) {
        say("Server limit: 32000 characters");
        return;
    }
    auto v  = encode(editor.text);
    auto& r = page.records[editId];
    notice.clear();
    page.values[r.args[1]] = v;
    if (view == View::Sms || view == View::Call) {
        layoutPhone();
    } else {
        page.layout();
    }
    editing = false;
    keyboard.untoggleAllKeys();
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
        if (kind == Job::Poll) {
            return false;
        }
        // Only requests that have never been dispatched enter this queue.
        for (const auto& pending : pendingRequests) {
            if (pending.kind == kind && pending.fields == fields) {
                return true;
            }
        }
        if (pendingRequests.size() >= 4) {
            say("Request queue full");
            return false;
        }
        pendingRequests.push_back({ kind, std::move(fields) });
        return true;
    }
    if (!radiosAllowed()) {
        say("Bedtime: networks off");
        return false;
    }
    if (!networkReady()) {
        say("Network not ready. Try again");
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
        clearSession();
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
                                                            : job == Job::Contacts ? "Contacts"
                                                            : job == Job::Forward  ? "SMS upload"
                                                                                   : "Sync";
            std::string summary   = std::string(operation) + " HTTP " + std::to_string(rep.code);
            say(summary + " - ? details");
            httpDetails = summary + "\n" + (why.empty() ? "No readable server message." : why) + "\nPOST " + r->url;
            if ((job == Job::Login || job == Job::Page) && !dialogShowing() && !editing) {
                dialog(httpDetails, { });
            }
        }
        return;
    }
    if (!rep.user.empty() && job != Job::Poll) {
        if (userId != rep.user) {
            nextEventAt = -1;
            revision.clear();
            userId = rep.user;
            prefs.putString("userId", userId.c_str());
        }
    }
    if (rep.code == 204 && job == Job::Poll) {
        return;
    }
    if (job == Job::Page) {
        if (rep.code == 204 && r->fields["route"] == "op=logout") {
            clearSession();
            if (!r->detached) {
                device();
            }
            return;
        }
        if (r->detached) {
            return;
        }
        Page next;
        next.textSize = viewTextSize();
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
                    if (disk::read("/incomming/" + id + ".ini", data, 131072) || disk::read("/outgoing/" + id + ".ini", data, 131072)) {
                        auto body = data.find("\n[body]\n");
                        if (body != data.npos) {
                            rec = { 'T', { data.substr(body + 8) } };
                        }
                    }
                }
            }
        }
        next.layout();
        if (view == View::Web) {
            beginView(View::Web);
        } else {
            pushView(View::Web);
        }
        page = std::move(next);
        return;
    }
    if (job == Job::Contacts) {
        receiveContacts(rep.body);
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
        nextEventAt = json["next_event_at"].is<int64_t>() ? json["next_event_at"].as<int64_t>() : -1;
        revision    = json["revision"].as<std::string>();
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
    if (r->fields.count("download_contacts")) {
        downloadContacts();
        return;
    }
    startRequest(Job::Page, {
                                { "op", "open" }
    });
}
int wifiPercent() {
    if (WiFi.status() != WL_CONNECTED) {
        return -1;
    }
    return std::clamp(2 * (int(WiFi.RSSI()) + 100), 0, 100);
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
            page.offset = std::min(c->row, page.lastOffset());
        }
        bool hide  = a[1].find("password") != std::string::npos;
        auto value = page.values[a[1]];

        if (r.op == 'd' || r.op == 't') {
            editId = id;
            dateTimeEditor.open(r.op == 'd', value, currentTime());
            pickingDateTime = editing = dirty = true;
            notice.clear();
            keyboard.untoggleAllKeys();
            return;
        }
        startEdit(id, a[0], value, r.op == 'I', hide);
        return;
    }
    std::string target = a[0];
    switch (view) {
    case View::Web:    webAction(target, a[1]); break;
    case View::Device: openDeviceApp(target); break;
    case View::Modes:  modeAction(target); break;
    case View::Alarms:
    case View::AlarmClock: alarmAction(target); break;
    case View::Timers: timerAction(target); break;
    case View::Settings:
        if (target == "contacts") {
            downloadContacts();
        } else if (target == "save") {
            dialog("Save settings?", saveSettings);
        }
        break;
    case View::Sms:
    case View::Call:
        if (target == "sendSms" || target == "dial") {
            phoneAction(target, a[1]);
        }
        break;
    default: break;
    }
}


void home() {
    autoOpen = false;
    pendingRequests.clear();
    if (request && (job == Job::Page || job == Job::Login)) {
        request->detached = true;
    }
    callMinimized = incomingCall || activeCall;
    callAudioOpen = false;
    callDialogOffset = callDialogNext = 0;
    device();
}
bool frontlightOn(uint32_t now) {
    return frontDuty && (alarmRinging || (!kbdLocked && lightsActivated && now - lastInput < lightDuration));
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
    lastInput       = millis();
    lightsActivated = true;
    updateLights(lastInput);
}
void key(uint32_t c) {
    if (alarmRinging && !callVisible()) {
        if (c == '\r' || c == ok || c == term::lock) {
            keyboard.untoggleAllKeys();
            dismissAlarm();
        }
        return;
    }
    if (c == term::lock) {
        kbdLocked = !kbdLocked;
        if (kbdLocked) {
            lightsActivated = flashing = false;
            updateLights(millis());
        } else {
            lockedSms = false;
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
    if ((c == 'q' || c == 'Q') && view == View::Basic && !editing && !callVisible() && !dialogShowing()) {
        stopBasic();
        return;
    }
    if ((c == 'q' || c == 'Q') && !dialogShowing() && ((!editing && !emojiPicker) || callVisible())) {
        home();
        return;
    }
    if (callVisible()) {
        if (c == ' ' && viewTextSize().large && (callDialogNext || callDialogOffset)) {
            callDialogOffset = callDialogNext;
            return;
        }
        if (activeCall && (c == 'a' || c == 'A')) {
            callAudioOpen = !callAudioOpen;
            callDialogOffset = callDialogNext = 0;
            if (callAudioOpen) {
                hw.modem.readMicrophoneGain();
            }
            return;
        }
        if (activeCall && callAudioOpen) {
            if (c == ok || c == '\r' || c == 8 || c == 27) {
                callAudioOpen = false;
                callDialogOffset = callDialogNext = 0;
                return;
            }
            if (c == 'w' || c == 'W' || c == 's' || c == 'S') {
                const int step = (c == 'w' || c == 'W') ? 1 : -1;
                callSpeakerLevel = std::clamp(callSpeakerLevel + step, 0, 7);
                if (!quiet() && !enabled("mute")) {
                    hw.modem.setCallVolume(callSpeakerLevel);
                    hw.transport.muteCalls(callSpeakerLevel == 0);
                }
                return;
            }
            if (c == 'e' || c == 'E' || c == 'd' || c == 'D') {
                const int gain = hw.modem.microphoneGain();
                if (gain >= 0) {
                    const int step = (c == 'e' || c == 'E') ? 1 : -1;
                    hw.modem.setMicrophoneGain(std::clamp(gain + step, 0, 7));
                }
                return;
            }
            if (c == 'm' || c == 'M') {
                hw.modem.setMicrophone(!hw.modem.microphoneEnabled());
                return;
            }
        }
        if (incomingCall && (c == ok || c == '\r')) {
            stopRing();
            hw.modem.answer();
        }
        if (c == 'n' || c == 'N' || c == 27) {
            stopRing();
            declinedCall = hw.modem.hangup() && incomingCall;
        }
        return;
    }
    if (auto* dialog = currentDialog()) {
        if (c == 27 || c == 8) {
            backView();
        } else if (c == ' ' || c == previous) {
            dialog->page.scroll(c == ' ' ? 1 : -1);
        } else if (c == ok || c == '\r') {
            runDialogAction(*dialog, dialog->enter);
        } else if ((c == 'n' || c == 'N') && dialog->decline >= 0) {
            runDialogAction(*dialog, dialog->decline);
        } else if (c < 128) {
            const int record = dialog->page.shortcut(std::toupper(static_cast<unsigned char>(c)));
            if (record >= 0) {
                runDialogAction(*dialog, std::atoi(dialog->page.records[record].args[0].c_str()));
            }
        }
        return;
    }
    if (pickingDateTime) {
        if (c == 'q' || c == 'Q') {
            home();
            return;
        }
        auto result = dateTimeEditor.press(c, currentTime());
        if (c == 27 || c == ok) {
            keyboard.untoggleAllKeys();
        }
        if (result != DateTimeEditor::Result::Editing) {
            if (result == DateTimeEditor::Result::Save) {
                page.values[page.records[editId].args[1]] = dateTimeEditor.value();
                page.layout();
            }
            pickingDateTime = editing = false;
            keyboard.untoggleAllKeys();
        }
        return;
    }
    if (emojiPicker) {
        if (c == 27 || c == '\b') {
            emojiPicker = false;
            keyboard.untoggleAllKeys();
        } else if (c == ' ' || c == previous) {
            const auto pageSize = symbolsPerPage();
            const auto last = (emojiSymbols1.size() - 1) / pageSize * pageSize;
            symbolOffset = c == ' ' ? (symbolOffset == last ? 0 : symbolOffset + pageSize)
                                    : (symbolOffset == 0 ? last : symbolOffset - pageSize);
        } else if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) {
            const bool upper = c >= 'A' && c <= 'Z';
            const auto& symbols = upper ? emojiSymbols2 : emojiSymbols1;
            const size_t index = c - (upper ? 'A' : 'a');
            if (index >= symbolOffset && index < symbolOffset + symbolsPerPage() && index < symbols.size()) {
                editor.key(symbols[index]);
                emojiPicker = false;
                keyboard.untoggleAllKeys();
            }
        }
        return;
    }
    if (editing) {
        if (c == previous) {
            c = ' ';
        }
        if (c == picker) {
            emojiPicker = true;
            symbolOffset = 0;
            return;
        }
        if (editId == basicEditId) {
            basicEditorKey(c);
            return;
        }
        if (c == ok) {
            commitEdit();
            return;
        }
        if (c == 27) {
            editing = false;
            keyboard.untoggleAllKeys();
            editor = Editor { };
            return;
        }
        editor.key(c);
        return;
    }
    if (request && !request->detached && (job == Job::Page || job == Job::Login)) {
        return;
    }
    if (c == '?' && !notice.empty() && !httpDetails.empty()) {
        dialog(httpDetails, { });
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
        hw.transport.muteCalls(quiet() || enabled("mute") || callSpeakerLevel == 0);
        hw.modem.setCallVolume((quiet() || enabled("mute")) ? 0 : callSpeakerLevel);
        disk::save("/device.ini", disk::serialize(settings));
        return;
    }
    if (c == '\r' && view == View::Web && page.controls.size() == 1) {
        activate(page.controls.front().record);
        return;
    }
    if (view == View::Reader) {
        readerKey(c);
        return;
    }
    if (view == View::Files) {
        filesKey(c);
        return;
    }
    if (view == View::Contacts) {
        contactsKey(c);
        return;
    }
    if (c == 27 || c == 8) {
        stopMusic();
        backView();
        return;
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
    if (kbdLocked || (alarmRinging && !callVisible())) {
        return;
    }
    dirty = true;
    if (in.kind == ui::Input::Kind::Key) {
        if (in.key == ui::Key::Compose) {
            if (editing || callVisible() || dialogShowing()) {
                key(ok);
            } else if (view == View::Reader) {
                key('\b');
            } else if (!request) {
                smsPage();
            }
        } else if (in.key == ui::Key::Balloon) {
            if (!editing && !emojiPicker) {
                home();
            }
        } else if (view == View::Web && !editing && !dialogShowing() && !callVisible() && !request) {
            for (size_t i = 0; i < page.records.size(); ++i) {
                if (page.records[i].op == 'a' && page.records[i].args[0] == "op=star") {
                    activate(i);
                    break;
                }
            }
        }
        return;
    }
    if (in.kind == ui::Input::Kind::Touch) {
        hw.display.requestFullRefresh();
    }
}

void line(int y, const Text& t, bool inv = false) {
    for (int x = 0; x < width; ++x) {
        char32_t c = (x < int(t.size()) ? t[x] : U' ');
        if (c == inverseVideo[0]) {
            inv = !inv;
            continue;
        }
        hw.cell(x, y, c | (inv ? inverse : 0));
    }
}
void line(int y, const std::string& str, bool inv) {
    static Text t;
    decode(str, t);
    line(y, t, inv);
}
void bodyLine(int y, const std::string& str, bool inv) {
    Text text;
    decode(str, text);
    const auto size = viewTextSize();
    for (int x = 0; x < size.columns(); ++x) {
        const char32_t c = size_t(x) < text.size() ? text[x] : U' ';
        if (c == inverseVideo[0]) {
            inv = !inv;
        } else {
            hw.bodyCell(x, y, c | (inv ? inverse : 0), size);
        }
    }
}

const std::string& scrollFooterText() {
    static std::string scrollMsg(u8" SPC ⏷ | 🗚SPC ⏶ ");
    static std::string lockedMsg(u8" ⎇↲ 🔓");
    return kbdLocked ? lockedMsg : scrollMsg;
}


void drawCallDialog(const std::string& message, const std::string& buttons) {
    Text text;
    decode(message, text);
    const auto size = viewTextSize();
    if (size.large && !kbdLocked) {
        auto& offset = callDialogOffset;
        auto& next = callDialogNext;
        if (offset >= text.size()) {
            offset = 0;
        }
        size_t i = offset;
        for (int row = 1; row < size.rows() - 1 && i < text.size(); ++row) {
            int col = 0;
            while (col < size.columns() && i < text.size() && text[i] != U'\n') {
                hw.bodyCell(col++, row, text[i++], size);
            }
            if (i < text.size() && text[i] == U'\n') {
                ++i;
            }
        }
        next = i < text.size() ? i : 0;
        bodyLine(0, next || offset ? "─ SPC page ────" : "───────────────");
        bodyLine(size.rows() - 1, "───────────────");
        line(footer, buttons, true);
        return;
    }
    int x = 1, y = 4;
    size_t i = 0;
    for (; i < text.size() && y < (footer - 2); ++i) {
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
    if (percent > 88) {
        return u8"█";
    }
    if (percent > 75) {
        return u8"▇";
    }
    if (percent > 68) {
        return u8"▆";
    }
    if (percent > 50) {
        return u8"▅";
    }
    if (percent > 38) {
        return u8"▄";
    }
    if (percent > 25) {
        return u8"▃";
    }
    if (percent > 20 /*13*/) {
        return u8"▂";
    }
    return u8"!"; // u8"▁";
}

// line 0: status bar
// line 1: notice text
void drawStatusBar() {
    char clockText[8] { };
    time_t now = time(nullptr);
    struct tm t { };
    localtime_r(&now, &t);
    strftime(clockText, sizeof(clockText), "%H:%M  ", &t);

    static Text statusText;
    char bar[80];
    snprintf(
        bar,
        sizeof(bar),
        u8" %s 📶%s 📱%s 🔋%s%s   %s%s%s%s%s %s",
        unread != 0 ? "🔔" : "",
        barSymbol(wifiPercent()),
        barSymbol((int)hw.modem.signalBars() /*0..5*/ * 20),
        barSymbol(battery),
        charging ? u8"🔌" : " ",
        clockText,
        // u8"🔓",
        keyboard.mic ? u8"🎙" : " ",
        keyboard.shift ? u8"🗚" : " ",
        keyboard.sym ? u8"⎈" : " ",
        keyboard.alt ? (keyboard.altlock ? "⎇🔒" : u8"⎇🔓") : "  ",
        enabled("mute") ? "🔇" : u8"♪");

    decode(bar, statusText);
    line(0, statusText);
    line(1, notice);
}



void drawEditorRows(int first, int count) {
    const auto size = editor.textSize;
    auto focus     = editor.location(editor.cursor);
    size_t editTop = focus.row >= size_t(count) ? focus.row - count + 1 : 0;
    size_t start   = editor.rowStart(editTop);
    for (int y = 0; y < count; ++y) {
        size_t end = editor.rowEnd(start);
        for (size_t col = 0; col < size_t(size.columns()) && start + col <= end; ++col) {
            size_t index = start + col;
            char32_t c   = index < end && editor.text[index] != '\n'
                             ? (showPasswords ? '*' : editor.text[index])
                             : ' ';
            hw.cell(col * size.scale(), first + y * size.scale(),
                    c | (index == editor.cursor && editTop + y == focus.row ? inverse : 0),
                    size.scale());
        }
        if (end == start || (end == editor.text.size() && focus.row <= editTop + y)) {
            break;
        }
        start = end;
    }
}

static Text loadLockArt(const char* path) {
    if (sdOK && SD.exists(path)) {
        File file = SD.open(path);
        if (file && !file.isDirectory()) {
            return readLockScreen([&]() { return file.read(); });
        }
    }
    return { };
}

static void refreshLockArt() {
    auto art = lockArt(battery, unread || lockedSms);
    if (!lockedText.empty() && art == loadedArt) {
        return;
    }
    loadedArt = art;
    lockedText.clear();
    if (art != LockArt::Normal) {
        lockedText = loadLockArt(art == LockArt::Battery ? "/lock-battery.txt" : "/lock-bell.txt");
    }
    if (lockedText.empty()) {
        lockedText = loadLockArt("/lock.txt");
    }
    if (lockedText.empty()) {
        lockedText = U" Keyboard locked";
    }
}

static void drawPageBody(const Page& screen) {
    for (int y = 0; y < screen.textSize.rows(); ++y) {
        for (int x = 0; x < screen.textSize.columns(); ++x) {
            hw.bodyCell(x, y, screen.cell(x, y), screen.textSize);
        }
    }
}

void draw() {
    dirty = false;
    hw.display.beginFrame();
    if (alarmRinging && !callVisible()) {
        line(3, timerRinging ? "Timer done" : "Alarm", true);
        line(footer, "↲ Dismiss", true);
        hw.display.endFrame();
        return;
    }
    if (kbdLocked) {
        if (callVisible()) {
            drawCallDialog((incomingCall ? "Incoming call\n" : "Call connected\n") + caller, "Unlock for call controls");
        } else {
            refreshLockArt();
            for (size_t i = 1; i < lockedText.size(); ++i) {
                hw.cell(i % width, i / width, lockedText[i]);
            }
        }
        hw.cell(0, 0, lockUnreadGlyph(unread || lockedSms));
        line(footer, "⎇↲ : ", true);
        hw.display.endFrame();
        return;
    }

    drawStatusBar();

    if (callVisible()) {
        if (incomingCall) {
            drawCallDialog("Incoming call\n" + caller, "↲ Answer   N Decline");
        } else if (activeCall) {
            if (callAudioOpen) {
                const int gain = hw.modem.microphoneGain();
                const std::string micGain = hw.modem.microphoneGainBusy() ? "Waiting..."
                                            : gain < 0                   ? "Unavailable"
                                                                       : std::to_string(gain) + "/7";
                const auto speaker = (quiet() || enabled("mute")) ? std::string("Muted by mode")
                                                                  : std::to_string(callSpeakerLevel) + "/7";
                const std::string mic = hw.modem.microphoneEnabled() ? "On" : "Muted";
                if (viewTextSize().large) {
                    const auto level = (quiet() || enabled("mute")) ? std::string("Muted")
                                                                   : std::to_string(callSpeakerLevel) + "/7";
                    drawCallDialog("Call audio\nW/S Speaker " + level + "\nE/D Gain " + micGain
                                   + "\nM Mic " + mic,
                               "↲ Back   N End call");
                } else {
                    drawCallDialog("Call audio\n\nSpeaker " + speaker + "  W/S\nMic gain " + micGain
                                   + "  E/D\nMic " + mic + "  M",
                               "↲ Back   N End call");
                }
            } else {
                drawCallDialog("Call connected\n" + caller, "A Audio  N End call");
            }
        }
    } else if (const auto* dialog = currentDialog()) {
        drawPageBody(dialog->page);
        if (dialog->page.lastOffset()) {
            line(footer, scrollFooterText() + " | ⇦ Close", true);
        } else if (dialog->enter >= 0) {
            std::string keys = "↲ " + dialog->actions[dialog->enter].label;
            if (dialog->decline >= 0) {
                keys += " | N " + dialog->actions[dialog->decline].label;
            }
            line(footer, keys, true);
        } else {
            line(footer, "⇦ Close", true);
        }
    } else if (pickingDateTime) {
        int row = 2;
        for (const auto& text : dateTimeEditor.rows()) {
            line(row++, text);
        }
    } else if (emojiPicker) {
        const auto size = editor.textSize;
        if (size.large) {
            bodyLine(0, "Select symbol");
        } else {
            line(2, "Select a character");
        }
        const term::Text& symbols = keyboard.shift ? emojiSymbols2 : emojiSymbols1;
        const size_t pageSize = symbolsPerPage();
        for (size_t i = symbolOffset; i < symbols.size() && i - symbolOffset < pageSize; ++i) {
            const auto slot = i - symbolOffset;
            const int x = (slot % 2) * (size.columns() / 2), y = 1 + slot / 2;
            hw.bodyCell(x, y, (keyboard.shift ? 'A' : 'a') + i, size);
            hw.bodyCell(x + 2, y, symbols[i], size);
        }
        line(footer, symbols.size() > pageSize ? scrollFooterText() + " | ⇦ exit" : " ⇦ exit", true);
    } else if (view == View::Basic) {
        drawBasic();
    } else if (editing) {
        if (editor.textSize.large) {
            bodyLine(0, editTitle);
        } else {
            line(2, editTitle);
        }
        drawEditorRows(2 + editor.textSize.scale(), editor.textSize.rows() - 1);
        line(footer, "⎈↲ save | ⎈⇦ exit", true);
    } else if (view == View::Info && !page.textSize.large) {
        drawInfo();
    } else if (view == View::Files) {
        drawFiles();
    } else if (view == View::Contacts) {
        drawContacts();
    } else {
        if (view == View::Reader) {
            drawReader();
        } else {
            drawPageBody(page);
        }
        line(footer,
             request && !request->detached && (job == Job::Page || job == Job::Login)
                 ? (request->cellular ? "Connecting over cellular..."
                                      : "Connecting over Wi-Fi...")
             : view == View::Reader
                 ? readerFooter()
             : page.lastOffset() > 0 ? scrollFooterText() + " | Q 🏠"
             : view == View::Sms || view == View::Call ? "⇦ Back | Q 🏠"
                                                      : " Q 🏠",
             true);
    }
    hw.display.endFrame();
}
} // namespace client

using namespace client;
void setup() {
    setupSmsInbox();
    if (beginUsbMode()) {
        return;
    }
    Serial.begin(115200);
    Serial.printf("T-Deck Communicator\n");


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
    loadAlarms();
    std::string ini, tra;
    configured = disk::read("/device.ini", ini, 16384);
    if (configured) {
        settings = disk::parse(ini);
    }
    settings.erase(std::remove_if(settings.begin(), settings.end(),
                                  [](const disk::Setting& item) {
                                      return item.key.substr(0,
                                                             item.key.find("__"))
                                              == "sms_room"
                                          || item.key == "view_refresh_only__bool";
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
            {  "device",                      "timezone", defaultTimezone },
            { "network",     "poll_seconds__int_0_86400",            "15" },
            {  "device",   "keyboard_seconds__int_0_600",            "10" },
            {  "device", "frontlight_percent__int_0_100",            "31" },
            {  "device",   "keyboard_percent__int_0_100",            "31" },
            {  "device",           "always_80_mhz__bool",             "0" },
            {  "device",       "large_view_text__bool",              "0" },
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
    configTzTime(deviceTimezone().c_str(), "pool.ntp.org", "time.cloudflare.com");
    device();
    if (!configured) {
        say("Copy sd/ and ca.pem to card");
    }

    hw.display.requestFullRefresh();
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

static bool sleepUntilInput(uint32_t nap, bool watchRing) {
    nap = timerSleepLimit(alarmSleepLimit(nap));
    if (!nap) {
        return false;
    }
    const auto keyPin  = static_cast<gpio_num_t>(board::pin::kKeyboardInterrupt);
    const auto ringPin = static_cast<gpio_num_t>(board::pin::kModemRing);
    if (!digitalRead(keyPin) || (watchRing && (!digitalRead(ringPin) || Serial1.available()))) {
        return false;
    }
    const bool slept = gpio_wakeup_enable(keyPin, GPIO_INTR_LOW_LEVEL) == ESP_OK
        && (!watchRing || gpio_wakeup_enable(ringPin, GPIO_INTR_LOW_LEVEL) == ESP_OK)
        && esp_sleep_enable_gpio_wakeup() == ESP_OK
        && esp_sleep_enable_timer_wakeup(uint64_t(nap) * 1000) == ESP_OK
        && esp_light_sleep_start() == ESP_OK;
    if (slept && watchRing && esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_GPIO) {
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
    return slept;
}

static bool standbyBusy() {
    return alarmRinging || request || music.decoder || incomingCall || activeCall || hw.modem.hasPendingSms() || hw.modem.shuttingDown() || restartModem;
}

void lockedStandby(uint32_t now) {
    static uint32_t lastSleepAttempt = 0;
    static bool attempted            = false;
    const auto state                 = hw.modem.state();
    if (standbyBusy()) {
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
    if (WiFi.getMode() != WIFI_OFF || btOn || (mode == Mode::Bedtime && state == ModemState::Off)) {
        return;
    }
    uint32_t nap = 5000;
    if (mode == Mode::Normal && !token.empty() && !userId.empty() && pollInterval && now - lastPoll < pollInterval) {
        nap = std::min(nap, pollInterval - (now - lastPoll));
    }
    sleepUntilInput(nap, state == ModemState::Ready);
}

static void serviceKeyboard(bool stopOnUnlock = false) {
    board::KeyEvent k;
    for (int i = 0; i < 12 && hw.keys.next(k); ++i) {
        if (k.pressed) {
            auto inputMode = Keyboard::InputMode::Normal;
            if (!kbdLocked && view == View::Basic && editing && editId == basicEditId
                && !callVisible() && !dialogShowing() && !emojiPicker) {
                inputMode = BASIC::basicWantsNumber() ? Keyboard::InputMode::BasicNumber
                                                    : Keyboard::InputMode::Basic;
            }
            key(keyboard.press(k.code, inputMode));
            if (stopOnUnlock && !kbdLocked) {
                return;
            }
        }
    }
}

static bool readBatteryStatus() {
    const bool wasCharging  = charging;
    const int previousLevel = battery;
    uint16_t current, level;
    if (hw.bus.readRegister16(board::i2c::kFuelGauge, 0x0c, current)) {
        charging = int16_t(current) > 0;
    }
    if (hw.bus.readRegister16(board::i2c::kFuelGauge, 0x2c, level) && level <= 100) {
        battery = level;
    }
    return charging != wasCharging || battery != previousLevel;
}

static bool serviceLockedBedtime() {
    if (!kbdLocked || mode != Mode::Bedtime || hw.modem.state() != ModemState::Off
        || standbyBusy() || !pendingRequests.empty() || notificationPending || resumePlaylist
        || WiFi.getMode() != WIFI_OFF || btOn) {
        return false;
    }

    serviceKeyboard(true);
    if (!kbdLocked) {
        return false;
    }

    // Keep the battery deadline across keyboard wakes so a key press cannot
    // postpone the low-battery lock screen.
    constexpr uint32_t batteryCheckInterval = 60000;
    const uint32_t now                      = millis();
    if (now - lastStats >= batteryCheckInterval || (battery < 0 && dirty)) {
        lastStats = now;
        const auto previousArt = lockArt(battery, unread || lockedSms);
        readBatteryStatus();
        if (lockArt(battery, unread || lockedSms) != previousArt) {
            dirty = true;
        }
    }
    if (dirty) {
        draw();
    }
    setIdleClock(now - lastInput >= idleClockDelayMs);
    const uint32_t elapsed = millis() - lastStats;
    const uint32_t nap = elapsed < batteryCheckInterval ? batteryCheckInterval - elapsed : 1;
    if (!sleepUntilInput(nap, false)) {
        delay(2);
    }
    return true;
}

void loop() {
    if (serviceUsbMode()) {
        return;
    }
    const bool alarmDue = takeDueAlarm();
    const bool timerDue = takeDueTimer();
    if (alarmDue || timerDue) {
        alarmRinging      = true;
        timerRinging      = timerDue && !alarmDue;
        alarmStartedAt    = millis();
        alarmAudioRetryAt = alarmStartedAt;
        dirty             = true;
    }
    if (serviceLockedBedtime()) {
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
        hw.modem.setNotificationLed(unread != 0);
        const bool gainBusy = hw.modem.microphoneGainBusy();
        hw.modem.poll();
        if (callAudioOpen && gainBusy != hw.modem.microphoneGainBusy()) {
            dirty = true;
        }
        // USB CDC may be opened after the modem has already answered.
        static std::string printedLedReport;
        if (!Serial) {
            printedLedReport.clear();
        }
        // else if (printedLedReport != hw.modem.netlightReport()) {
        //     printedLedReport = hw.modem.netlightReport();
        //     Serial.printf("Modem LED: %s\n", printedLedReport.c_str());
        // }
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
        callDialogOffset = callDialogNext = 0;
        if (event.type != CallEventType::Connected) {
            callAudioOpen = false;
            if (activeCall && hw.modem.microphoneEnabled() != enabled("microphone")) {
                hw.modem.setMicrophone(enabled("microphone"));
            }
        }
        if (event.type == CallEventType::Incoming || (!incomingCall && !activeCall) || (event.type != CallEventType::Incoming && event.type != CallEventType::Connected)) {
            callMinimized = false;
        }
        caller       = phoneLabel(event.phone);
        incomingCall = event.type == CallEventType::Incoming;
        activeCall   = event.type == CallEventType::Connected;
        if (incomingCall) {
            declinedCall = false;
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
            if (event.type == CallEventType::Missed && !declinedCall) {
                saveMissedCall(event.phone);
            } else {
                say(event.reason);
            }
            declinedCall = false;
        }
        dirty = true;
    }
    finishSmsSubmission();
    SmsFailure failure;
    if (hw.modem.pollSendFailure(failure)) {
        say("SMS failed " + failure.reason);
    }
    if (notificationPending && !alarmRinging && !incomingCall && !activeCall && hw.modem.state() != ModemState::Dialing && hw.modem.state() != ModemState::RingingIn && hw.modem.state() != ModemState::InCall) {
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
    serviceAlarmAudio(millis());
    if (resumePlaylist && !alarmRinging && !music.decoder && !incomingCall && !activeCall && hw.modem.state() != ModemState::Dialing) {
        resumePlaylist = false;
        play();
    }
    serviceKeyboard();
    board::cst66xx::Report report;
    ui::Input in;
    if (frontlightOn(millis()) && hw.touch.poll(report)) {
        if (hw.decoder.decode(report, in)) {
            activity();
            touchInput(in);
        }
    }
    complete();
    if (!request && !pendingRequests.empty()) {
        auto pending = std::move(pendingRequests.front());
        pendingRequests.pop_front();
        startRequest(pending.kind, std::move(pending.fields));
    }
    finishPendingSettingsSave();
    now = millis();
    updateLights(now);
    if (now - lastStats >= 5000) {
        lastStats = now;
        int minute = time(nullptr) / 60;
        if (!kbdLocked && minute != lastMinute) {
            dirty      = true;
            lastMinute = minute;
        }
        if (readBatteryStatus()) {
            dirty = true;
        }
        if (view == View::Info && !kbdLocked) {
            refreshInfo();
        }
        bool online = networkReady();
        if (mode == Mode::Normal && autoOpen && online && !request && configured && !get("username").empty() && time(nullptr) > 1672531200 && view == View::Device && !lastInput && !kbdLocked && !dialogShowing()) {
            webHome();
        }
        if (online != wasOnline) {
            wasOnline = online;
            dirty     = true;
        }
    }
    if (now - lastQueue >= 5000) {
        lastQueue = now;
        queues();
    }
    if (!request && pollDue(now) && pollTransportReady(now) && time(nullptr) > 1672531200) {
        homePollPending = false;
        lastPoll        = now;
        if (revision.empty()) {
            startRequest(Job::Sync, {
                                        { "op", "sync" }
            });
        } else {
            startRequest(Job::Poll, {
                                        {  "user_id",   userId },
                                        { "revision", revision }
            });
        }
    }
    if (!alarmRinging) {
        serviceBasic(now);
        refreshTimers();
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
