// Portable C++17 BASIC. Call BASIC::basicXXX() from the host, with exceptions enabled.
// File hooks set the global STATUS (zero on success). Provide all five hooks.
// Source is UTF-8, keywords are case-insensitive, and identifiers are ASCII.
// Separate keywords from identifiers with spaces. Instructions may share a line.
// TIME counts 60 Hz ticks since startup modulo one day. TIME$ is HHMMSS.
// Channel writes reach the host only on CLOSE. A failed CLOSE can be retried.
// A completed file read sets STATUS to 64 at EOF. QUIT returns to the caller.
// Budget task stack for recursive expressions. Tune the nesting cap below.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <new>
#include <random>
#include <string>
#include <stdexcept>
#include <utility>
#include <string_view>
#include <variant>
#include <vector>
#include <cstring>

#include "basic.h"

namespace BASIC {
    static BASIC_OS* pOs = nullptr;
    using Str = std::string;
    using View = std::string_view;
    using Value = std::variant<double, Str>;
    using Clock = std::chrono::steady_clock;
    template <class T>
    using Vec = std::vector<T>;
    template <class K, class V>
    using Map = std::map<K, V>;


    // #define streq(S, C) ((S).length() == sizeof(C) - 1 && strncmp(&(S)[0], (C), sizeof(C) - 1) == 0)
    template <std::size_t N>
    constexpr bool streq(std::string_view str, const char(&literal)[N]) noexcept {
        return str == std::string_view{literal, N - 1};
    }

    inline bool quote(char c) { return c == 0x22; }

    void check(bool ok, const char* error = "SYNTAX") {
        if (!ok) {
            throw error;
        }
    }
    bool digit(char c) { return c >= '0' && c <= '9'; }
    char upper(char c) { return c >= 'a' && c <= 'z' ? char(c - 32) : c; }
    bool letter(char c) { return c >= 'A' && c <= 'Z'; }
    View trim(View s) {
        auto a = s.find_first_not_of(" \t\r");
        return a == View::npos ? View{} : s.substr(a, s.find_last_not_of(" \t\r") - a + 1);
    }
    // Str identifier(View s) {
    //     Str name(s);
    //     // for (char& c : name) {
    //     //     c = upper(c);
    //     // }
    //     return name;
    // }
    bool stringName(const Str& s) { return s.back() == '$'; }
    Value zero(const Str& name) { return stringName(name) ? Value(Str{}) : Value(0.0); }
    double number(const Value& v) {
        check(v.index() == 0, "TYPE MISMATCH");
        return std::get<double>(v);
    }
    const Str& string(const Value& v) {
        check(v.index() == 1, "TYPE MISMATCH");
        return std::get<Str>(v);
    }
    int whole(double n, int lo = 0, int hi = 2147483647) {
        n = std::trunc(n);
        check(n >= lo && n <= hi, "ILLEGAL QUANTITY");
        return static_cast<int>(n);
    }
    Str format(double n) {
        char buf[32];
        std::snprintf(buf, sizeof buf, "%.9g", n);
        return (n >= 0 ? Str(" ") : Str{}) + buf;
    }
    double decimal(const Str& s, bool strict) {
        char* end;
        double v = std::strtod(s.c_str(), &end);
        if (strict) {
            check(end != s.c_str() && trim(View(s).substr(end - s.c_str())).empty(), "BAD DATA");
        }
        check(std::isfinite(v), "OVERFLOW");
        return v;
    }
    // Embedded U+0000 is meaningful inside BASIC strings. The host decoder uses
    // NUL as a sentinel, so consume an embedded NUL explicitly.
    char32_t next(const Str& s, size_t& pos) {
        if (s[pos] == 0) {
            ++pos;
            return 0;
        }
        const char* start = s.c_str() + pos;
        const char* p = start;
        auto cp = pOs->parseNextUtf8(p);
        check(cp && p > start, "BAD UTF-8");
        pos += size_t(p - start);
        return cp;
    }
    size_t skip(const Str& s, size_t pos, size_t count) {
        while (count && pos < s.size()) {
            next(s, pos);
            --count;
        }
        return pos;
    }
    Str encode(int c) {
        check(c <= 0x10ffff && !(c >= 0xd800 && c <= 0xdfff), "ILLEGAL QUANTITY");
        if (c < 128) {
            return Str(1, char(c));
        }
        Str tail;
        int groups = c < 0x800 ? 1 : c < 0x10000 ? 2
            : 3;
        for (int i = 0; i < groups; ++i, c >>= 6) {
            tail.insert(0, 1, char(128 | (c & 63)));
        }
        return char((groups == 1 ? 192 : groups == 2 ? 224
            : 240)
            | c)
            + tail;
    }

    struct Tokens {
        View source, token;
        explicit Tokens(View s)
            : source(s) {
            advance();
        }
        void advance() {
            source = trim(source);
            size_t n = 0;
            if (!source.empty()) {
                char c = source[n++];
                if (letter(c)) {
                    while (n < source.size() && (letter(source[n]) || digit(source[n]))) {
                        ++n;
                    }
                    if (n < source.size() && source[n] == '$') {
                        ++n;
                    }
                } else if (digit(c) || c == '.') {
                    while (n < source.size() && digit(source[n])) {
                        ++n;
                    }
                    if (c != '.' && n < source.size() && source[n] == '.') {
                        ++n;
                        while (n < source.size() && digit(source[n])) {
                            ++n;
                        }
                    }
                    if (n < source.size() && upper(source[n]) == 'E') {
                        ++n;
                        if (n < source.size() && (source[n] == '+' || source[n] == '-')) {
                            ++n;
                        }
                        while (n < source.size() && digit(source[n])) {
                            ++n;
                        }
                    }
                } else if (quote(c)) {
                    auto end = source.find(c, n);
                    n = end == View::npos ? source.size() : end + 1;
                } else if ((c == '<' || c == '>') && n < source.size() && (source[n] == '=' || (c == '<' && source[n] == '>'))) {
                    ++n;
                }
            }
            token = source.substr(0, n);
            source.remove_prefix(n);
        }
        bool take(View s) {
            if (token != s) {
                return false;
            }
            advance();
            return true;
        }
        void need(View s) { check(take(s)); }
        void end() const { check(token.empty()); }
        Str name() {
            check(!token.empty() && letter(token.front()));
            Str s(token); // TODO: use view?
            advance();
            return s;
        }
        View rest() const {
            return token.empty() ? View{} : View(token.data(), source.data() + source.size() - token.data());
        }
    };

    // Retain a direct command while a loop, subroutine or CONT can return to it.
    struct PC {
        int line = -2;
        size_t offset = 0;
        std::shared_ptr<const Str> direct{};
    };
    struct Loop {
        Str var;
        double limit, step;
        PC body;
    };
    struct Array {
        Vec<int> bounds;
        Vec<Value> values;
    };
    struct File {
        Str name, bytes;
        char mode;
        size_t pos = 0, column = 0;
    };
    struct Def {
        Str arg, body;
    };
    struct Ref {
        Str name;
        Vec<int> indices;
    };
    using Program = Map<int, Str>;

    // Split one instruction, preserving colons inside strings and REM comments.
    View instruction(View line, size_t& offset) {
        size_t start = offset;
        char quoted = 0;
        bool statementStart = true;
        while (offset < line.size()) {
            char c = line[offset];
            if (!quoted && c == ':') {
                break;
            }
            if (!quoted && letter(c)) {
                size_t word = offset++;
                while (offset < line.size() && (letter(line[offset]) || digit(line[offset]) || line[offset] == '$')) {
                    ++offset;
                }
                auto token = line.substr(word, offset - word);
                if (statementStart && token.size() == 3 && streq(token, "REM")) {
                    offset = line.size();
                    break;
                }
                statementStart = token.size() == 4 && streq(token, "THEN");
            } else {
                if (c == quoted || (!quoted && quote(c))) {
                    quoted = quoted ? 0 : c;
                }
                if (c != ' ' && c != '\t') {
                    statementStart = false;
                }
                ++offset;
            }
        }
        auto s = line.substr(start, offset - start);
        if (offset < line.size()) {
            ++offset;
        }
        return s;
    }
    // One CSV field. Embedded commas and doubled quotes are allowed in quoted fields.
    Str field(View s, size_t& pos, bool multiline = false) {
        size_t start = pos;
        char quoted = 0;
        while (pos < s.size()) {
            char c = s[pos];
            if (c == quoted || (!quoted && quote(c))) {
                quoted = quoted ? 0 : c;
            }
            if (!quoted && (c == ',' || (multiline && (c == '\n' || c == '\r')))) {
                break;
            }
            ++pos;
        }
        check(!quoted, "BAD DATA");
        auto v = trim(s.substr(start, pos - start));
        if (pos < s.size() && s[pos++] == '\r' && pos < s.size() && s[pos] == '\n') {
            ++pos;
        }
        if (v.empty() || !quote(v.front())) {
            return Str(v);
        }
        check(v.size() >= 2 && v.back() == v.front(), "BAD DATA");
        Str out;
        for (size_t i = 1; i + 1 < v.size(); ++i) {
            if (v[i] == v.front()) {
                ++i;
                check(i + 1 < v.size() && v[i] == v.front(), "BAD DATA");
            }
            out += v[i];
        }
        return out;
    }

    struct Interpreter {
        Program program;
        PC pc, resume;
        Map<Str, Value> vars;
        Map<Str, Array> arrays;
        Map<Str, Def> defs;
        Map<int, File> files;
        Vec<PC> calls;
        Vec<Loop> loops;
        Vec<Str> data;
        size_t datum = 0, column = 0;
        bool indexed = false, quit = false;
        int current = -1, depth = 0;
        Clock::time_point epoch = Clock::now();
        int clockOffset = 0;
        std::minstd_rand random{1};
        double lastRandom = 0;

        void clear() {
            vars.clear();
            arrays.clear();
            defs.clear();
            calls.clear();
            loops.clear();
            resume = {};
            datum = 0;
            indexed = false;
            data.clear();
        }
        void newCommand() {
            clear();
            program.clear();
            pc = {};
        }

        int ticks() const {
            auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - epoch).count();
            return int(((ms % 86400000) * 60 / 1000 + clockOffset) % 5184000);
        }
        void output(const Str& s, File* file = nullptr) {
            size_t& col = file ? file->column : column;
            Str visible;
            for (size_t i = 0; i < s.size();) {
                size_t start = i;
                char32_t c = next(s, i);
                if (c == '\n') {
                    col = 0;
                } else if (c >= 32 && !(c >= 127 && c < 160)) {
                    ++col;
                } else if (!file) {
                    continue;
                }
                if (!file) {
                    visible.append(s, start, i - start);
                }
            }
            if (file) {
                check(s.find('\0') == Str::npos, "NUL IN TEXT FILE");
                file->bytes += s;
            } else if (!visible.empty()) {
                pOs->print(visible.c_str());
            }
        }
        void dimensions(Array& a, const Vec<int>& bounds, const Str& name) {
            size_t count = 1;
            for (int hi : bounds) {
                size_t extent = size_t(hi) + 1;
                check(extent <= a.values.max_size() / count, "ARRAY TOO LARGE");
                count *= extent;
            }
            a = {bounds, Vec<Value>(count, zero(name))};
        }
        Value& cell(const Ref& r) {
            if (r.indices.empty()) {
                return vars.try_emplace(r.name, zero(r.name)).first->second;
            }
            auto& a = arrays[r.name];
            if (a.bounds.empty()) {
                dimensions(a, Vec<int>(r.indices.size(), 10), r.name);
            }
            check(r.indices.size() == a.bounds.size(), "BAD SUBSCRIPT");
            size_t i = 0;
            for (size_t k = 0; k < a.bounds.size(); ++k) {
                check(r.indices[k] <= a.bounds[k], "BAD SUBSCRIPT");
                i = i * (size_t(a.bounds[k]) + 1) + size_t(r.indices[k]);
            }
            return a.values[i];
        }
        Vec<int> indices(Tokens& t) {
            Vec<int> result;
            if (t.take("(")) {
                do {
                    result.push_back(whole(number(expr(t))));
                } while (t.take(","));
                t.need(")");
            }
            return result;
        }
        Ref ref(Tokens& t) { return {t.name(), indices(t)}; }
        void assign(const Ref& r, Value v) {
            check(stringName(r.name) == bool(v.index()), "TYPE MISMATCH");
            check(r.name != "TIME" && r.name != "STATUS" && r.name != "TI" && r.name != "ST", "READ ONLY");
            if (streq(r.name, "TIME$") || streq(r.name, "TI$")) {
                const Str& s = string(v);
                check(r.indices.empty() && s.size() == 6 && std::all_of(s.begin(), s.end(), digit), "BAD TIME");
                int h = std::stoi(s.substr(0, 2)), m = std::stoi(s.substr(2, 2)), sec = std::stoi(s.substr(4));
                check(h < 24 && m < 60 && sec < 60, "BAD TIME");
                epoch = Clock::now();
                clockOffset = ((h * 60 + m) * 60 + sec) * 60;
            } else {
                cell(r) = std::move(v);
            }
        }
        static int precedence(View op) {
            if (streq(op, "OR")) {
                return 1;
            }
            if (streq(op, "AND")) {
                return 2;
            }
            if (streq(op, "=")
                || streq(op, "<>")
                || streq(op, "<")
                || streq(op, ">")
                || streq(op, "<=") || streq(op, ">=")) {
                return 4;
            }
            if (streq(op, "+") || streq(op, "-")) {
                return 5;
            }
            if (streq(op, "*") || streq(op, "/")) {
                return 6;
            }
            return streq(op, "^") ? 8 : 0;
        }
        Value expr(Tokens& t, int minimum = 1) {
            constexpr int maxExpressionDepth = 12;
            check(depth < maxExpressionDepth, "FORMULA TOO COMPLEX");
            struct Guard {
                int& n;
                ~Guard() { --n; }
            } guard{depth};
            ++depth;
            Value a;
            if (t.take("-")) {
                a = -number(expr(t, 8));
            } else if (t.take("+")) {
                a = number(expr(t, 8));
            } else if (t.take("NOT")) {
                a = double(~whole(number(expr(t, 3)), -32768, 32767));
            } else {
                a = atom(t);
            }
            for (;;) {
                const View op(t.token); // TODO: Need copy?
                int p = precedence(op);
                if (p < minimum) {
                    return a;
                }
                t.advance();
                Value b = expr(t, p + 1);
                if (p == 4) {
                    check(a.index() == b.index(), "TYPE MISMATCH");
                    bool yes = streq(op, "=") ? a == b
                        : streq(op, "<>") ? a != b
                        : streq(op, "<") ? a < b
                        : streq(op, ">") ? a > b
                        : streq(op, "<=") ? a <= b
                        : a >= b;
                    a = yes ? -1.0 : 0.0;
                } else if (streq(op, "+") && a.index()) {
                    std::get<Str>(a) += string(b);
                } else {
                    double x = number(a), y = number(b);
                    if (p <= 2) {
                        int i = whole(x, -32768, 32767), j = whole(y, -32768, 32767);
                        a = double(streq(op, "OR") ? i | j : i & j);
                    } else {
                        check(y != 0 || !streq(op, "/"), "DIVISION BY ZERO");
                        a = streq(op, "+") ? x + y : streq(op, "-") ? x - y
                            : streq(op, "*") ? x * y
                            : streq(op, "/") ? x / y
                            : std::pow(x, y);
                        check(std::isfinite(number(a)), "NUMERIC RANGE");
                    }
                }
            }
        }
        Value atom(Tokens& t) {
            if (t.take("(")) {
                Value v = expr(t);
                t.need(")");
                return v;
            }
            View tok = t.token;
            check(!tok.empty());
            if (quote(tok.front())) {
                t.advance();
                return Str(tok.substr(1, tok.size() - 1 - (tok.size() > 1 && tok.back() == tok.front())));
            }
            if (digit(tok.front()) || tok.front() == '.') {
                t.advance();
                return decimal(Str(tok), true);
            }
            Str n = t.name();
            if (streq(n, "STATUS") || streq(n, "ST")) {
                return double(pOs->STATUS);
            }
            if (streq(n, "TIME") || streq(n, "TI") ) {
                return double(ticks());
            }
            if (streq(n, "TIME$") || streq(n, "TI$") ) {
                int sec = ticks() / 60;
                char b[16];
                std::snprintf(b, sizeof b, "%02d%02d%02d", sec / 3600, sec / 60 % 60, sec % 60);
                return Str(b);
            }
            if (streq(n, "FN") || (n.size() > 2 && streq(n.substr(0, 2), "FN"))) {
                Str key = streq(n, "FN") ? t.name() : n.substr(2);
                auto it = defs.find(key);
                check(it != defs.end(), "UNDEFINED FUNCTION");
                t.need("(");
                double x = number(expr(t));
                t.need(")");
                const auto& d = it->second;
                Value& slot = cell({d.arg,{}});
                struct Restore {
                    Value& slot;
                    Value old;
                    ~Restore() { slot = std::move(old); }
                } local{slot, slot};
                slot = x;
                Tokens body(d.body);
                double y = number(expr(body));
                body.end();
                return y;
            }
            // is a function or array?
            static constexpr View names = " ABS ASC ATN CHR$ COS FRE EXP INT LEFT$ LEN LOG MID$ POS RIGHT$ RND SGN SIN SQR STR$ TAN VAL ";
            if (names.find(" " + n + " ") == View::npos) {
                return cell({n, indices(t)});
            }
            t.need("(");
            Value v = expr(t);
            if (streq(n, "LEFT$") || streq(n, "MID$") || streq(n, "RIGHT$")) {
                const Str& s = string(v);
                t.need(",");
                size_t k = whole(number(expr(t)), streq(n, "MID$") ? 1 : 0);
                size_t start = 0, end = s.size();
                if (streq(n, "LEFT$")) {
                    end = skip(s, 0, k);
                }
                if (streq(n, "MID$")) {
                    start = skip(s, 0, k - 1);
                    if (t.take(",")) {
                        end = skip(s, start, whole(number(expr(t))));
                    }
                }
                if (streq(n, "RIGHT$")) {
                    for (size_t i = skip(s, 0, k); i < s.size();) {
                        next(s, i);
                        next(s, start);
                    }
                }
                t.need(")");
                return s.substr(start, end - start);
            }
            t.need(")");

            size_t i = 0;
            if (streq(n, "LEN")) {
                double k = 0;
                while (i < string(v).size()) {
                    next(string(v), i);
                    ++k;
                }
                return k;
            }
            if (streq(n, "ASC")) {
                check(!string(v).empty(), "EMPTY STRING");
                return double(next(string(v), i));
            }
            if (streq(n, "VAL")) {
                return decimal(string(v), false);
            }
            double x = number(v);
            if (streq(n, "CHR$")) {
                return encode(whole(x, 0, 0x10ffff));
            }
            if (streq(n, "POS")) {
                return double(column);
            }
            if (streq(n, "STR$")) {
                return format(x);
            }
            if (streq(n, "RND")) {
                if (x < 0) {
                    random.seed(static_cast<unsigned>(std::fmod(-x, 2147483646.0)) + 1);
                }
                if (x != 0) {
                    lastRandom = std::generate_canonical<double, 53>(random);
                }
                return lastRandom;
            }
            if (streq(n, "FRE")) {
                return double(pOs->fre());
            }
            double y = streq(n, "ABS") ? std::abs(x)
                : streq(n, "ATN") ? std::atan(x)
                : streq(n, "COS") ? std::cos(x)
                : streq(n, "EXP") ? std::exp(x)
                : streq(n, "INT") ? std::floor(x)
                : streq(n, "LOG") ? std::log(x)
                : streq(n, "SGN") ? double((x > 0) - (x < 0))
                : streq(n, "SIN") ? std::sin(x)
                : streq(n, "SQR") ? std::sqrt(x)
                : std::tan(x);
            check(std::isfinite(y), "NUMERIC RANGE");
            return y;
        }
        PC after(int line) const {
            auto it = program.upper_bound(line);
            return line < 0 || it == program.end() ? PC{} : PC{it->first};
        }
        int lineNumber(Tokens& t) {
            check(!t.token.empty() && std::all_of(t.token.begin(), t.token.end(), digit));
            int n = whole(decimal(Str(t.token), true), 0, 63999);
            t.advance();
            return n;
        }
        PC target(int n) {
            check(program.count(n), "UNDEFINED LINE");
            return {n};
        }
        static void fixCase(Str& text) {
            bool quoted = false;
            for (char& c : text) {
                if (quote(c)) {
                    quoted = !quoted;
                } else if (!quoted) {
                    c = upper(c);
                }
            }
        }
        static void edit(Program& listing, View s) {
            s = trim(s);
            size_t k = 0;
            while (k < s.size() && digit(s[k])) {
                ++k;
            }
            check(k, "LINE NUMBER EXPECTED");
            check(s.find('\0') == View::npos, "NUL IN PROGRAM LINE");
            int n = whole(decimal(Str(s.substr(0, k)), true), 0, 63999);
            s = trim(s.substr(k));
            if (s.empty()) {
                listing.erase(n);
            } else {
                listing[n] = Str(s);
                fixCase(listing[n]);
            }
        }
        Str listing(int lo = 0, int hi = 63999) const {
            Str s;
            for (auto it = program.lower_bound(lo); it != program.end() && it->first <= hi; ++it) {
                s += std::to_string(it->first) + " " + it->second + "\n";
            }
            return s;
        }
        void indexData() {
            if (indexed) {
                return;
            }
            data.clear();
            for (const auto& entry : program) {
                size_t pos = 0;
                while (pos < entry.second.size()) {
                    Tokens t(instruction(entry.second, pos));
                    if (!t.take("DATA")) {
                        continue;
                    }
                    View s = t.rest();
                    size_t k = 0;
                    do {
                        data.push_back(field(s, k));
                    } while (k < s.size());
                    if (!s.empty() && s.back() == ',') {
                        data.emplace_back();
                    }
                }
            }
            indexed = true;
        }
        File& channel(Tokens& t, char mode) {
            int id = whole(number(expr(t)));
            auto it = files.find(id);
            check(it != files.end() && it->second.mode == mode, "BAD CHANNEL");
            return it->second;
        }
        void printing(Tokens& t, File* f) {
            bool newline = true;
            while (!t.token.empty()) {
                if (t.take(";")) {
                    newline = false;
                    continue;
                }
                size_t col = f ? f->column : column;
                if (t.take(",")) {
                    output(Str(10 - col % 10, ' '), f);
                    newline = false;
                    continue;
                }
                View key = t.token;
                if (streq(key, "TAB") || streq(key, "SPC")) {
                    t.advance();
                    t.need("(");
                    int n = whole(number(expr(t)), 0, 65535);
                    t.need(")");
                    size_t spaces = size_t(n);
                    if (streq(key, "TAB")) {
                        spaces = spaces > col ? spaces - col : 0;
                    }
                    output(Str(spaces, ' '), f);
                    newline = false;
                } else {
                    Value v = expr(t);
                    output(v.index() ? string(v) : format(number(v)) + " ", f);
                    newline = true;
                }
            }
            if (newline) {
                output("\n", f);
            }
        }
        void reading(Tokens& t, const Str& cmd, File* f) {
            if (streq(cmd, "INPUT") && !t.token.empty() && quote(t.token.front())) {
                output(string(atom(t)));
                t.need(";");
            }
            Vec<Ref> refs;
            do {
                refs.push_back(ref(t));
            } while (t.take(","));
            t.end();
            if (streq(cmd, "READ")) {
                indexData();
            }
            if (streq(cmd, "INPUT") && !f) {
                inputRefs = std::move(refs);
                inputValues.clear();
                output("? ");
                return;
            }
            Vec<Value> values;
            for (const auto& r : refs) {
                Str value;
                if (streq(cmd, "READ")) {
                    check(datum < data.size(), "OUT OF DATA");
                    value = data[datum++];
                } else if (f->pos == f->bytes.size()) {
                    pOs->STATUS = 64;
                    check(streq(cmd, "GET"), "END OF FILE");
                } else {
                    if (streq(cmd, "GET")) {
                        size_t start = f->pos;
                        next(f->bytes, f->pos);
                        value = f->bytes.substr(start, f->pos - start);
                    } else {
                        value = field(f->bytes, f->pos, true);
                    }
                    pOs->STATUS = f->pos == f->bytes.size() ? 64 : 0;
                }
                values.push_back(stringName(r.name) ? Value(value) : Value(value.empty() ? 0.0 : decimal(value, true)));
            }
            for (size_t i = 0; i < refs.size(); ++i) {
                assign(refs[i], std::move(values[i]));
            }
        }

        void acceptInput(const Str& line) {
            size_t pos = 0;
            bool more;
            do {
                size_t start = pos;
                auto value = field(line, pos);
                more = pos < line.size() || (pos > start && line[pos - 1] == ',');
                const auto& r = inputRefs[inputValues.size()];
                inputValues.push_back(stringName(r.name) ? Value(value) : Value(value.empty() ? 0.0 : decimal(value, true)));
                if (inputValues.size() == inputRefs.size()) {
                    for (size_t i = 0; i < inputRefs.size(); ++i) {
                        assign(inputRefs[i], std::move(inputValues[i]));
                    }
                    inputRefs.clear();
                    inputValues.clear();
                    return;
                }
            } while (more);
            output("?? ");
        }
        void statement(Tokens& t) {
            if (t.token.empty()) {
                return;
            }
            Str cmd = t.take("?") ? "PRINT" : t.name();
            // Re-enter here for IF ... THEN <statement>, including nested IFs.
            while (streq(cmd, "IF")) {
                bool yes = number(expr(t)) != 0;
                bool then = t.take("THEN");
                if (!then) {
                    t.need("GOTO");
                }
                if (!yes) {
                    if (pc.line == current) {
                        pc = after(current);
                    }
                    return;
                }
                if (!then || (!t.token.empty() && digit(t.token.front()))) {
                    pc = target(lineNumber(t));
                    t.end();
                    return;
                }
                cmd = t.take("?") ? "PRINT" : t.name();
            }
            if (streq(cmd, "REM") || streq(cmd, "DATA")) {
                return;
            }
            if (streq(cmd, "PRINT")) {
                File* f = nullptr;
                if (t.take("#")) {
                    f = &channel(t, 'W');
                    t.need(",");
                }
                printing(t, f);
            } else if (streq(cmd, "INPUT") || streq(cmd, "GET") || streq(cmd, "READ")) {
                File* f = nullptr;
                if (streq(cmd, "GET") || (streq(cmd, "INPUT") && t.token == "#")) {
                    t.need("#");
                    f = &channel(t, 'R');
                    t.need(",");
                }
                reading(t, cmd, f);
            } else if (streq(cmd, "FOR")) {
                Str name = t.name();
                check(!stringName(name), "TYPE MISMATCH");
                t.need("=");
                double start = number(expr(t));
                t.need("TO");
                double limit = number(expr(t)), step = t.take("STEP") ? number(expr(t)) : 1;
                t.end();
                assign({name,{}}, start);
                auto it = std::find_if(loops.begin(), loops.end(), [&](const Loop& l) { return l.var == name; });
                loops.erase(it, loops.end());
                loops.push_back({name, limit, step, pc});
            } else if (streq(cmd, "NEXT")) {
                do {
                    Str name = t.token.empty() ? Str{} : t.name();
                    while (!loops.empty() && !name.empty() && loops.back().var != name) {
                        loops.pop_back();
                    }
                    check(!loops.empty(), "NEXT WITHOUT FOR");
                    auto& l = loops.back();
                    double n = number(vars.at(l.var)) + l.step;
                    check(std::isfinite(n), "OVERFLOW");
                    vars[l.var] = n;
                    if (l.step >= 0 ? n <= l.limit : n >= l.limit) {
                        pc = l.body;
                        return;
                    }
                    loops.pop_back();
                } while (t.take(","));
            } else if (streq(cmd, "ON") || streq(cmd, "GOTO") || streq(cmd, "GOSUB")) {
                int chosen = 1;
                if (streq(cmd, "ON")) {
                    chosen = whole(number(expr(t)), 0, 255);
                    cmd = t.name();
                    check(streq(cmd, "GOTO") || streq(cmd, "GOSUB"));
                }
                int dest = -1, i = 0;
                do {
                    int n = lineNumber(t);
                    if (++i == chosen) {
                        dest = n;
                    }
                } while (t.take(","));
                t.end();
                if (dest >= 0) {
                    PC to = target(dest);
                    if (streq(cmd, "GOSUB")) {
                        calls.push_back(pc);
                    }
                    pc = to;
                }
            } else if (streq(cmd, "RETURN")) {
                t.end();
                check(!calls.empty(), "RETURN WITHOUT GOSUB");
                pc = calls.back();
                calls.pop_back();
            } else if (streq(cmd, "STOP") || streq(cmd, "END")) {
                t.end();
                resume = pc;
                pc = {};
                if (streq(cmd, "STOP")) {
                    output("BREAK" + (current < 0 ? Str{} : " IN " + std::to_string(current)) + "\n");
                }
            } else if (streq(cmd, "CONT")) {
                t.end();
                check(resume.line != -2, "CAN'T CONTINUE");
                pc = resume;
                resume = {};
            } else if (streq(cmd, "RESTORE")) {
                t.end();
                datum = 0;
            } else if (streq(cmd, "DIM")) {
                do {
                    Ref r = ref(t);
                    check(!r.indices.empty());
                    auto& a = arrays[r.name];
                    check(a.bounds.empty(), "REDIMENSIONED ARRAY");
                    dimensions(a, r.indices, r.name);
                } while (t.take(","));
            } else if (streq(cmd, "DEF")) {
                Str fn = t.name();
                if (fn == "FN") {
                    fn = t.name();
                } else {
                    check(fn.size() > 2 && fn.substr(0, 2) == "FN");
                    fn.erase(0, 2);
                }
                t.need("(");
                Str arg = t.name();
                t.need(")");
                t.need("=");
                check(!stringName(fn) && !stringName(arg) && !t.token.empty());
                defs[fn] = {arg, Str(t.rest())};
                return;
            } else if (streq(cmd, "CLR")) {
                t.end();
                clear();
            } else if (streq(cmd, "NEW")) {
                t.end();
                newCommand();
            } else if (streq(cmd, "RUN")) {
                PC start = t.token.empty() ? (program.empty() ? PC{} : PC{program.begin()->first}) : target(lineNumber(t));
                t.end();
                clear();
                pc = start;
            } else if (streq(cmd, "LIST")) {
                int lo = 0, hi = 63999;
                if (!t.token.empty()) {
                    if (t.token != "-") {
                        hi = lo = lineNumber(t);
                    }
                    if (t.take("-")) {
                        hi = t.token.empty() ? 63999 : lineNumber(t);
                    }
                }
                t.end();
                output(listing(lo, hi));
            } else if (streq(cmd, "OPEN")) {
                int id = whole(number(expr(t)));
                t.need(",");
                Str name = string(expr(t));
                t.end();
                check(!files.count(id), "CHANNEL ALREADY OPEN");
                check(name.size() > 2 && name[name.size() - 2] == ',' && name.find('\0') == Str::npos, "BAD FILENAME");
                char mode = upper(name.back());
                name.resize(name.size() - 2);
                check(mode == 'R' || mode == 'W', "BAD MODE");
                File f{name,{}, mode};
                pOs->STATUS = 0;
                if (mode == 'R') {
                    f.bytes = pOs->readFile(f.name);
                    if (pOs->STATUS != 0) {
                        return;
                    }
                    skip(f.bytes, 0, f.bytes.size());
                }
                files.emplace(id, std::move(f));
            } else if (streq(cmd, "CLOSE")) {
                int id = whole(number(expr(t)));
                t.end();
                auto it = files.find(id);
                check(it != files.end(), "BAD CHANNEL");
                auto& f = it->second;
                pOs->STATUS = 0;
                if (f.mode == 'W') {
                    pOs->writeFile(f.name, f.bytes.c_str());
                    if (pOs->STATUS != 0) {
                        return;
                    }
                }
                files.erase(it);
            } else if (streq(cmd, "LOAD") || streq(cmd, "SAVE")) {
                Str name = string(expr(t));
                t.end();
                check(name.find('\0') == Str::npos, "BAD FILENAME");
                pOs->STATUS = 0;
                if (streq(cmd, "SAVE")) {
                    pOs->writeFile(name, listing().c_str());
                } else {
                    Str src = pOs->readFile(name);
                    if (pOs->STATUS != 0) {
                        return;
                    }
                    skip(src, 0, src.size());
                    Program loaded;
                    for (size_t pos = 0; pos < src.size();) {
                        size_t end = src.find('\n', pos);
                        View line = trim(View(src).substr(pos, end == Str::npos ? end : end - pos));
                        if (!line.empty()) {
                            edit(loaded, line);
                        }
                        if (end == Str::npos) {
                            break;
                        }
                        pos = end + 1;
                    }
                    program.swap(loaded);
                    clear();
                    pc = {};
                }
            } else if (streq(cmd, "QUIT")) {
                t.end();
                quit = true;
                pc = {};
            } else {
                Str name = streq(cmd, "LET") ? t.name() : cmd;
                Ref r{name, indices(t)};
                t.need("=");
                Value v = expr(t);
                t.end();
                assign(r, std::move(v));
            }
            t.end();
        }

        Vec<Ref> inputRefs;
        Vec<Value> inputValues;
        bool submitted = false;
        Str nextInput, error;

        void stop() {
            pc = {};
            inputRefs.clear();
            inputValues.clear();
            submitted = false;
            nextInput.clear();
        }

        StepResult cycleOnce() {
            static Str buffer;
            error.clear();
            try {
                if (!inputRefs.empty() || pc.line == -2) {
                    if (!submitted) {
                        return NEED_INPUT;
                    }
                    submitted = false;
                    Str direct = std::move(nextInput);
                    column = 0;
                    skip(direct, 0, direct.size());
                    if (!inputRefs.empty()) {
                        try {
                            acceptInput(direct);
                        } catch (const char* reason) {
                            if (View(reason) != "BAD DATA") {
                                throw;
                            }
                            inputValues.clear();
                            error = "?REDO FROM START";
                            return ERROR;
                        }
                        return !inputRefs.empty() || pc.line == -2 ? NEED_INPUT : RUNNING;
                    }
                    current = -1;
                    View s = trim(direct);
                    if (s.empty()) {
                        return NEED_INPUT;
                    }
                    if (digit(s.front())) {
                        edit(program, s);
                        clear();
                        return NEED_INPUT;
                    }
                    pc = {-1, 0, std::make_shared<Str>(std::move(direct))};
                }
                // perform one operation
                if (pc.line != -2) {
                    current = pc.line;
                    const Str& line = current < 0 ? *pc.direct : program.at(current);
                    // Copy needed: Own the instruction while LOAD or NEW can replace the source.
                    buffer = instruction(line, pc.offset);
                    if (pc.offset >= line.size()) {
                        pc = after(current);
                    }
                    Tokens t(buffer);
                    statement(t);
                }
            } catch (const char* reason) {
                error = "?" + Str(reason) + " ERROR" + (current < 0 ? Str{} : " IN " + std::to_string(current));
            } catch (const std::bad_alloc&) {
                error = "?OUT OF MEMORY";
            } catch (const std::length_error&) {
                error = "?STRING OR ARRAY TOO LARGE";
            }
            if (!error.empty()) {
                resume = {};
                stop();
                return ERROR;
            }
            if (quit) {
                return QUIT;
            }

            if (!inputRefs.empty() || pc.line == -2) {
                return NEED_INPUT;
            }
            return RUNNING;
        }
    };

    static Interpreter machine;

    void basicReset(BASIC_OS* os) {
        pOs = os;
        machine = Interpreter{};
        if (os) {
            os->STATUS = 0;
        }
    }
    void basicSendInput(Str str, bool echo) {
        if (basicDirectMode()) {
            Interpreter::fixCase(str);
        }
        if (echo && pOs) {
            pOs->print(str.c_str());
            pOs->print("\n");
        }
        machine.nextInput = std::move(str);
        machine.submitted = true;
    }
    void basicStop() {
        machine.resume = machine.pc;
        machine.stop();
    }
    bool basicDirectMode() { return machine.inputRefs.empty() && machine.pc.line == -2; }
    bool basicWantsNumber() {
        return machine.inputValues.size() < machine.inputRefs.size()
            && !stringName(machine.inputRefs[machine.inputValues.size()].name);
    }
    std::string_view basicProgramLine(int number) {
        auto line = machine.program.find(number);
        return line == machine.program.end() ? View{} : View(line->second);
    }
    int basicLastLine() { return machine.program.empty() ? 0 : machine.program.rbegin()->first; }
    const std::string& basicError() { return machine.error; }
    StepResult basicStep() { return pOs ? machine.cycleOnce() : NEED_RESET; }
} // namespace BASIC
