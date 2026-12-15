#include "basic_impl.h"
#include <iostream>

int main() {
    BASIC_TDECK os;
    BASIC::basicReset(&os);
    for (;;) {

        if (BASIC::basicStep() == BASIC::NEED_INPUT) {
            std::string str;
            std::cout << "Input:\n";
            std::getline(std::cin, str);
            BASIC::basicSendInput(str);
        }
        if (!BASIC::basicError().empty()) {
            std::cout << BASIC::basicError() << "\n";
        }
    }



}