#include "apps.hpp"
#include "app_runtime.hpp"
#include "../sms_assembly.hpp"
#include "../board.hpp"
#include <mbedtls/sha256.h>

namespace client {
namespace {
    struct SmsStore {
        std::string hash(const std::string& value) {
            uint8_t digest[32];
            mbedtls_sha256_ret(reinterpret_cast<const uint8_t*>(value.data()), value.size(), digest, 0);
            const char* hex = "0123456789abcdef";
            std::string id;
            for (size_t i = 0; i < 16; ++i) {
                id += hex[digest[i] >> 4];
                id += hex[digest[i] & 15];
            }
            return id;
        }
        bool generations(const std::string& group, std::vector<std::string>& names) {
            std::string dir = "/sms-parts/" + group;
            if ((!disk::exists("/sms-parts") && !SD.mkdir("/sms-parts")) || (!disk::exists(dir) && !SD.mkdir(dir.c_str()))) {
                return false;
            }
            File root = SD.open(dir.c_str());
            if (!root || !root.isDirectory()) {
                return false;
            }
            for (File f = root.openNextFile(); f; f = root.openNextFile()) {
                std::string name = f.name();
                if (name.size() == 36 && name.substr(32) == ".bak") {
                    name.resize(32);
                }
                if (name.size() == 32 && name.find_first_not_of("0123456789abcdef") == name.npos && std::find(names.begin(), names.end(), name) == names.end()) {
                    names.push_back(name);
                }
            }
            return true;
        }
        bool read(const std::string& file, std::string& data) { return disk::read("/sms-parts/" + file, data, 16384); }
        bool save(const std::string& file, const std::string& data) { return disk::save("/sms-parts/" + file, data); }
        void discard(const std::string& file) {
            std::string path = "/sms-parts/" + file;
            if (disk::exists(path)) {
                SD.remove(path.c_str());
            }
        }
        bool stage(const std::string& id, const std::string& sender, const std::string& stamp, const std::string& body) {
            return disk::save("/incomming/" + id + ".ready", "[message]\nid=" + id + "\nprotocol=sms\nsender=" + sender + "\ntimestamp=" + stamp + "\n\n[body]\n" + body);
        }
        bool finish(const std::string& id) {
            std::string base = "/incomming/" + id;
            if (!disk::recover(base + ".ready")) {
                return !disk::exists(base + ".ready.bak");
            }
            if (!SD.rename((base + ".ready").c_str(), (base + ".ini").c_str())) {
                return false;
            }
            flashMessage(true);
            return true;
        }
    };
    bool receiveSms(const sms::Delivery& d) {
        SmsStore store;
        if (!sdOK || !persistDelivery(store, d)) {
            say("SMS retained in modem");
            return false;
        }
        return true;
    }
}
void setupSmsInbox() { hw.modem.setReceiveSink(receiveSms); }
}
