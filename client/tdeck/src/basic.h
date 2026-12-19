#pragma once
#include <string>
#include <string_view>

// derive from this, then implement the IO functions
class BASIC_OS {
public:
    // Parse UTF8 Unicode code point. Advances pointer. Returns '⍰' on error. Returns 0 at the end.
    virtual char32_t parseNextUtf8(const char*& utf8)                   = 0;
    // Print UTF8 string to screen. '\n' is used to force line breaks
    virtual void print(const char* utf8Text)                            = 0;
    // read file from disk. Must internally sanitize path
    virtual std::string readFile(std::string& filename)                 = 0;
    // write file to disk. Must internally sanitize path
    virtual void writeFile(std::string& filename, const char* textUtf8) = 0;

    virtual int fre() {return 0;}
    // status indicator of last disk action
    int STATUS                                                       = 0;
};


// then call these BASIC runtime functions:
namespace BASIC {
enum StepResult {
    RUNNING    = 0,
    NEED_INPUT = 1,
    QUIT       = 3,
    NEED_RESET = 4,
    ERROR      = 5
};

// reset and initialize the BASIC interpreter
void basicReset(BASIC_OS* os);

// send a user input, if BASIC requests one
void basicSendInput(std::string str, bool echo = false);

// step through the next command
StepResult basicStep();
void basicStop();
const std::string& basicError();
bool basicDirectMode();
bool basicWantsNumber();
std::string_view basicProgramLine(int number);
int basicLastLine();
};
