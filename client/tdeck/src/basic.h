#pragma once
#include <string>

// derive from this, then implement the IO functions
class BASIC_OS {
public:
    virtual char32_t parseNextUtf8(const char*& utf8)                   = 0;
    virtual void print(const char* utf8Text)                            = 0;
    virtual std::string readFile(std::string& filename)                 = 0;
    virtual void writeFile(std::string& filename, const char* textUtf8) = 0;
    double STATUS                                                       = 0;
};


// then call these BASIC runtime functions:
namespace BASIC {
enum StepResult {
    OK         = 0,
    NEED_INPUT = 1,
    QUIT       = 2,
    NEED_RESET = 3
};

// reset and initialize the BASIC interpreter
void basicReset(BASIC_OS* os);

// send a user input, if BASIC requests one
void basicSendInput(const std::string& str);

// step through the next command
StepResult basicStep();

};
