#include "date_time_editor.hpp"
#include <cstdio>
#include <cstring>


namespace term {
namespace {
    constexpr const char* months[]   = { "January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December" };
    constexpr const char* weekdays[] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
    int days(int y, int m) {
        constexpr int lengths[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
        return lengths[m - 1] + (m == 2 && y % 4 == 0 && (y % 100 != 0 || y % 400 == 0));
    }
    int weekday(int y, int m, int d) {
        constexpr int offset[] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
        if (m < 3) {
            --y;
        }
        return (y + y / 4 - y / 100 + y / 400 + offset[m - 1] + d) % 7;
    }
    std::string number(int n, int width = 2) {
        std::string result = std::to_string(n);
        return std::string(std::max(0, width - int(result.size())), '0') + result;
    }
    int part(const std::string& s, size_t pos, size_t count) {
        int value = 0;
        for (size_t i = pos; i < pos + count; ++i) {
            if (s[i] < '0' || s[i] > '9') {
                return -1;
            }
            value = value * 10 + s[i] - '0';
        }
        return value;
    }
}

void DateTimeEditor::open(bool isDate, const std::string& input, const std::tm& now) {
    date    = isDate;
    screen  = Main;
    invalid = cleared = false;
    year              = now.tm_year + 1900;
    month             = now.tm_mon + 1;
    day               = now.tm_mday;
    hour              = now.tm_hour;
    minute            = now.tm_min;
    firstYear         = std::clamp(year - 1, 1, 9978);
    if (date && input.size() == 10 && input[4] == '-' && input[7] == '-') {
        int y = part(input, 0, 4), m = part(input, 5, 2), d = part(input, 8, 2);
        if (y >= 1 && m >= 1 && m <= 12 && d >= 1 && d <= days(y, m)) {
            year  = y;
            month = m;
            day   = d;
        }
    } else if (!date && input.size() == 5 && input[2] == ':') {
        int h = part(input, 0, 2), m = part(input, 3, 2);
        if (h >= 0 && h < 24 && m >= 0 && m < 60) {
            hour   = h;
            minute = m;
        }
    }
}

std::string DateTimeEditor::value() const {
    if (cleared) {
        return { };
    }
    return date ? number(year, 4) + "-" + number(month) + "-" + number(day)
                : number(hour) + ":" + number(minute);
}

void DateTimeEditor::enterNumber(Screen field, int n) {
    screen  = field;
    digits  = number(n, field == OtherYear ? 4 : 2);
    replace = true;
    invalid = false;
}
int DateTimeEditor::maximum() const {
    return screen == OtherYear ? 9999 : screen == Day ? days(year, month)
                                                      : 59;
}
DateTimeEditor::Result DateTimeEditor::press(uint32_t key, const std::tm& now) {
    if (key == 27) {
        if (screen == Main) {
            return Result::Cancel;
        }
        screen = Main;
        return Result::Editing;
    }
    if (key >= 'a' && key <= 'z') {
        key -= 'a' - 'A';
    }
    if (screen == Main) {
        if (key == ok) {
            return Result::Save;
        }
        if (key == 'C') {
            cleared = true;
        } else if (key == 'W') {
            screen = date ? Years : Hours;
        } else if (key == 'E') {
            if (date) {
                screen = Months;
            } else {
                enterNumber(Minute, minute);
            }
        } else if (date && key == 'R') {
            enterNumber(Day, day);
        } else if (key == 'T' || (date && key == 'N')) {
            open(date, "", now);
            if (key == 'N' && ++day > days(year, month)) {
                day = 1;
                if (++month == 13) {
                    month = 1;
                    ++year;
                }
            }
        }
    } else if (screen == Day || screen == OtherYear || screen == Minute) {
        if (key >= '0' && key <= '9') {
            if (replace) {
                digits.clear();
            }
            replace = false;
            if (digits.size() < (screen == OtherYear ? 4u : 2u)) {
                digits += char(key);
            }
            invalid = false;
        } else if (key == '\b') {
            if (!digits.empty()) {
                digits.pop_back();
            }
            replace = invalid = false;
        } else if (key == ok) {
            int n = part(digits, 0, digits.size());
            if (digits.empty() || n < (screen == Minute ? 0 : 1) || n > maximum()) {
                invalid = replace = true;
            } else {
                if (screen == OtherYear) {
                    year = n;
                    day  = std::min(day, days(year, month));
                } else if (screen == Day) {
                    day = n;
                } else {
                    minute = n;
                }
                screen  = Main;
                cleared = false;
            }
        }
    } else if (screen == Years && key == 'H') {
        enterNumber(OtherYear, year);
    } else {
        const int count   = screen == Months ? 12 : screen == Years ? 22
                                                                    : 24;
        const char* entry = key < 128 ? std::strchr(shortcuts, char(key)) : nullptr;
        if (entry && entry - shortcuts < count) {
            const int index = int(entry - shortcuts);
            if (screen == Months) {
                month = index + 1;
            } else if (screen == Years) {
                year = firstYear + index;
            } else {
                hour = index;
            }
            day     = std::min(day, days(year, month));
            cleared = false;
            screen  = Main;
        }
    }
    return Result::Editing;
}

std::vector<Text> DateTimeEditor::rows() const {
    const char* title = screen == Years ? "SELECT YEAR" : screen == Months ? "SELECT MONTH"
                                                    : screen == OtherYear  ? "ENTER YEAR"
                                                    : screen == Day        ? "ENTER DAY"
                                                    : screen == Hours      ? "SELECT HOUR"
                                                    : screen == Minute     ? "ENTER MINUTE"
                                                    : date                 ? "EDIT DATE"
                                                                           : "EDIT TIME";
    std::vector<Text> result(15, Text(width, U' '));
    for (auto& row : result) {
        row.front() = row.back() = U'│';
    }
    result.front().assign(width, U'═');
    result.front().front() = U'╒';
    result.front().back()  = U'╕';
    result.back().assign(width, U'─');
    result.back().front() = U'└';
    result.back().back()  = U'┘';
    auto put              = [&](int row, int col, const std::string& text) {
        for (char c : text) {
            if (col >= width - 1) {
                break;
            }
            result[row][col++] = c;
        }
    };
    put(0, 2, std::string(" ") + title + " ");
    if (screen == Main) {
        put(2, 2, date ? inv("W") + number(year, 4) + "  " + inv("E") + number(month) + "  "+inv("R") + number(day) : "[W]" + number(hour) + " h    "+inv("E") + number(minute) + " min");
        put(4, 2, cleared ? "(empty)" : date ? std::string(weekdays[weekday(year, month, day)]) + ", " + std::to_string(day) + " " + months[month - 1]
                                             : value());
        put(7, 2, date ? inv("T")+"Today    "+inv("N")+"Tomorrow" : inv("T")+"Now");
        put(9, 2, inv("C")+"Clear");
    } else if (screen == Years || screen == Months || screen == Hours) {
        int count = screen == Years ? 22 : screen == Months ? 12
                                                            : 24;
        int cols  = screen == Months ? 2 : 3;
        for (int i = 0; i < count; ++i) {
            std::string label = screen == Years ? number(firstYear + i, 4) : screen == Months ? months[i]
                                                                                              : number(i);
            put(2 + i / cols, 2 + (i % cols) * (screen == Months ? 14 : 9), inv(shortcuts[i]) + label);
        }
        if (screen == Years) {
            put(11, 2, inv("H") + "Other year");
        }
    } else {
        put(3, 2, (screen == Day ? "Day: " : screen == Minute ? "Minute: "
                                                              : "Year: ")
                      + digits);
        put(7, 2, "Valid range: " + std::string(screen == Minute ? "00" : screen == Day ? "01"
                                                                                        : "0001")
                      + "-" + std::to_string(maximum()));
        if (invalid) {
            put(9, 2, "Enter a value in range");
        }
    }
    const Text legend = (screen == Months || screen == Years || screen == Hours)
                          ? U"⎈⇦ back"
                          : U"⎈↲ save | ⎈⇦ exit";
    std::copy(legend.begin(), legend.end(), result[13].begin() + 2);
    return result;
}
} // namespace term
