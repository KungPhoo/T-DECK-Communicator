#pragma once
#include "terminal.hpp"
#include <SD.h>
#include <functional>
namespace disk {
inline bool exists(const std::string& p) { return SD.exists(p.c_str()); }
inline bool recover(const std::string& p) {
    if (exists(p)) {
        return true;
    }
    return exists(p + ".bak") && SD.rename((p + ".bak").c_str(), p.c_str());
}
inline bool read(const std::string& p, std::string& out, size_t limit) {
    if (!recover(p)) {
        return false;
    }
    File f = SD.open(p.c_str());
    if (!f || f.isDirectory() || f.size() > limit) {
        return false;
    }
    out.resize(f.size());
    return out.empty() || f.read((uint8_t*)out.data(), out.size()) == out.size();
}
template <class Write>
bool replace(const std::string& p, Write write) {
    if (!recover(p) && exists(p + ".bak")) {
        return false;
    }
    std::string tmp = p + ".tmp", bak = p + ".bak";
    if (exists(tmp) && !SD.remove(tmp.c_str())) {
        return false;
    }
    File f = SD.open(tmp.c_str(), FILE_WRITE);
    if (!f) {
        return false;
    }
    bool ok = write(f);
    f.flush();
    f.close();
    if (!ok) {
        return false;
    }
    if (exists(bak) && !SD.remove(bak.c_str())) {
        return false;
    }
    if (exists(p) && !SD.rename(p.c_str(), bak.c_str())) {
        return false;
    }
    if (!SD.rename(tmp.c_str(), p.c_str())) {
        recover(p);
        return false;
    }
    return !exists(bak) || SD.remove(bak.c_str());
}
inline bool save(const std::string& p, const std::string& data) {
    return replace(p, [&](File& f) {
        return f.write((const uint8_t*)data.data(), data.size()) == data.size();
    });
}
inline bool saveText(const std::string& path, const term::Text& text) {
    return replace(path, [&](File& f) {
        for (size_t i = 0; i < text.size(); i += 256) {
            auto block = term::encode(text.substr(i, 256));
            if (f.write((const uint8_t*)block.data(), block.size()) != block.size()) {
                return false;
            }
        }
        return true;
    });
}
inline bool readText(const std::string& path, term::Text& text, bool& trimmed) {
    recover(path);
    File f = SD.open(path.c_str());
    if (!f || f.isDirectory()) {
        return false;
    }
    size_t cap = std::min<size_t>(1048576, f.size());
    if (heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) < (cap + 1) * 4 && cap > 32768) {
        return false;
    }
    text.clear();
    text.reserve(cap);
    std::string carry;
    uint8_t buf[512];
    trimmed = false;
    while (f.available() && text.size() < 1048576) {
        int n = f.read(buf, sizeof(buf));
        if (n <= 0) {
            return false;
        }
        carry.append((char*)buf, n);
        size_t end = carry.size();
        if (f.available()) {
            size_t lead = end - 1;
            while (lead > 0 && ((uint8_t)carry[lead] & 192) == 128) {
                --lead;
            }
            unsigned c = (uint8_t)carry[lead], len = c < 128 ? 1
                                                   : c < 224 ? 2
                                                   : c < 240 ? 3
                                                             : 4;
            if (end - lead < len) {
                end = lead;
            }
        }
        term::Text part;
        if (!term::decode(carry.substr(0, end), part)) {
            return false;
        }
        size_t take = std::min<size_t>(part.size(), 1048576 - text.size());
        text.append(part, 0, take);
        trimmed |= take < part.size();
        carry.erase(0, end);
    }
    trimmed |= f.available() || !carry.empty();
    return true;
}
inline bool basenameOK(const std::string& s, bool allowSpaces = false) {
    if (s.empty() || s.size() > 64 || s[0] == '.' || s.find("..") != s.npos) {
        return false;
    }
    for (unsigned char c : s) {
        if (!(isalnum(c) || c == '-' || c == '_' || c == '.' || (allowSpaces && c == ' '))) {
            return false;
        }
    }
    auto ext = s.substr(s.rfind('.') == s.npos ? s.size() : s.rfind('.'));
    return ext != ".tmp" && ext != ".bak";
}
struct Setting {
    std::string group, key, value;
};
using Ini = std::vector<Setting>;
inline Ini parse(const std::string& s) {
    Ini out;
    std::string group;
    for (size_t i = 0; i < s.size();) {
        auto end         = s.find('\n', i);
        std::string line = s.substr(i, end - i);
        i                = end == s.npos ? s.size() : end + 1;
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty() || line[0] == ';' || line[0] == '#') {
            continue;
        }
        if (line.front() == '[' && line.back() == ']') {
            group = line.substr(1, line.size() - 2);
            continue;
        }
        auto eq = line.find('=');
        if (eq != line.npos && eq) {
            out.push_back({ group, line.substr(0, eq), line.substr(eq + 1) });
        }
    }
    return out;
}
inline std::string serialize(const Ini& rows) {
    std::string out, last;
    for (auto& row : rows) {
        if (last != row.group) {
            last = row.group;
            out += "[" + last + "]\n";
        }
        out += row.key + "=" + row.value + "\n";
    }
    return out;
}
} // namespace disk
