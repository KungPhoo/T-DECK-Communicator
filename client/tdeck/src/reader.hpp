#pragma once
#include "storage.hpp"
struct Reader {
    term::ViewTextSize textSize;
    std::string path, cachePath;
    uint32_t offset = 0, next = 0;
    term::Text visible;
    std::vector<uint32_t> history;
    bool open(const std::string& name, bool rememberPosition = true, term::ViewTextSize size = {}) {
        File f = SD.open(name.c_str());
        if (!f || f.isDirectory()) {
            return false;
        }
        uint8_t bom[4] { };
        f.read(bom, 4);
        if ((bom[0] == 255 && bom[1] == 254) || (bom[0] == 254 && bom[1] == 255) || (!bom[0] && !bom[1] && bom[2] == 254 && bom[3] == 255)) {
            return false;
        }
        cachePath.clear();
        textSize = size;
        if (rememberPosition) {
            uint32_t hash = 2166136261u;
            for (unsigned char c : name) {
                hash = (hash ^ c) * 16777619u;
            }
            SD.mkdir("/positions");
            cachePath = "/positions/" + std::to_string(hash) + (textSize.large ? "-large.pos" : ".pos");
        }
        path      = name;
        offset    = 0;
        history.clear();
        std::string cache;
        if (!cachePath.empty() && disk::read(cachePath, cache, 4096)) {
            auto end = cache.find('\n');
            if (end != cache.npos && cache.substr(0, end) == path) {
                const char* ptr = cache.c_str() + end + 1;
                char* after;
                offset = strtoul(ptr, &after, 10);
                while (*after == ' ' && history.size() < 256) {
                    ptr       = after + 1;
                    auto prev = strtoul(ptr, &after, 10);
                    if (ptr == after || prev >= offset) {
                        break;
                    }
                    history.push_back(prev);
                }
            }
        }
        if (offset >= f.size()) {
            offset = 0;
            history.clear();
        }
        if (!offset && bom[0] == 239 && bom[1] == 187 && bom[2] == 191) {
            offset = 3;
        }
        return load();
    }
    bool load() {
        File f = SD.open(path.c_str());
        if (!f || !f.seek(offset)) {
            return false;
        }
        visible.clear();
        int col = 0, row = 0;
        while (row < textSize.rows() && f.available()) {
            int c = f.read();
            if (c < 0) {
                break;
            }
            if (c == '\r') {
                continue;
            }
            if (c == '\n') {
                visible.append(textSize.columns() - col, U' ');
                col = 0;
                ++row;
                continue;
            }
            unsigned n = c < 128 ? 1 : c < 224 ? 2
                                 : c < 240     ? 3
                                               : 4;
            std::string bytes(1, char(c));
            while (bytes.size() < n && f.available()) {
                bytes += char(f.read());
            }
            term::Text scalar;
            if (!term::decode(bytes, scalar)) {
                return false;
            }
            visible += scalar[0] < 32 ? ' ' : scalar[0];
            if (++col == textSize.columns()) {
                // A newline at the wrap boundary ends this row, not an empty next row.
                while (f.peek() == '\r') {
                    f.read();
                }
                if (f.peek() == '\n') {
                    f.read();
                }
                col = 0;
                ++row;
            }
        }
        next              = f.available() ? f.position() : 0;
        if (cachePath.empty()) {
            return true;
        }
        std::string saved = path + "\n" + std::to_string(offset);
        for (auto prev : history) {
            saved += " " + std::to_string(prev);
        }
        return disk::save(cachePath, saved);
    }
    bool turn(bool back) {
        if (back) {
            if (history.empty()) {
                return openStart();
            }
            offset = history.back();
            history.pop_back();
        } else {
            if (!next) {
                return openStart();
            }
            history.push_back(offset);
            if (history.size() > 256) {
                history.erase(history.begin());
            }
            offset = next;
        }
        return load();
    }
    bool openStart() {
        history.clear();
        offset = 0;
        File f = SD.open(path.c_str());
        if (f && f.read() == 239 && f.read() == 187 && f.read() == 191) {
            offset = 3;
        }
        return load();
    }
};
