#include "../src/sms_assembly.hpp"
#include <cassert>
#include <map>

struct Card {
    std::map<std::string, std::string> files, ready, inbox, ids;
    unsigned published = 0, writes = 0, failAt = 0;
    std::string hash(const std::string& value) {
        auto& id = ids[value];
        if (id.empty()) {
            id = std::to_string(ids.size());
            id.insert(0, 32 - id.size(), '0');
        }
        return id;
    }
    bool generations(const std::string& group, std::vector<std::string>& names) {
        for (const auto& entry : files) {
            if (entry.first.size() == 65 && entry.first.substr(0, 32) == group) {
                names.push_back(entry.first.substr(33));
            }
        }
        return true;
    }
    bool read(const std::string& path, std::string& data) {
        if (!files.count(path)) {
            return false;
        }
        data = files.at(path);
        return true;
    }
    bool save(const std::string& path, const std::string& data) {
        if (++writes == failAt) {
            return false;
        }
        files[path] = data;
        return true;
    }
    void discard(const std::string& path) { files.erase(path); }
    bool stage(const std::string& id, const std::string&, const std::string&, const std::string& body) {
        if (++writes == failAt) {
            return false;
        }
        ready[id] = body;
        return true;
    }
    bool finish(const std::string& id) {
        if (++writes == failAt) {
            return false;
        }
        if (ready.count(id)) {
            inbox[id] = ready.at(id);
            ready.erase(id);
            ++published;
        }
        return true;
    }
};

sms::Delivery parse(std::string pdu) {
    sms::Delivery result;
    assert(sms::decodeDelivery(pdu, pdu.size() / 2 - 1, result));
    return result;
}

int main() {
    const std::string header = "004004912143000062218021436500";
    auto first               = parse(header + "08050003AA020182");
    auto second              = parse(header + "08050003AA020284");
    assert(first.sender == "+1234" && first.referenceBits == 8 && first.reference == 170);
    assert(first.units == "A" && second.units == "B");
    auto wide = parse(header + "090608041234020141");
    assert(wide.referenceBits == 16 && wide.reference == 0x1234 && wide.units == "A");
    auto escape               = parse(header + "08050003AB020136");
    auto euro                 = parse(header + "08050003AB0202CA");
    const std::string unicode = "004004912143000862218021436500";
    auto high                 = parse(unicode + "08050003190201D83D");
    auto low                  = parse(unicode + "08050003190202DE00");

    for (unsigned failure = 1; failure <= 5; ++failure) {
        Card card;
        assert(client::persistDelivery(card, second));
        // Recreate the store from its durable state between arrivals.
        Card restarted = card;
        assert(client::persistDelivery(restarted, second) && restarted.inbox.empty());
        auto conflict  = second;
        conflict.units = "X";
        assert(!client::persistDelivery(restarted, conflict));
        restarted.failAt = restarted.writes + failure;
        assert(!client::persistDelivery(restarted, first));
        assert(client::persistDelivery(restarted, first));
        assert(restarted.published == 1 && restarted.inbox.begin()->second == "AB");
        assert(restarted.files.size() == 1);
        restarted.inbox.clear();
        assert(client::persistDelivery(restarted, second) && restarted.inbox.empty());
        assert(restarted.published == 1);
    }
    // A full-size UCS2 segment carries 67 two-byte characters after its UDH.
    Card large;
    std::string expected;
    for (unsigned i = 0; i < 67; ++i) {
        expected += "界";
    }
    for (auto seq : { "03", "01", "02" }) {
        std::string raw = unicode + "8C0500039903" + seq;
        for (unsigned i = 0; i < 67; ++i) {
            raw += "754C";
        }
        assert(client::persistDelivery(large, parse(raw)));
    }
    assert(large.published == 1 && large.inbox.begin()->second == expected + expected + expected);
    Card mixed;
    assert(client::persistDelivery(mixed, low));
    assert(client::persistDelivery(mixed, euro));
    assert(mixed.inbox.empty());
    assert(client::persistDelivery(mixed, high) && client::persistDelivery(mixed, escape));
    std::vector<std::string> bodies;
    for (const auto& item : mixed.inbox) {
        bodies.push_back(item.second);
    }
    assert(std::find(bodies.begin(), bodies.end(), "😀") != bodies.end());
    assert(std::find(bodies.begin(), bodies.end(), "€") != bodies.end());
    auto lone = parse("0000049121430000622180214365000141");
    assert(lone.total == 1 && client::persistDelivery(mixed, lone));
    for (auto invalid : { header + "08050003AA020082", header + "08050003AA020382", header + "08050003AA0201",
                          header + "08050803AA020182", header + "08050003AA0201XX" }) {
        sms::Delivery ignored;
        assert(!sms::decodeDelivery(invalid, invalid.size() / 2 - 1, ignored));
    }
}
