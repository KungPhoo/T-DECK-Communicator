#include "../src/phone_book.hpp"
#include <cassert>

int main() {
    using client::lookupPhone;
    const std::string book = "https://example.test/\naccount\n+4912345\tZoë\n555\tAlex\n";
    assert(lookupPhone(book, "0049 (123)-45") == "Zoë");
    assert(lookupPhone(book, "+4912345") == "Zoë");
    assert(lookupPhone(book, "555") == "Alex");
    assert(lookupPhone(book, "55") == "55");
    assert(lookupPhone(book, "Service") == "Service");
    assert(lookupPhone(book, "") == "Unknown caller");
}
