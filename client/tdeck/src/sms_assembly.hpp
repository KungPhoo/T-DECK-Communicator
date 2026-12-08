#pragma once
#include "phone/drivers/SmsPdu.h"
#include <algorithm>
#include <cstdlib>

namespace client {
// A manifest records one fingerprint per sequence position. Completed manifests
// retain only fingerprints, so a replay after SIM deletion or USB reset cannot
// recreate a message the owner already dismissed.
template <class Store>
bool persistDelivery(Store& store, const sms::Delivery& d) {
    const std::string blank(32, '-');
    std::string groupKey = std::to_string(d.addressType) + ":" + std::to_string(d.sender.size()) + ":" + d.sender + ":"
                         + std::to_string(d.pid) + ":" + std::to_string(d.dcs) + ":" + std::to_string(d.referenceBits) + ":"
                         + std::to_string(d.reference) + ":" + std::to_string(d.total);
    std::string stamp    = std::to_string(d.timestamp);
    std::string part     = store.hash(groupKey + ":" + stamp + ":" + std::to_string(d.sequence) + ":" + d.units);
    std::string group    = store.hash(d.referenceBits ? groupKey : part);
    std::vector<std::string> names;
    if (!store.generations(group, names)) {
        return false;
    }
    size_t pos = (d.sequence - 1) * 32;
    std::string selected, slots, anchor;
    unsigned candidates = 0;
    auto discardParts   = [&](const std::string& fingerprints) {
        for (size_t i = 0; i < fingerprints.size(); i += 32) {
            store.discard(group + "/" + fingerprints.substr(i, 32) + ".seg");
        }
    };
    for (const auto& name : names) {
        std::string state;
        if (!store.read(group + "/" + name, state)) {
            return false;
        }
        size_t sep = state.find('\n');
        if (sep == state.npos || sep < 2 || state.size() - sep - 1 != d.total * 32 || (state[0] != 'P' && state[0] != 'D')) {
            return false;
        }
        auto first        = state.substr(1, sep - 1);
        auto fingerprints = state.substr(sep + 1);
        bool match        = fingerprints.compare(pos, 32, part) == 0;
        if (state[0] == 'D') {
            if (match) {
                if (!store.finish(name)) {
                    return false;
                }
                discardParts(fingerprints);
                return true;
            }
            continue;
        }
        // References wrap. Widely separated service-centre timestamps belong
        // to separate generations. Keep older partials for late arrivals.
        if (std::llabs(std::atoll(first.c_str()) - d.timestamp) > 7 * 86400) {
            continue;
        }
        ++candidates;
        if (match || fingerprints.compare(pos, 32, blank) == 0) {
            selected = name;
            slots    = std::move(fingerprints);
            anchor   = first;
        }
    }
    if (candidates > 1 || (candidates && selected.empty())) {
        return false;
    }
    if (selected.empty()) {
        selected = part;
        anchor   = stamp;
        slots.assign(d.total * 32, '-');
    }
    const std::string prefix   = group + "/";
    const std::string manifest = prefix + selected;
    if (slots.compare(pos, 32, part) != 0) {
        if (!store.save(prefix + part + ".seg", d.units)) {
            return false;
        }
        slots.replace(pos, 32, part);
        if (!store.save(manifest, "P" + anchor + "\n" + slots)) {
            return false;
        }
    }
    if (slots.find('-') != slots.npos) {
        return true;
    }

    std::string units, body;
    for (size_t i = 0; i < slots.size(); i += 32) {
        std::string piece;
        if (!store.read(prefix + slots.substr(i, 32) + ".seg", piece)) {
            return false;
        }
        units += piece;
    }
    if (!sms::deliveryText(d.coding, units, body) || !store.stage(selected, d.sender, anchor, body) || !store.save(manifest, "D" + anchor + "\n" + slots) || !store.finish(selected)) {
        return false;
    }
    discardParts(slots);
    return true;
}
}
