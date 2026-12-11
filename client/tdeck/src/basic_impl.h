#pragma once
#include "basic.h"
#include "terminal.hpp"
#include <array>

class BASIC_TDECK : public BASIC_OS {
public:
    static constexpr int firstRow  = 2;
    static constexpr int editorRow = term::footer - 3;
    static constexpr int rows      = editorRow - firstRow;

    char32_t parseNextUtf8(const char*& utf8) override;
    void print(const char* utf8Text) override;
    char32_t cell(int x, int y) const { return screen[(top + y) % rows][x]; }
    bool changed = false;

    int fre()override;


    // in basic_app.cpp:
    std::string readFile(std::string& filename) override;
    void writeFile(std::string& filename, const char* textUtf8) override;

private:
    std::array<std::array<char32_t, term::width>, rows> screen { };
    int top = 0, row = 0, column = 0;
    void newline();
};
