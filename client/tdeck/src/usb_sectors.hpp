#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <climits>

namespace usbDrive {
constexpr uint32_t sectorBytes = 512;

// TinyUSB can split one SCSI request across buffers at arbitrary byte offsets.
template <class Read, class Write>
int32_t transfer(bool writing, uint32_t sectors, uint32_t lba, uint32_t offset,
                 uint8_t* data, uint32_t size, Read read, Write write) {
    uint64_t pos = uint64_t(lba) * sectorBytes + offset;
    if (size > INT32_MAX || pos + size > uint64_t(sectors) * sectorBytes) {
        return -1;
    }
    uint8_t scratch[sectorBytes];
    uint32_t done = 0;
    while (done < size) {
        uint32_t block = pos / sectorBytes;
        uint32_t first = pos % sectorBytes;
        uint32_t count = std::min(size - done, sectorBytes - first);
        if (count == sectorBytes) {
            if (!(writing ? write(block, data + done) : read(block, data + done))) {
                return -1;
            }
        } else {
            if (!read(block, scratch)) {
                return -1;
            }
            if (writing) {
                memcpy(scratch + first, data + done, count);
                if (!write(block, scratch)) {
                    return -1;
                }
            } else {
                memcpy(data + done, scratch + first, count);
            }
        }
        pos += count;
        done += count;
    }
    return done;
}
}
