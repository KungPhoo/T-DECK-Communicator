#pragma once
#include "usb_sectors.hpp"
#include "adapter/Esp32Spi.h"
#include <USB.h>
#include <USBMSC.h>
#include <sd_diskio.h>
#include <ff.h>
#include <diskio_impl.h>
#include <atomic>

namespace usbDrive {
// A dedicated boot keeps FAT, fonts, the SMS queues and network jobs off the card.
RTC_NOINIT_ATTR static uint32_t nextBoot;
constexpr uint32_t bootTag = 0x55445335;
static bool running = false, deviceReady = false;
static std::atomic<bool> ejected { false };
static uint8_t drive    = FF_DRV_NOT_USED;
static uint32_t sectors = 0;
inline USBMSC& device() {
    static USBMSC msc;
    return msc;
}
inline int32_t io(bool writing, uint32_t lba, uint32_t offset, uint8_t* buf, uint32_t bytes) {
    return transfer(writing, sectors, lba, offset, buf, bytes, [](uint32_t block, uint8_t* p) { return sd_read_raw(drive, p, block); }, [](uint32_t block, uint8_t* p) { return sd_write_raw(drive, p, block); });
}
inline bool begin() {
    drive = sdcard_init(48, &boardSpi(), 4000000);
    if (drive == FF_DRV_NOT_USED || disk_initialize(drive) != 0) {
        return false;
    }
    sectors   = sdcard_num_sectors(drive);
    auto& msc = device();
    msc.vendorID("LILYGO");
    msc.productID("T-Deck SD");
    msc.productRevision("1.0");
    msc.onRead([](uint32_t lba, uint32_t off, void* p, uint32_t n) { return io(false, lba, off, static_cast<uint8_t*>(p), n); });
    msc.onWrite([](uint32_t lba, uint32_t off, uint8_t* p, uint32_t n) { return io(true, lba, off, p, n); });
    msc.onStartStop([](uint8_t, bool start, bool eject) {
        if (!start && eject) {
            if (disk_ioctl(drive, CTRL_SYNC, nullptr) != RES_OK) {
                return false;
            }
            device().mediaPresent(false);
            ejected.store(true);
        }
        return true;
    });
    if (!msc.begin(sectors, sectorBytes)) {
        return false;
    }
    msc.mediaPresent(true);
    USB.productName("T-Deck SD Drive");
    deviceReady = USB.begin();
    return deviceReady;
}
}
