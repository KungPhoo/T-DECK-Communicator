#pragma once
#include <string>
#include <cstdint>

namespace client {
constexpr int basicEditId = -3;
void openBasic(const std::string& path = { });
void closeBasic();
void serviceBasic(uint32_t now);
void stopBasic();
void basicEditorKey(uint32_t key);
void submitBasic();
void drawBasic();
void device();
void openDeviceApp(const std::string& target);
void webHome();
void webAction(const std::string& target, const std::string& title);
void settingsPage();
void saveSettings();
void finishPendingSettingsSave();
void smsPage(std::string number = { });
void callPage(std::string number = { });
void finishSmsSubmission();
void phoneAction(const std::string& target, const std::string& title);
void setupSmsInbox();
void loadContacts();
void openContacts();
void contactsKey(uint32_t key);
void drawContacts();
void downloadContacts();
void receiveContacts(const std::string& body);
std::string phoneLabel(const std::string& number);
void layoutPhone();
void saveMissedCall(const std::string& number);
void queues();
void modesPage();
void modeAction(const std::string& target);
void alarmsPage();
void alarmAction(const std::string& target);
void loadAlarms();
void resetAlarmSchedule();
bool takeDueAlarm();
uint32_t alarmSleepLimit(uint32_t duration);
void openTimers();
void refreshTimers(bool force = false);
void timerAction(const std::string& target);
bool takeDueTimer();
uint32_t timerSleepLimit(uint32_t duration);
void openDocuments();
void filesPage();
void filesKey(uint32_t key);
void drawFiles();
void selectFile(const std::string& path);
void commitFileEdit();
void openReader(const std::string& path, bool fromHome = false);
void readerKey(uint32_t key);
void drawReader();
std::string readerFooter();
void refreshInfo();
void drawInfo();
void openUsbDrive();
bool beginUsbMode();
bool serviceUsbMode();
} // namespace client
