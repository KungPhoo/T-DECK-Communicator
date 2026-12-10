#pragma once
#include "basic.h"

class BASIC_TDECK : public BASIC_OS {
public:
    // Parse UTF8 Unicode code point. Advances pointer. Returns '⍰' on error. Returns 0 at the end.
    char32_t parseNextUtf8(const char*& utf8) override;
    // Print UTF8 string to screen. '\n' is used to force line breaks
    void print(const char* utf8Text) override { } // TODO
    // read file from disk. Must internally sanitize path
    std::string readFile(std::string& filename) override {return {}; } // TODO
    // write file to disk. Must internally sanitize path
    void writeFile(std::string& filename, const char* textUtf8) override { } // TODO
private:
    void sanitizePath(std::string& path){} // TODO
};
