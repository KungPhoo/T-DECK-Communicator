#pragma once
#include "terminal.hpp"
#include <ctime>

namespace term {

class DateTimeEditor {
public:
    enum class Result { Editing,
                        Save,
                        Cancel };
    void open(bool date, const std::string& value, const std::tm& now);
    Result press(uint32_t key, const std::tm& now);
    std::string value() const;
    std::vector<Text> rows() const;

private:
    enum Screen { Main,
                  Years,
                  Months,
                  Day,
                  OtherYear,
                  Hours,
                  Minute };
    Screen screen = Main;
    bool date = true, replace = false, invalid = false, cleared = false;
    int year = 2000, month = 1, day = 1, hour = 0, minute = 0, firstYear = 1999;
    std::string digits;
    void enterNumber(Screen field, int value);
    int maximum() const;
};

} // namespace term
