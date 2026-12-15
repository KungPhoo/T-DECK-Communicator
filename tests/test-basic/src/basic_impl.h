#pragma once
#include "basic.h"
#include <array>

class BASIC_TDECK: public BASIC_OS {
public:

    char32_t parseNextUtf8(const char*& utf8) override;
    void print(const char* utf8Text) override;

    int fre()override;


    // in basic_app.cpp:
    std::string readFile(std::string& filename) override { return ""; }
    void writeFile(std::string& filename, const char* textUtf8) override {}

};
