#include "apps.hpp"
#include "app_runtime.hpp"
#include "list_navigation.hpp"
#include "../phone_book.hpp"
#include <ArduinoJson.h>

namespace client {
namespace {
constexpr size_t bookLimit = 512 * 1024;
constexpr char bookPath[] = "/contacts.tsv";
std::string book, pending, version;
size_t received = 0;
std::vector<PhoneContact> entries;
size_t selected = 0;
constexpr size_t firstContactRow = 2;
// not showing the number at the bottom. Open the contact to see it.
// size_t numberRows(ViewTextSize size) { return size.large ? 3 : 1; }
size_t contactRows(ViewTextSize size) { return size.rows() - firstContactRow /* - numberRows(size) */ ;}

std::string account() {
    return get("endpoint") + "\n" + get("username") + "\n";
}
void requestPage() {
    if (startRequest(Job::Contacts, { { "op", "phone_contacts" }, { "offset", std::to_string(received) }, { "version", version }, { "favorites", "1" } })) {
        say("Downloading contacts...");
    }
}

void refreshEntries() {
    entries.clear();
    selected = 0;
    if (view == View::Contacts) {
        entries = phoneBookEntries(book);
        dirty = true;
    }
}
}

void loadContacts() {
    if (!sdOK || !disk::read(bookPath, book, bookLimit) || book.rfind(account(), 0) != 0) {
        std::string().swap(book);
    }
    refreshEntries();
}

std::string phoneLabel(const std::string& number) {
    return lookupPhone(book, number);
}

void openContacts() {
    beginView(View::Contacts);
    refreshEntries();
}

void contactsKey(uint32_t key) {
    if (key == '$') {
        showListHelp(false);
        return;
    }
    if (moveListSelection(key, selected, entries.size(), contactRows(viewTextSize()))) {
        return;
    }
    if (key == 27) {
        backView();
        return;
    }
    if (entries.empty()) {
        return;
    }
    if (key == '\r' || key == ok) {
        const auto& contact = entries[selected];
        const std::string number(contact.number);
        showDialog(std::string(contact.name) + "\n" + number,
                   { { "Call", [number]() { callPage(number); }, true },
                     { "SMS", [number]() { smsPage(number); }, true },
                     { "Close", {} } });
    }
}

void drawContacts() {
    const auto size = viewTextSize();
    const auto rows = contactRows(size);
    bodyLine(0, "Contacts", true);
    bodyLine(1, size.large ? "↲ W/S | $ Help" : "↲,⇦,W,S | $ Help");
    if (entries.empty()) {
        bodyLine(2, size.large ? "No contacts" : "No downloaded contacts");
        bodyLine(3, size.large ? "Download in" : "Download in Device settings");
        if (size.large) {
            bodyLine(4, "Device Settings");
        }
        line(footer, " Q 🏠", true);
        return;
    }
    const size_t top = selected / rows * rows;
    for (size_t i = top; i < entries.size() && i < top + rows; ++i) {
        const auto& entry = entries[i];
        bodyLine(firstContactRow + i - top,
                 (entry.favorite ? "★ " : "  ") + std::string(entry.name), i == selected);
    }
    auto number = entries[selected].number;
    for (size_t row = size.rows() /*- numberRows(size)*/; row < size_t(size.rows()) && !number.empty(); ++row) {
        const auto part = number.substr(0, size.columns());
        bodyLine(row, std::string(part));
        number.remove_prefix(part.size());
    }
    line(footer, entries.size() > rows ? scrollFooterText() + " | Q 🏠" : " Q 🏠", true);
}

void downloadContacts() {
    if (!sdOK) {
        say("No SD card mounted");
        return;
    }
    if (networkBusy()) {
        say("Network busy. Try again.");
        return;
    }
    if (token.empty()) {
        startRequest(Job::Login, { { "op", "login" }, { "user", get("username") }, { "password", get("password") }, { "download_contacts", "1" } });
        return;
    }
    received = 0;
    version.clear();
    pending = account();
    requestPage();
}

void receiveContacts(const std::string& body) {
    JsonDocument data;
    if (deserializeJson(data, body) || !data["contacts"].is<JsonArray>() || !data["version"].is<const char*>() || !data["total"].is<size_t>()) {
        say("Invalid contacts reply");
        return;
    }
    auto rows = data["contacts"].as<JsonArray>();
    auto total = data["total"].as<size_t>();
    auto stamp = data["version"].as<std::string>();
    if (stamp.size() != 64 || (received && stamp != version) || received + rows.size() > total || (!rows.size() && total != received)) {
        say("Contacts changed. Retry.");
        return;
    }
    version = stamp;
    for (JsonVariant row : rows) {
        auto number = row[0].as<std::string>();
        auto name = row[1].as<std::string>();
        if (!row[0].is<const char*>() || !row[1].is<const char*>() || number.empty() || phoneKey(number) != number || name.empty()) {
            say("Invalid contact");
            return;
        }
        for (auto& c : name) {
            if (static_cast<unsigned char>(c) < 32) {
                c = ' ';
            }
        }
        const bool favorite = row[2].is<bool>() && row[2].as<bool>();
        if (pending.size() + name.size() + number.size() + 4 > bookLimit) {
            say("Contacts exceed 512 KiB");
            return;
        }
        pending += number + "\t" + name + (favorite ? "\t1\n" : "\t0\n");
        ++received;
    }
    if (received < total) {
        requestPage();
        return;
    }
    if (pending.rfind(account(), 0) != 0 || !disk::save(bookPath, pending)) {
        say("Contacts save failed");
        return;
    }
    book = std::move(pending);
    refreshEntries();
    say(std::to_string(received) + " phone numbers saved");
}
}
