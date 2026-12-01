#include "board.hpp"
#include "music.hpp"
#include "network.hpp"
#include "reader.hpp"
#include <Arduino.h>
#include <ArduinoJson.h>
#include <BLEDevice.h>
#include <Preferences.h>
#include <WiFi.h>
#include <cmath>
#include <esp_heap_caps.h>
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
enum class View { Device, Web, Settings, Files, Reader, Sms };
enum class Job { Login, Page, Poll, Sync, Forward };
View view = View::Device;
Job job;
std::unique_ptr<Request> request;
std::string token, userId, revision, ca, notice, filename,
    folder = "/documents", outFile;
std::vector<std::string> files;
size_t selected = 0, editTop = 0;
bool dirty = true, locked = false, editing = false, secret = false,
     choosing = false, sdOK = false, configured = false;
bool receiptSupport = false, autoOpen = true;
bool wasOnline = false, btOn = false, charging = false;
int lastMinute = -1;
int editId = -1, unread = 0, battery = -1;
uint32_t lastInput = 0, lastPoll = 0, lastStats = 0, lastQueue = 0;
std::string editTitle, modal, caller, settingsPath = "/device.ini";
disk::Ini documentSettings, documentTranslations;
bool incomingCall = false, activeCall = false;
std::function<void()> yes, no;
std::vector<std::string> playlist;
size_t track = 0;
std::string get(const std::string &name) {
  for (auto &r : settings)
    if (r.key.substr(0, r.key.find("__")) == name)
      return r.value;
  return {};
}
bool enabled(const char *key) { return get(key) == "1"; }
void say(std::string s) {
  notice = std::move(s);
  dirty = true;
}
void dialog(std::string title, std::function<void()> confirm,
            std::function<void()> cancel = {}) {
  modal = std::move(title);
  yes = std::move(confirm);
  no = std::move(cancel);
  dirty = true;
}
void decide(bool accept) {
  auto cb = accept ? std::move(yes) : std::move(no);
  yes = {};
  no = {};
  modal.clear();
  if (cb)
    cb();
  dirty = true;
}
void beginView(View v) {
  view = v;
  page = Page{};
  editing = choosing = false;
  modal.clear();
  yes = {};
  no = {};
  notice.clear();
  dirty = true;
}
void add(char op, std::initializer_list<std::string> args) {
  page.records.push_back({op, args});
  if (op != 'g' && op != 'h')
    page.records.push_back({'n', {}});
}
void act(std::string id, std::string label) { add('a', {id, label}); }
void field(char op, std::string label, std::string name, std::string value) {
  add(op, {label, name, value});
  if (op != 'b' || value == "1")
    page.values[name] = value;
}
void device() {
  beginView(View::Device);
  add('g', {"Communicator"});
  act("web", "Open server");
  act("settings", "Device settings");
  act("files", "Documents");
  act("sms", "SMS and calls");
  page.layout();
}
std::string label(std::string key) {
  const auto &names =
      settingsPath == "/device.ini" ? translations : documentTranslations;
  key = key.substr(0, key.find("__"));
  for (auto &r : names)
    if (r.group == get("language") && r.key == key) {
      key = r.value;
      break;
    }
  bool upper = true;
  for (char &c : key) {
    if (c == '_') {
      c = ' ';
      upper = true;
    } else if (upper) {
      c = toupper((unsigned char)c);
      upper = false;
    }
  }
  return key;
}
void settingsPage() {
  beginView(View::Settings);
  std::string group;
  for (auto &r :
       (settingsPath == "/device.ini" ? settings : documentSettings)) {
    if (group != r.group) {
      group = r.group;
      add('g', {label(group)});
    }
    auto pos = r.key.find("__");
    std::string type = pos == r.key.npos ? "" : r.key.substr(pos + 2);
    char op = type == "bool"   ? 'b'
              : type == "time" ? 't'
              : type == "date" ? 'd'
                               : 'i';
    field(op, label(r.key), r.group + "/" + r.key, r.value);
  }
  act("save", "Save settings");
  page.layout();
}
void smsPage(std::string number = {}) {
  beginView(View::Sms);
  add('g', {"Phone"});
  field('i', "Number", "number", number);
  field('I', "Message", "body", "");
  act("sendSms", "Send SMS");
  act("dial", "Call");
  page.layout();
}
void stopMusic();
void applySettings() {
  if (enabled("mute"))
    stopMusic();
  keyboard.german = get("language") == "de";
  if (enabled("wifi")) {
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    if (!get("ssid").empty())
      WiFi.begin(get("ssid").c_str(), get("wifi_password").c_str());
  } else
    WiFi.mode(WIFI_OFF);
  if (enabled("cellular"))
    hw.modem.begin();
  else
    hw.modem.shutdown();
  hw.io.set(board::leg::kRadioPower, enabled("lora"));
  hw.io.set(board::leg::kGnssPower, enabled("gps"));
  hw.io.set(board::leg::kMotionRail, enabled("gyroscope"));
  if (btOn != enabled("bluetooth")) {
    btOn = enabled("bluetooth");
    if (btOn)
      BLEDevice::init("Communicator");
    else
      BLEDevice::deinit(false);
  }
  hw.modem.setMicrophone(enabled("microphone"));
  hw.modem.setCallVolume(enabled("mute") ? 0 : 4);
}
void filesPage();
void saveSettings() {
  if (request) {
    say("Network request in progress");
    return;
  }
  auto updated = settingsPath == "/device.ini" ? settings : documentSettings;
  for (auto &r : updated) {

    std::string v = page.values[r.group + "/" + r.key];
    if (r.key.find("__bool") != v.npos)
      v = v.empty() ? "0" : "1";
    if (v.find_first_of("\r\n") != v.npos) {
      say("Values must fit one line");
      return;
    }
    auto at = r.key.find("__int_");
    if (at != r.key.npos) {
      long lo, hi;
      char *end;
      long n = strtol(v.c_str(), &end, 10);
      if (sscanf(r.key.substr(at + 6).c_str(), "%ld_%ld", &lo, &hi) != 2 ||
          v.empty() || *end || n < lo || n > hi) {
        say("Out of range: " + label(r.key));
        return;
      }
    }
    if (settingsPath == "/device.ini" && r.key == "endpoint" &&
        !endpointOK(v)) {
      say("Enter an HTTPS index.php URL");
      return;
    }
    auto suffix = r.key.find("__");
    std::string type = suffix == r.key.npos ? "" : r.key.substr(suffix + 2);
    if (type == "int" || type == "number" || type.rfind("number_", 0) == 0) {
      char *end = nullptr;
      double value = strtod(v.c_str(), &end), lo, hi;
      if (v.empty() || *end || !std::isfinite(value) ||
          (type == "int" && v.find_first_of(".eE") != v.npos) ||
          (sscanf(type.c_str(), "number_%lf_%lf", &lo, &hi) == 2 &&
           (value < lo || value > hi))) {
        say("Invalid number: " + label(r.key));
        return;
      }
    }
    if (type == "date" && !v.empty()) {
      int year, month, day;
      char tail;
      bool valid =
          sscanf(v.c_str(), "%4d-%2d-%2d%c", &year, &month, &day, &tail) == 3 &&
          v.size() == 10 && v[4] == '-' && v[7] == '-' && month >= 1 &&
          month <= 12 && day >= 1;
      const int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
      if (valid) {
        int extra =
            month == 2 && year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
        valid = day <= days[month - 1] + extra;
      }
      if (!valid) {
        say("Use YYYY-MM-DD");
        return;
      }
    }
    if (type == "time" && !v.empty()) {
      int h, m;
      char tail;
      if (v.size() != 5 || v[2] != ':' ||
          sscanf(v.c_str(), "%2d:%2d%c", &h, &m, &tail) != 2 || h < 0 ||
          h > 23 || m < 0 || m > 59) {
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
    say("Settings saved");
    return;
  }
  std::string identity = get("endpoint") + "\n" + get("username");
  settings = std::move(updated);
  if (identity != get("endpoint") + "\n" + get("username")) {
    prefs.remove("token");
    token.clear();
    receiptSupport = false;
    userId.clear();
    revision.clear();
  }
  applySettings();
  device();
  say("Settings saved");
}
void filesPage() {
  beginView(View::Files);
  files.clear();
  File dir = SD.open(folder.c_str());
  for (File f = dir.openNextFile(); f && files.size() < 512;
       f = dir.openNextFile()) {
    std::string n = f.name();
    if (disk::basenameOK(n))
      files.push_back(n + (f.isDirectory() ? "/" : ""));
  }
  std::sort(files.begin(), files.end());
  if (selected >= files.size())
    selected = 0;
  add('g', {"Documents"});
  add('T', {folder});
  add('T', {"Space select | Enter open | N new | E edit | DEL delete"});
  for (size_t i = 0; i < files.size(); ++i)
    act("file" + std::to_string(i), (i == selected ? "> " : "  ") + files[i]);
  page.layout();
  if (!files.empty())
    page.offset = std::max(0, page.controls[selected].row - height + 1);
}
bool audioFile(const std::string &s) {
  auto p = s.rfind('.');
  if (p == s.npos)
    return false;
  auto e = s.substr(p);
  for (auto &c : e)
    c = tolower(c);
  return e == ".mp3" || e == ".wav";
}
void stopMusic() {
  if (music.decoder) {
    music.stop();
    hw.io.set(board::leg::kAmplifier, false);
  }
}
void play() {
  if (track >= playlist.size()) {
    stopMusic();
    say("Playback finished");
    return;
  }
  std::string p = playlist[track];
  auto ext = p.substr(p.rfind('.'));
  for (char &c : ext)
    c = tolower(c);
  if (activeCall || incomingCall || enabled("mute") ||
      !music.start(p, ext == ".mp3")) {
    stopMusic();
    say("Audio unavailable");
    return;
  }
  hw.io.set(board::leg::kAudioSelect, false);
  hw.io.set(board::leg::kAmplifier, true);
  say("Playing " + p);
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
  editor = std::move(next);
  editId = id;
  editTitle = title;
  secret = hide;
  editing = true;
  dirty = true;
}
void openFile(bool edit) {
  if (files.empty())
    return;
  auto name = files[selected];
  std::string path = folder + "/" + name;
  if (name.back() == '/') {
    if (edit)
      return;
    folder = path.substr(0, path.size() - 1);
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
    if (disk::read(path + ".tra", contents, 16384))
      documentTranslations = disk::parse(contents);
    settingsPath = path;
    settingsPage();
    return;
  }
  if (audioFile(name) && !edit) {
    playlist.clear();
    for (size_t i = selected; i < files.size(); ++i)
      if (audioFile(files[i]))
        playlist.push_back(folder + "/" + files[i]);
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
    editor = std::move(next);
    filename = path;
    editId = -2;
    editTitle = name;
    editing = true;
    secret = false;
    dirty = true;
    if (trimmed)
      say("Trimmed to 1M characters");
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
    editor = Editor{};
    filesPage();
    return;
  }
  if (view == View::Web && editor.text.size() > 32000) {
    say("Server limit: 32000 characters");
    return;
  }
  auto v = encode(editor.text);
  if (editId == -1) {
    if (!disk::basenameOK(v) || disk::exists(folder + "/" + v)) {
      say("Use a new ASCII filename");
      return;
    }
    if (!disk::save(folder + "/" + v, "")) {
      say("Create failed");
      return;
    }
    filesPage();

  } else {
    auto &r = page.records[editId];
    page.values[r.args[1]] = v;
    page.layout();
    editing = false;
  }
  editor = Editor{};
  dirty = true;
}
bool startRequest(Job kind, Fields fields) {
  if (request) {
    if (kind != Job::Poll)
      say("Network request in progress");
    return false;
  }
  if (WiFi.status() != WL_CONNECTED) {
    say("Wi-Fi offline");
    return false;
  }
  if (!endpointOK(get("endpoint")) || ca.empty()) {
    say("Check endpoint and /ca.pem");
    return false;
  }
  auto r = std::make_unique<Request>();
  r->url = get("endpoint");
  r->cert = ca;
  if (kind == Job::Poll) {
    r->url = r->url.substr(0, r->url.rfind('/') + 1) + "poll.php";
  } else {
    fields["native_layout"] = "grid1";
    fields["format"] = "native";
    fields["width"] = "30";
    fields["height"] = "40";
    fields.erase("bearer");
    if (kind != Job::Login) {
      r->token = token;
      fields["bearer"] = token;
    }
  }
  r->fields = std::move(fields);
  job = kind;
  request = std::move(r);
  if (xTaskCreate(postTask, "communicator-http", 12288, request.get(), 1,
                  nullptr) != pdPASS) {
    request.reset();
    say("Insufficient network memory");
    return false;
  }
  dirty = true;
  return true;
}
void webHome() {
  autoOpen = false;
  if (token.empty())
    startRequest(Job::Login, {{"op", "login"},
                              {"user", get("username")},
                              {"password", get("password")}});
  else
    startRequest(Job::Page, {{"op", "open"}});
}
void complete() {
  if (!request || !request->done.load())
    return;
  auto r = std::move(request);
  auto &rep = r->reply;
  dirty = true;
  if (rep.code == 401 && job != Job::Poll) {
    token.clear();
    receiptSupport = false;
    userId.clear();
    revision.clear();
    prefs.remove("token");
    if (job != Job::Login) {
      say("Session expired. Open server to sign in");
      return;
    }
  }
  if (!rep.error.empty() || rep.code < 200 || rep.code >= 300) {
    std::string why = rep.error;
    Page err;
    if (why.empty() && err.parse(rep.body)) {
      for (auto &rec : err.records)
        if (rec.op == 'T')
          why += " " + rec.args[0];
    }
    say("HTTP " + std::to_string(rep.code) + " " + why);
    return;
  }
  if (!rep.user.empty() && job != Job::Poll)
    userId = rep.user;
  if (job == Job::Page) {
    if (rep.code == 204 && r->fields["route"] == "op=logout") {
      prefs.remove("token");
      token.clear();
      receiptSupport = false;
      userId.clear();
      revision.clear();
      device();
      return;
    }
    Page next;
    if (rep.type.find("text/plain") != 0 || !next.parse(rep.body)) {
      say("Invalid native page");
      return;
    }
    receiptSupport = next.values.count("sms_receipts") &&
                     next.values.at("sms_receipts") == "1";
    for (auto &rec : next.records)
      if (rec.op == 's' && rec.args[0] == "sms") {
        const auto &id = rec.args[1];
        if (id.size() == 32 &&
            id.find_first_not_of("0123456789abcdef") == id.npos) {
          std::string data;
          if (disk::read("/incomming/" + id + ".ini", data, 32768) ||
              disk::read("/outgoing/" + id + ".ini", data, 32768)) {
            auto body = data.find("\n[body]\n");
            if (body != data.npos)
              rec = {'T', {data.substr(body + 8)}};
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
    if (rep.type.find("text/plain") != 0 || !ack.parse(rep.body) ||
        ack.values["sms_ack"] != r->fields["sms_receipt"]) {
      say("Unconfirmed SMS upload");
      return;
    }
    if (!SD.remove(outFile.c_str()))
      say("SMS uploaded; queue removal failed");
    return;
  }
  if (rep.code == 204 && job == Job::Poll)
    return;
  JsonDocument json;
  if (rep.type.find("application/json") != 0 ||
      deserializeJson(json, rep.body)) {
    say("Invalid server JSON");
    return;
  }
  if (job == Job::Poll) {
    if (json["sync"] == true)
      startRequest(Job::Sync, {{"op", "sync"}});
    return;
  }
  if (job == Job::Sync) {
    if (!json["unread"].is<JsonArray>() ||
        !json["revision"].is<const char *>()) {
      say("Invalid sync reply");
      return;
    }
    revision = json["revision"].as<std::string>();
    unread = json["unread"].size();
    if (unread)
      say(json["unread"][0]["title"] | "Unread message");
    return;
  }
  if (!json["bearer"].is<const char *>()) {
    say("Login returned no bearer");
    return;
  }
  token = json["bearer"].as<std::string>();
  prefs.remove("token");
  prefs.putString("identity",
                  (get("endpoint") + "\n" + get("username")).c_str());
  prefs.putString("token", token.c_str());
  startRequest(Job::Page, {{"op", "open"}});
}
std::string plain(std::string s) {
  for (char &c : s)
    if ((unsigned char)c < 32)
      c = ' ';
  return s;
}
std::string firstFile(const char *dir) {
  File root = SD.open(dir);
  for (File f = root.openNextFile(); f; f = root.openNextFile()) {
    std::string n = f.name();
    if (!f.isDirectory() && n.size() == 36 && n.substr(32) == ".ini" &&
        n.substr(0, 32).find_first_not_of("0123456789abcdef") == n.npos)
      return n;
  }
  return {};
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
  if (!haveSms)
    haveSms = hw.modem.pollSms(pendingSms);
  if (!haveSms)
    return;
  std::string id = randomId(),
              data = "[message]\nid=" + id +
                     "\nprotocol=sms\nsender=" + plain(pendingSms.phone) +
                     "\ntimestamp=" + std::to_string(pendingSms.timestamp) +
                     "\n\n[body]\n" + pendingSms.body;
  if (disk::save("/incomming/" + id + ".ini", data))
    haveSms = false;
  else
    say("Cannot store incoming SMS");
}
void queues() {
  if (!modal.empty() || editing || incomingCall || activeCall || locked ||
      request || !sdOK)
    return;
  std::string n = firstFile("/incomming"), data;
  if (!n.empty()) {
    std::string p = "/incomming/" + n;
    if (!disk::read(p, data, 32768))
      return;
    auto at = data.find("\n[body]\n");
    if (at == data.npos) {
      say("Invalid SMS file");
      return;
    }
    std::string dest = get("endpoint") + "\naccount=" + get("username") +
                       "\nroom=" + get("sms_room");
    std::string clean = data.substr(0, at) + "\nendpoint=" + dest +
                        "\n[body]\n" + plain(data.substr(at + 8));
    dialog(
        "Forward to room " + get("sms_room") + "?\n" + data.substr(at + 8) +
            "\nY Save   N Delete",
        [p, n, clean]() {
          if (atoi(get("sms_room").c_str()) <= 0) {
            say("Set an SMS room first");
            return;
          }
          if (disk::save("/outgoing/" + n, clean) && SD.remove(p.c_str()))
            say("SMS queued");
          else
            say("Queue write failed");
        },
        [p]() {
          if (!SD.remove(p.c_str()))
            say("Delete failed");
        });
    return;
  }
  if (!receiptSupport || token.empty() || WiFi.status() != WL_CONNECTED ||
      atoi(get("sms_room").c_str()) <= 0)
    return;
  n = firstFile("/outgoing");
  if (n.empty())
    return;
  outFile = "/outgoing/" + n;
  if (!disk::read(outFile, data, 32768))
    return;
  auto body = data.find("\n[body]\n"), sender = data.find("\nsender=");
  if (body == data.npos || sender == data.npos)
    return;
  std::string expected = "\nendpoint=" + get("endpoint") +
                         "\naccount=" + get("username") +
                         "\nroom=" + get("sms_room");
  if (data.substr(0, body).find(expected + "\n") == data.npos &&
      (body < expected.size() ||
       data.compare(body - expected.size(), expected.size(), expected) != 0)) {
    say("Queued SMS destination changed");
    return;
  }
  sender += 8;
  std::string phone = data.substr(sender, data.find('\n', sender) - sender);
  startRequest(Job::Forward, {{"route", "op=send"},
                              {"room_id", get("sms_room")},
                              {"title", "SMS " + phone},
                              {"body", data.substr(body + 8)},
                              {"sms_receipt", n.substr(0, 32)}});
}
void activate(int id) {
  if (id < 0 || size_t(id) >= page.records.size())
    return;
  Record r = page.records[id];
  auto &a = r.args;
  if (r.op == 'b') {
    if (page.values.count(a[1]))
      page.values.erase(a[1]);
    else
      page.values[a[1]] = "1";
    page.layout();
    dirty = true;
    return;
  }
  if (r.op != 'a') {
    auto c =
        std::find_if(page.controls.begin(), page.controls.end(),
                     [&](const Control &c) { return c.record == size_t(id); });
    if (c != page.controls.end())
      page.offset = std::min(
          c->row, std::max(0, int(page.cells.size() / width) - height));
    bool hide = a[1].find("password") != std::string::npos;
    auto value = page.values[a[1]];

    startEdit(id, a[0], value, r.op == 'I', hide);
    return;
  }
  std::string target = a[0];
  if (view == View::Web) {
    if (target.rfind("tel:", 0) == 0 || target.rfind("sms:", 0) == 0) {
      auto number = target.substr(4);
      bool dial = target[0] == 't';
      dialog((dial ? "Dial " : "Compose SMS to ") + number + "?",
             [number, dial]() {
               if (dial) {
                 stopMusic();
                 say(hw.modem.dial(number) ? "Dialing" : "Call unavailable");
               } else
                 smsPage(number);
             });
      return;
    }
    auto send = [target]() {
      Fields f = page.values;
      f["route"] = target;
      startRequest(Job::Page, std::move(f));
    };
    if (enabled("confirm_submit"))
      dialog(a[1] + "?", send);
    else
      send();
    return;
  }
  if (view == View::Files && target.rfind("file", 0) == 0) {
    selected = atoi(target.c_str() + 4);
    openFile(false);
    return;
  }
  if (target == "settings") {
    settingsPath = "/device.ini";
    settingsPage();
  } else if (target == "web")
    webHome();
  else if (target == "files") {
    folder = "/documents";
    selected = 0;
    filesPage();
  } else if (target == "sms")
    smsPage();
  else if (target == "save")
    dialog("Save settings?", saveSettings);
  else if (target == "sendSms" || target == "dial") {
    std::string number = page.values["number"], body = page.values["body"];
    dialog(a[1] + " " + number + "?", [number, body, target]() {
      if (target == "dial") {
        stopMusic();
        say(hw.modem.dial(number) ? "Dialing" : "Call unavailable");
      } else
        say(hw.modem.sendSms(number, body) ? "SMS queued at modem"
                                           : "SMS unavailable");
    });
  }
}
const Text symbols = U"äöüÄÖÜß€©°✓✗★♥→←↑↓☺😀";
void home() {
  if (view == View::Web)
    webHome();
  else
    device();
}
void key(uint32_t c) {
  lastInput = millis();
  digitalWrite(board::pin::kFrontlight,
               atoi(get("backlight_seconds").c_str()) > 0);
  dirty = true;
  if (c == term::lock) {
    locked = !locked;
    return;
  }
  if (locked || !c)
    return;
  if (incomingCall || activeCall) {
    if (incomingCall && (c == 'y' || c == 'Y' || c == ok || c == '\r'))
      hw.modem.answer();
    if (c == 'n' || c == 'N' || c == 27)
      hw.modem.hangup();
    return;
  }
  if (!modal.empty()) {
    if (c == 'y' || c == 'Y' || c == ok || c == '\r')
      decide(true);
    else if (c == 'n' || c == 'N')
      decide(false);
    else if (c == 27) {
      modal.clear();
      yes = {};
      no = {};
    }
    return;
  }
  if (choosing) {
    if (c == 27)
      choosing = false;
    else if (c >= 'a' && c < 'a' + symbols.size()) {
      editor.key(symbols[c - 'a']);
      choosing = false;
    }
    return;
  }
  if (editing) {
    if (c == previous)
      c = ' ';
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
      editor = Editor{};
      return;
    }
    editor.key(c);
    return;
  }
  if (request && (job == Job::Page || job == Job::Login))
    return;
  if (c == mute) {
    for (auto &r : settings)
      if (r.key == "mute__bool")
        r.value = r.value == "1" ? "0" : "1";
    stopMusic();
    hw.modem.setCallVolume(enabled("mute") ? 0 : 4);
    disk::save("/device.ini", disk::serialize(settings));
    return;
  }
  if (c == '\r' && view == View::Web && page.controls.size() == 1) {
    activate(page.controls.front().record);
    return;
  }
  if (c == 27) {
    if (view == View::Files && folder != "/documents") {
      folder.resize(folder.rfind('/'));
      filesPage();
    } else {
      stopMusic();
      device();
    }
    return;
  }
  if (c == 'q' || c == 'Q') {
    home();
    return;
  }
  if (view == View::Reader) {
    if (c == ' ' || c == previous) {
      if (!reader.turn(c == previous))
        say("Read failed");
    }
    return;
  }
  if (view == View::Files) {
    if (c == 'n' || c == 'N') {
      startEdit(-1, "New filename", "", false);
      return;
    }
    if (c == ' ' || c == previous) {
      if (!files.empty())
        selected =
            (selected + (c == ' ' ? 1 : files.size() - 1)) % files.size();
      filesPage();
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
      if (n.back() == '/') {
        say("Select a regular file");
        return;
      }
      dialog("Delete " + n + "?", [n]() {
        bool done = SD.remove((folder + "/" + n).c_str());
        filesPage();
        if (!done)
          say("Delete failed");
      });
      return;
    }
  }
  if (c == ' ' || c == previous || c == up || c == down) {
    page.scroll(c == ' ' || c == down ? 1 : -1);
    return;
  }
  if (c < 128)
    activate(page.shortcut(toupper(c)));
}
void touchInput(ui::Input in) {
  if (locked)
    return;
  lastInput = millis();
  digitalWrite(board::pin::kFrontlight,
               atoi(get("backlight_seconds").c_str()) > 0);
  dirty = true;
  if (in.kind == ui::Input::Kind::Key) {
    if (in.key == ui::Key::Compose) {
      if (editing || incomingCall || !modal.empty())
        key(ok);
      else if (view == View::Reader)
        device();
      else if (!request)
        smsPage();
    } else if (in.key == ui::Key::Inbox) {
      if (!editing && modal.empty() && !incomingCall && !activeCall && !request)
        home();
    } else if (view == View::Web && !editing && modal.empty() &&
               !incomingCall && !activeCall && !request) {
      for (size_t i = 0; i < page.records.size(); ++i)
        if (page.records[i].op == 'a' && page.records[i].args[0] == "op=star") {
          activate(i);
          break;
        }
    }
    return;
  }
  int x = in.x / 8, y = in.y / 8;
  if (incomingCall || activeCall || !modal.empty()) {
    if (y >= 36)
      key(x < 15 ? 'y' : 'n');
    return;
  }
  if (choosing) {
    if (y >= 3 && y < 3 + (int)symbols.size())
      key('a' + y - 3);
    return;
  }
  if (editing) {
    if (y == 39)
      key(ok);
    else if (y >= 2)
      editor.position(editTop + y - 2, x);
    return;
  }
  if (request && (job == Job::Login || job == Job::Page))
    return;
  if (y < 2) {
    if (x < 3)
      home();
    else
      device();
    return;
  }
  if (x == 0 || x == 29) {
    key(x == 0 ? previous : ' ');
    return;
  }
  if (view != View::Reader)
    activate(page.hit(x, y - 2));
}
void line(int y, const std::string &str, bool inv = false) {
  Text t;
  decode(str, t);
  for (int x = 0; x < width; ++x)
    hw.cell(x, y, (x < int(t.size()) ? t[x] : ' ') | (inv ? inverse : 0));
}
void wrapped(int y, const std::string &str) {
  Editor e;
  decode(str, e.text);
  for (size_t start = 0; start < e.text.size() && y < 36;) {
    size_t end = e.rowEnd(start);
    size_t count = end - start - (e.text[end - 1] == '\n');
    line(y++, encode(e.text.substr(start, count)));
    start = end;
  }
}
void draw() {
  dirty = false;
  hw.display.beginFrame();
  time_t now = time(nullptr);
  struct tm t{};
  gmtime_r(&now, &t);
  char bar[80];
  snprintf(
      bar, sizeof(bar), "Q %02d:%02d W%d C%d B%d%%%s %s%s%s%s%s", t.tm_hour,
      t.tm_min,
      WiFi.status() == WL_CONNECTED ? std::clamp((WiFi.RSSI() + 100) / 10, 0, 5)
                                    : 0,
      hw.modem.signalBars(), battery, charging ? "+" : "",
      locked ? "LOCK " : "", keyboard.shift ? "S" : "", keyboard.alt ? "A" : "",
      keyboard.sym ? "Y" : "", enabled("mute") ? " M" : "");
  line(0, bar, true);
  line(1, editing                ? editTitle
          : view == View::Reader ? reader.path
          : notice.empty()       ? "Communicator"
                                 : notice);
  if (incomingCall || activeCall || !modal.empty()) {
    wrapped(4, incomingCall ? "Incoming call\n" + caller
               : activeCall ? "Call connected\n" + caller
                            : modal);
    line(37,
         incomingCall ? "Y Accept          N Deny"
         : activeCall ? "                  N End call"
                      : "Y Confirm         N Decline",
         true);
  } else if (choosing) {
    line(2, "Select a character");
    for (size_t i = 0; i < symbols.size(); i++)
      line(i + 3, std::string(1, 'a' + i) + " " + encode({symbols[i]}));
  } else if (editing) {
    auto focus = editor.location(editor.cursor);
    editTop = focus.row >= height ? focus.row - height + 1 : 0;
    size_t start = editor.rowStart(editTop);
    for (int y = 0; y < height; ++y) {
      size_t end = editor.rowEnd(start);
      for (size_t col = 0; col < width && start + col <= end; ++col) {
        size_t index = start + col;
        char32_t c = index < end && editor.text[index] != '\n'
                         ? (secret ? '*' : editor.text[index])
                         : ' ';
        hw.cell(col, 2 + y,
                c | (index == editor.cursor && editTop + y == focus.row
                         ? inverse
                         : 0));
      }
      if (end == start ||
          (end == editor.text.size() && focus.row <= editTop + y))
        break;
      start = end;
    }
    line(39, notice.empty() ? "Sym+Enter save | Sym+Del exit" : notice, true);
  } else {
    for (int y = 0; y < height; y++)
      for (int x = 0; x < width; x++) {
        int i = y * width + x;
        char32_t c =
            view == View::Reader
                ? (size_t(i) < reader.visible.size() ? reader.visible[i] : ' ')
                : page.cell(x, y);
        hw.cell(x, y + 2, c);
      }
    line(39,
         request && (job == Job::Page || job == Job::Login) ? "Connecting..."
         : view == View::Reader ? "Space next | Sym+Del home"
                                : "Space scroll | Sym+Del device",
         true);
  }
  hw.display.endFrame();
}
} // namespace
void setup() {
  Serial.begin(115200);
  if (psramFound())
    heap_caps_malloc_extmem_enable(1024);
  sdOK = hw.begin();
  prefs.begin("communicator", false);
  std::string ini, tra;
  configured = disk::read("/device.ini", ini, 16384);
  if (configured)
    settings = disk::parse(ini);
  if (disk::read("/device.ini.tra", tra, 16384))
    translations = disk::parse(tra);
  disk::read("/ca.pem", ca, 16384);
  if (sdOK) {
    SD.mkdir("/documents");
    SD.mkdir("/incomming");
    SD.mkdir("/outgoing");
  }
  if (std::string(prefs.getString("identity").c_str()) ==
      get("endpoint") + "\n" + get("username"))
    token = prefs.getString("token").c_str();
  applySettings();
  configTime(0, 0, "pool.ntp.org", "time.cloudflare.com");
  device();
  if (!configured)
    say("Copy sd/ and ca.pem to card");
}
void loop() {
  uint32_t now = millis();
  hw.modem.poll();
  CallEvent event;
  while (hw.modem.pollCallEvent(event)) {
    caller = event.phone;
    incomingCall = event.type == CallEventType::Incoming;
    activeCall = event.type == CallEventType::Connected;
    if (incomingCall || activeCall)
      stopMusic();
    else
      say("Call ended " + event.reason);
    dirty = true;
  }
  SmsFailure failure;
  if (hw.modem.pollSendFailure(failure))
    say("SMS failed " + failure.reason);
  music.output.full = false;
  if (music.decoder && !music.decoder->loop()) {
    stopMusic();
    ++track;
    play();
  }
  board::KeyEvent k;
  for (int i = 0; i < 12 && hw.keys.next(k); ++i)
    if (k.pressed)
      key(keyboard.press(k.code));
  board::cst66xx::Report report;
  ui::Input in;
  if (hw.touch.poll(report) && hw.decoder.decode(report, in))
    touchInput(in);
  complete();
  if (now - lastStats >= 5000) {
    lastStats = now;
    uint16_t level, current;
    int minute = time(nullptr) / 60;
    if (minute != lastMinute) {
      dirty = true;
      lastMinute = minute;
    }
    if (hw.bus.readRegister16(board::i2c::kFuelGauge, 0x0c, current)) {
      bool state = int16_t(current) > 0;
      if (state != charging) {
        charging = state;
        dirty = true;
      }
    }

    if (hw.bus.readRegister16(board::i2c::kFuelGauge, 0x2c, level) &&
        level <= 100 && battery != level) {
      battery = level;
      dirty = true;
    }
    bool online = WiFi.status() == WL_CONNECTED;
    if (autoOpen && online && !request && configured &&
        !get("username").empty() && time(nullptr) > 1672531200 && !ca.empty() &&
        view == View::Device && !lastInput && !locked && modal.empty())
      webHome();
    if (online != wasOnline) {
      wasOnline = online;
      dirty = true;
    }
    if (now - lastInput >
        uint32_t(atoi(get("backlight_seconds").c_str())) * 1000)
      digitalWrite(board::pin::kFrontlight, LOW);
  }
  if (now - lastQueue >= 5000) {
    lastQueue = now;
    inbox();
    queues();
  }
  if (!request && !token.empty() && !userId.empty() &&
      WiFi.status() == WL_CONNECTED && now - lastPoll >= 15000) {
    lastPoll = now;
    startRequest(Job::Poll, {{"user_id", userId}, {"revision", revision}});
  }
  if (dirty)
    draw();
  delay(2);
}
