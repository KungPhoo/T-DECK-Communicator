#pragma once
#include "../terminal.hpp"
#include "../storage.hpp"
#include <functional>

class Preferences;
struct Hardware;

namespace client {
using namespace term;

enum class View { Device,
                  Web,
                  Settings,
                  Files,
                  Reader,
                  Contacts,
                  Sms,
                  Call,
                  Modes,
                  Alarms,
                  AlarmClock,
                  Timers,
                  Info,
                  Basic };
enum class Job { Login,
                 Page,
                 Poll,
                 Sync,
                 Contacts,
                 Forward };
enum class Mode : uint8_t { Normal,
                            Bedtime,
                            Quiet };

extern View view;
extern Mode mode;
extern Page page;
extern Editor editor;
extern Keyboard keyboard;
extern Hardware hw;
extern Preferences prefs;
extern disk::Ini settings, translations, documentSettings, documentTranslations;
extern std::string settingsPath, editTitle, notice, negotiatedSmsRoom, token, ca, outFile;

struct DialogAction {
    std::string label;
    std::function<void()> run;
    bool keepOpen = false;
};
bool dialogShowing();
extern bool dirty, editing, showPasswords, sdOK, autoOpen, kbdLocked;
extern bool incomingCall, activeCall, callMinimized, charging, btOn;
extern bool resumePlaylist, notificationPending;
extern int battery, unread, editId;
extern int64_t nextEventAt;
extern uint32_t pollInterval;
extern std::vector<std::string> playlist;
extern size_t track;
bool callVisible();
bool networkBusy();
bool networkReady();
bool startRequest(Job kind, Fields fields);
void clearSession();
void applySettings();
bool quiet();
bool radiosAllowed();
bool enabled(const char* key);
std::string get(const std::string& name);
term::ViewTextSize viewTextSize();
void beginView(View v);
void pushView(View v);
void backView();
void resetScreens();
void add(char op, std::initializer_list<std::string> args);
void br();
void act(std::string id, std::string label);
void field(char op, std::string label, std::string name, std::string value);
void say(std::string message);
void dialog(std::string title, std::function<void()> confirm, std::function<void()> cancel = { });
void showDialog(std::string message, std::vector<DialogAction> actions,
                int enter = -1, int decline = -1);
void showListHelp(bool files);
void startEdit(int id, std::string title, std::string value, bool multi, bool hide = false);
void line(int y, const std::string& text, bool inverse = false);
void bodyLine(int y, const std::string& text, bool inverse = false);
const std::string& scrollFooterText();
void draw();
void drawEditorRows(int first, int count);
int wifiPercent();
void flashMessage(bool sms = false);
void play();
void stopMusic();
} // namespace client
