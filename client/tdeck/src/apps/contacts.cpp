#include "apps.hpp"
#include "app_runtime.hpp"
#include "../phone_book.hpp"
#include <ArduinoJson.h>

namespace client {
namespace {
constexpr size_t bookLimit = 512 * 1024;
constexpr char bookPath[] = "/contacts.tsv";
std::string book, pending, version; // book ="\nnumber\tname\n..."
size_t received = 0;

std::string account() {
    return get("endpoint") + "\n" + get("username") + "\n";
}
void requestPage() {
    if (startRequest(Job::Contacts, { { "op", "phone_contacts" }, { "offset", std::to_string(received) }, { "version", version } })) {
        say("Downloading contacts...");
    }
}
}

void loadContacts() {
    if (!sdOK || !disk::read(bookPath, book, bookLimit) || book.rfind(account(), 0) != 0) {
        std::string().swap(book);
    }
}

std::string phoneLabel(const std::string& number) {
    return lookupPhone(book, number);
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
        if (pending.size() + name.size() + number.size() + 2 > bookLimit) {
            say("Contacts exceed 512 KiB");
            return;
        }
        pending += number + "\t" + name + "\n";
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
    say(std::to_string(received) + " phone numbers saved");
}
}
