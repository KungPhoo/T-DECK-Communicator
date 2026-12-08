#include "SmsPdu.h"

#include <algorithm>
#include <utility>

namespace sms {

namespace {

constexpr int kMaxDigits = 20;
constexpr size_t kSinglePlaces7 = 160, kPartPlaces7 = 153;
constexpr size_t kSingleUnits = 70, kPartUnits = 67;
constexpr uint8_t kEscape = 0x1B;

// The basic table of ITU 03.38 as Unicode (the entry of 0x1B is the escape and
// has no character).
constexpr uint16_t kBasic[128] = {
    0x40,  0xA3,  0x24,  0xA5,  0xE8,  0xE9,  0xF9, 0xEC,  0xF2,  0xC7,  0x0A,
    0xD8,  0xF8,  0x0D,  0xC5,  0xE5,  0x394, 0x5F, 0x3A6, 0x393, 0x39B, 0x3A9,
    0x3A0, 0x3A8, 0x3A3, 0x398, 0x39E, 0,     0xC6, 0xE6,  0xDF,  0xC9,  0x20,
    0x21,  0x22,  0x23,  0xA4,  0x25,  0x26,  0x27, 0x28,  0x29,  0x2A,  0x2B,
    0x2C,  0x2D,  0x2E,  0x2F,  0x30,  0x31,  0x32, 0x33,  0x34,  0x35,  0x36,
    0x37,  0x38,  0x39,  0x3A,  0x3B,  0x3C,  0x3D, 0x3E,  0x3F,  0xA1,  0x41,
    0x42,  0x43,  0x44,  0x45,  0x46,  0x47,  0x48, 0x49,  0x4A,  0x4B,  0x4C,
    0x4D,  0x4E,  0x4F,  0x50,  0x51,  0x52,  0x53, 0x54,  0x55,  0x56,  0x57,
    0x58,  0x59,  0x5A,  0xC4,  0xD6,  0xD1,  0xDC, 0xA7,  0xBF,  0x61,  0x62,
    0x63,  0x64,  0x65,  0x66,  0x67,  0x68,  0x69, 0x6A,  0x6B,  0x6C,  0x6D,
    0x6E,  0x6F,  0x70,  0x71,  0x72,  0x73,  0x74, 0x75,  0x76,  0x77,  0x78,
    0x79,  0x7A,  0xE4,  0xF6,  0xF1,  0xFC,  0xE0};

struct Extension {
  uint8_t code;
  uint32_t codePoint;
};
constexpr Extension kExtension[] = {
    {0x0A, 0x0C}, {0x14, '^'}, {0x28, '{'}, {0x29, '}'}, {0x2F, '\\'},
    {0x3C, '['},  {0x3D, '~'}, {0x3E, ']'}, {0x40, '|'}, {0x65, 0x20AC}};

// The next code point of a UTF-8 text at s[i]; false for anything that is not
// well formed (a stray continuation byte, an overlong form, a surrogate, beyond
// U+10FFFF).
bool next(const std::string &s, size_t &i, uint32_t &cp) {
  const unsigned char c = (unsigned char)s[i];
  size_t n;
  if (c < 0x80) {
    cp = c;
    n = 1;
  } else if ((c & 0xE0) == 0xC0) {
    cp = c & 0x1F;
    n = 2;
  } else if ((c & 0xF0) == 0xE0) {
    cp = c & 0x0F;
    n = 3;
  } else if ((c & 0xF8) == 0xF0) {
    cp = c & 0x07;
    n = 4;
  } else {
    return false;
  }
  if (i + n > s.size()) {
    return false;
  }
  for (size_t k = 1; k < n; ++k) {
    const unsigned char d = (unsigned char)s[i + k];
    if ((d & 0xC0) != 0x80) {
      return false;
    }
    cp = (cp << 6) | (d & 0x3F);
  }
  if ((n == 2 && cp < 0x80) || (n == 3 && cp < 0x800) ||
      (n == 4 && cp < 0x10000)) {
    return false;
  }
  if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) {
    return false;
  }
  i += n;
  return true;
}

// The code points of a text; false for invalid UTF-8 or a NUL.
bool codePoints(const std::string &s, std::vector<uint32_t> &out) {
  for (size_t i = 0; i < s.size();) {
    uint32_t cp;
    if (!next(s, i, cp) || cp == 0) {
      return false;
    }
    out.push_back(cp);
  }
  return true;
}

bool gsmPlaces(uint32_t cp, uint8_t (&places)[2], size_t &n) {
  for (int code = 0; code < 128; ++code) {
    if (code != kEscape && kBasic[code] == cp) {
      places[0] = (uint8_t)code;
      n = 1;
      return true;
    }
  }
  for (const Extension &e : kExtension) {
    if (e.codePoint == cp) {
      places[0] = kEscape;
      places[1] = e.code;
      n = 2;
      return true;
    }
  }
  return false;
}

bool addressOctets(const std::string &phone, std::string &hex, int &digits) {
  hex.clear();
  size_t start = 0;
  bool international = false;
  if (!phone.empty() && phone[0] == '+') {
    international = true;
    start = 1;
  }
  std::vector<uint8_t> nibbles;
  for (size_t i = start; i < phone.size(); ++i) {
    const char c = phone[i];
    if (c >= '0' && c <= '9') {
      nibbles.push_back((uint8_t)(c - '0'));
    } else if (c == '*') {
      nibbles.push_back(0xA);
    } else if (c == '#') {
      nibbles.push_back(0xB);
    } else {
      return false;
    }
  }
  if (nibbles.empty() || nibbles.size() > (size_t)kMaxDigits) {
    return false;
  }
  digits = (int)nibbles.size();
  static const char *const hexDigits = "0123456789ABCDEF";
  hex += international ? "91" : "81";
  for (size_t i = 0; i < nibbles.size(); i += 2) {
    const uint8_t low = nibbles[i];
    const uint8_t high = i + 1 < nibbles.size() ? nibbles[i + 1] : 0xF;
    hex += hexDigits[high];
    hex += hexDigits[low];
  }
  return true;
}

void appendHex(std::string &out, const std::vector<uint8_t> &bytes) {
  static const char *const hexDigits = "0123456789ABCDEF";
  for (uint8_t b : bytes) {
    out += hexDigits[b >> 4];
    out += hexDigits[b & 0x0F];
  }
}

// The 7-bit places packed from bit `startBit` of a buffer that already holds
// `prefix` bytes.
std::vector<uint8_t> pack7(const std::vector<uint8_t> &prefix,
                           const uint8_t *places, size_t count,
                           size_t startBit) {
  std::vector<uint8_t> out(prefix);
  out.resize((startBit + count * 7 + 7) / 8, 0);
  for (size_t i = 0; i < count; ++i) {
    for (size_t b = 0; b < 7; ++b) {
      if ((places[i] >> b) & 1) {
        const size_t bit = startBit + i * 7 + b;
        out[bit / 8] |= (uint8_t)(1u << (bit % 8));
      }
    }
  }
  return out;
}

// The message around a user data field: service centre (the modem's own), first
// octet, reference, address, protocol, coding, validity, length, data.
Part build(const std::string &addressHex, int digits, bool concatenated,
           uint8_t dcs, int udl, const std::vector<uint8_t> &ud) {
  std::string tpdu;
  appendHex(tpdu,
            {(uint8_t)(concatenated ? 0x51 : 0x11), 0x00, (uint8_t)digits});
  tpdu += addressHex;
  appendHex(tpdu, {0x00, dcs, 0xA7, (uint8_t)udl});
  appendHex(tpdu, ud);
  Part part;
  part.tpduLength = (int)(tpdu.size() / 2);
  part.hex = "00" + tpdu;
  return part;
}

std::vector<uint8_t> header(uint8_t reference, size_t total, size_t sequence) {
  return {0x05, 0x00, 0x03, reference, (uint8_t)total, (uint8_t)sequence};
}

} // namespace

bool toGsm7(const std::string &utf8, std::vector<uint8_t> &places) {
  places.clear();
  std::vector<uint32_t> cps;
  if (!codePoints(utf8, cps)) {
    return false;
  }
  for (uint32_t cp : cps) {
    uint8_t p[2];
    size_t n = 0;
    if (!gsmPlaces(cp, p, n)) {
      return false;
    }
    for (size_t k = 0; k < n; ++k) {
      places.push_back(p[k]);
    }
  }
  return true;
}

bool encode(const std::string &phone, const std::string &utf8,
            uint8_t reference, Coding &coding, std::vector<Part> &parts) {
  parts.clear();
  std::string address;
  int digits = 0;
  if (!addressOctets(phone, address, digits) || utf8.empty()) {
    return false;
  }
  std::vector<uint32_t> cps;
  if (!codePoints(utf8, cps)) {
    return false;
  }

  std::vector<uint8_t> places;
  if (toGsm7(utf8, places)) {
    coding = Coding::Gsm7;
    if (places.size() <= kSinglePlaces7) {
      parts.push_back(build(address, digits, false, 0x00, (int)places.size(),
                            pack7({}, places.data(), places.size(), 0)));
      return true;
    }
    // Parts of at most 153 places; a pair of escape and code is never cut.
    std::vector<std::pair<size_t, size_t>> cuts;
    for (size_t at = 0; at < places.size();) {
      size_t take = std::min(kPartPlaces7, places.size() - at);
      if (take == kPartPlaces7 && places[at + take - 1] == kEscape) {
        --take;
      }
      cuts.push_back({at, take});
      at += take;
    }
    if (cuts.size() > 255) {
      return false;
    }
    for (size_t k = 0; k < cuts.size(); ++k) {
      // The header takes 48 bits; the text starts at the next septet boundary,
      // bit 49, and the length counts the seven places that the header and the
      // filler bit take.
      const std::vector<uint8_t> udh = header(reference, cuts.size(), k + 1);
      parts.push_back(
          build(address, digits, true, 0x00, (int)(7 + cuts[k].second),
                pack7(udh, places.data() + cuts[k].first, cuts[k].second, 49)));
    }
    return true;
  }

  coding = Coding::Ucs2;
  std::vector<uint16_t> units;
  for (uint32_t cp : cps) {
    if (cp >= 0x10000) {
      cp -= 0x10000;
      units.push_back((uint16_t)(0xD800 + (cp >> 10)));
      units.push_back((uint16_t)(0xDC00 + (cp & 0x3FF)));
    } else {
      units.push_back((uint16_t)cp);
    }
  }
  const auto octets = [&](size_t from, size_t count,
                          std::vector<uint8_t> prefix) {
    for (size_t i = from; i < from + count; ++i) {
      prefix.push_back((uint8_t)(units[i] >> 8));
      prefix.push_back((uint8_t)(units[i] & 0xFF));
    }
    return prefix;
  };
  if (units.size() <= kSingleUnits) {
    parts.push_back(build(address, digits, false, 0x08, (int)(units.size() * 2),
                          octets(0, units.size(), {})));
    return true;
  }
  std::vector<std::pair<size_t, size_t>> cuts;
  for (size_t at = 0; at < units.size();) {
    size_t take = std::min(kPartUnits, units.size() - at);
    if (take == kPartUnits && units[at + take - 1] >= 0xD800 &&
        units[at + take - 1] < 0xDC00) {
      --take; // not between the halves of a pair
    }
    cuts.push_back({at, take});
    at += take;
  }
  if (cuts.size() > 255) {
    return false;
  }
  for (size_t k = 0; k < cuts.size(); ++k) {
    const std::vector<uint8_t> ud = octets(
        cuts[k].first, cuts[k].second, header(reference, cuts.size(), k + 1));
    parts.push_back(build(address, digits, true, 0x08, (int)ud.size(), ud));
  }
  return true;
}

} // namespace sms

#include "AtParser.h"
#include <cstdio>

namespace sms {
namespace {
    int nibble(char c) {
        if (c >= '0' && c <= '9') {
            return c - '0';
        }
        if (c >= 'A' && c <= 'F') {
            return c - 'A' + 10;
        }
        if (c >= 'a' && c <= 'f') {
            return c - 'a' + 10;
        }
        return -1;
    }
    void appendPoint(std::string& out, unsigned cp) {
        if (cp < 128) {
            out += char(cp);
            return;
        }
        int shift = cp < 2048 ? 6 : cp < 65536 ? 12
                                               : 18;
        out += char((shift == 6 ? 0xc0 : shift == 12 ? 0xe0
                                                     : 0xf0)
                    | (cp >> shift));
        while (shift) {
            shift -= 6;
            out += char(0x80 | ((cp >> shift) & 63));
        }
    }
    std::string septets(const uint8_t* bytes, size_t first, size_t count) {
        std::string units;
        for (size_t s = first; s < first + count; ++s) {
            unsigned value = 0;
            for (unsigned j = 0; j < 7; ++j) {
                size_t bit = 7 * s + j;
                value |= ((bytes[bit / 8] >> (bit % 8)) & 1) << j;
            }
            units += char(value);
        }
        return units;
    }
}

bool deliveryText(Coding coding, const std::string& units, std::string& utf8) {
    utf8.clear();
    for (size_t i = 0; i < units.size();) {
        unsigned cp = uint8_t(units[i++]);
        if (coding == Coding::Gsm7) {
            if (cp >= 128) {
                return false;
            }
            if (cp == kEscape) {
                if (i == units.size()) {
                    return false;
                }
                unsigned ext = uint8_t(units[i++]);
                auto e       = std::find_if(std::begin(kExtension), std::end(kExtension),
                                            [ext](const Extension& entry) { return entry.code == ext; });
                if (e == std::end(kExtension)) {
                    return false;
                }
                cp = e->codePoint;
            } else {
                cp = kBasic[cp];
            }
        } else {
            if (i == units.size()) {
                return false;
            }
            cp = (cp << 8) | uint8_t(units[i++]);
            if (cp >= 0xd800 && cp <= 0xdbff) {
                if (units.size() - i < 2) {
                    return false;
                }
                unsigned lo = uint8_t(units[i]) * 256 + uint8_t(units[i + 1]);
                if (lo < 0xdc00 || lo > 0xdfff) {
                    return false;
                }
                i += 2;
                cp = 0x10000 + (cp - 0xd800) * 1024 + lo - 0xdc00;
            } else if (cp >= 0xdc00 && cp <= 0xdfff) {
                return false;
            }
        }
        appendPoint(utf8, cp);
    }
    return true;
}

bool decodeDelivery(const std::string& hex, size_t tpduLength, Delivery& out) {
    if (hex.empty() || hex.size() % 2 || hex.size() > 512) {
        return false;
    }
    std::vector<uint8_t> b;
    for (size_t i = 0; i < hex.size(); i += 2) {
        int a = nibble(hex[i]), c = nibble(hex[i + 1]);
        if (a < 0 || c < 0) {
            return false;
        }
        b.push_back(uint8_t(a * 16 + c));
    }
    size_t i = 1 + b[0];
    if (i > b.size() || b.size() - i != tpduLength || tpduLength < 13) {
        return false;
    }
    unsigned flags = b[i++];
    if ((flags & 3) != 0) {
        return false;
    } // SMS-DELIVER
    Delivery d;
    unsigned digits = b[i++];
    d.addressType   = b[i++];
    size_t octets   = (digits + 1) / 2;
    if (!digits || digits > 20 || i + octets + 10 > b.size()) {
        return false;
    }
    if ((d.addressType & 0x70) == 0x50) {
        if (!deliveryText(Coding::Gsm7, septets(&b[i], 0, digits * 4 / 7), d.sender)) {
            return false;
        }
        for (unsigned char c : d.sender) {
            if (c < 32 || c == 127) {
                return false;
            }
        }
    } else {
        if ((d.addressType & 0x70) == 0x10) {
            d.sender = "+";
        }
        for (unsigned n = 0; n < digits; ++n) {
            unsigned v = (b[i + n / 2] >> (4 * (n % 2))) & 15;
            if (v == 15) {
                return false;
            }
            d.sender += "0123456789*#abc"[v];
        }
    }
    i += octets;
    d.pid = b[i++];
    d.dcs = b[i++];
    unsigned alphabet;
    if ((d.dcs & 0x80) == 0 && !(d.dcs & 0x20)) {
        alphabet = (d.dcs >> 2) & 3;
    } else if ((d.dcs & 0xf0) == 0xf0) {
        alphabet = (d.dcs >> 2) & 1;
    } else if (d.dcs >= 0xc0 && d.dcs < 0xf0) {
        alphabet = d.dcs >= 0xe0 ? 2 : 0;
    } else {
        return false;
    }
    if (alphabet != 0 && alphabet != 2) {
        return false;
    }
    d.coding  = alphabet == 2 ? Coding::Ucs2 : Coding::Gsm7;
    bool west = b[i + 6] & 8;
    b[i + 6] &= 0xf7;
    unsigned t[7];
    for (auto& v : t) {
        unsigned x = b[i++];
        if ((x & 15) > 9 || (x >> 4) > 9) {
            return false;
        }
        v = (x & 15) * 10 + (x >> 4);
    }
    char scts[32];
    snprintf(scts, sizeof(scts), "%02u/%02u/%02u,%02u:%02u:%02u%c%02u", t[0], t[1], t[2], t[3], t[4], t[5], west ? '-' : '+', t[6]);
    if (!at::parseScts(scts, &d.timestamp)) {
        return false;
    }
    size_t length = b[i++], bytes = alphabet == 2 ? length : (length * 7 + 7) / 8;
    if (bytes > 140 || bytes != b.size() - i) {
        return false;
    }
    size_t header = 0;
    if (flags & 0x40) {
        if (!bytes || (header = 1 + b[i]) > bytes) {
            return false;
        }
        for (size_t pos = 1; pos < header;) {
            if (header - pos < 2) {
                return false;
            }
            unsigned ie = b[i + pos++], len = b[i + pos++];
            if (len > header - pos) {
                return false;
            }
            if (ie == 0 || ie == 8) {
                if (d.referenceBits || len != (ie == 0 ? 3 : 4)) {
                    return false;
                }
                d.referenceBits = ie == 0 ? 8 : 16;
                d.reference     = b[i + pos];
                if (ie == 8) {
                    d.reference = d.reference * 256 + b[i + pos + 1];
                }
                d.total    = b[i + pos + len - 2];
                d.sequence = b[i + pos + len - 1];
                if (!d.total || !d.sequence || d.sequence > d.total) {
                    return false;
                }
            } else {
                return false;
            } // No decoder for port-addressed / language-table data.
            pos += len;
        }
    }
    if (alphabet == 2) {
        if ((bytes - header) % 2) {
            return false;
        }
        d.units.assign(reinterpret_cast<const char*>(b.data() + i + header), bytes - header);
    } else {
        size_t skip = (header * 8 + 6) / 7;
        if (skip > length) {
            return false;
        }
        d.units = septets(b.data() + i, skip, length - skip);
    }
    out = std::move(d);
    return true;
}
}
