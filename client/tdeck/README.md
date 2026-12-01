# Communicator for LILYGO T-Deck MAX

This PlatformIO project targets the ESP32-S3 T-Deck MAX with the 240 × 320 GDEQ031T10 e-paper panel, TCA8418 keyboard and CST66xx touch controller. The phone functions use the A7682E modem. Check the board and modem markings before flashing. The original color-LCD T-Deck and A7670G modem variants need different drivers.

## Set up the device

1. Install the supplied Communicator backend, or use your existing installation. For an existing installation, update `core/render.php` and `core/views.php` to enable structured layout, phone links and retry-safe SMS forwarding. Existing data needs no schema migration.
2. Copy the **contents** of `sd/` to the root of a FAT32 microSD card. Place the PEM-encoded root CA certificate for your endpoint at `/ca.pem`. Use the final HTTPS URL, including its path to `index.php`.
3. Edit `/device.ini` on the card. Set the endpoint, Wi-Fi SSID, Wi-Fi password, Communicator username and password. Set `cellular__bool=1` for the modem. For forwarding, set `sms_room__int_0_2147483647` to an ordinary writable room's numeric ID. Leave it at zero to keep SMS on the device. Protect the card as it contains the provisioned credentials.
4. Insert the card. Open **client/tdeck** as the PlatformIO project, connect the board over USB and run the following commands there.

```sh
pio run -e tdeck-max
pio run -e tdeck-max -t upload
```

Connect a battery for cellular operation. The device starts at its local menu while Wi-Fi and network time initialize. It opens the server automatically if provisioned and left idle. Select **Open server** to connect manually or retry. A successful login stores a bearer in NVS for this endpoint and username. The firmware verifies the server certificate and declines redirects. HTTPS uses Wi-Fi. Cellular handles calls and SMS.

## Controls

| Gesture | Result |
| --- | --- |
| Highlighted letter, digit or touch | Activate the visible field or action |
| Space / Shift + Space | Next / previous page, wrapping at either end |
| Q | Home for the current context |
| Sym + Del | Cancel the editor or dialog, leave a web page for the device menu, or move up a directory |
| Alt + Enter | Toggle keyboard and touch lock |
| Sym + W/A/S/D | Move the editor cursor |
| Sym + Enter / right touch key | Commit an edit |
| Shift + Del / Shift + Enter | Insert a space / a line above |
| Alt + Sym | Pick a special character while editing |
| Left / middle / right capacitive key | Favorite the web page / Home / SMS |
| Screen edges | Page backward or forward |

The 30 × 40 grid reserves two rows at the top and one at the bottom. The status shows UTC, Wi-Fi and cellular signal levels, battery percentage and charging, lock and modifier state. The buffer holds up to 768 rows and marks layout truncation. Missing glyphs use a question mark. The included SD font stores sorted 12-byte records: a little-endian 32-bit code point followed by eight bitmap rows, most significant pixel first. The device has 256 fixed glyphs and caches 256 extended glyphs.

## Local apps

- **Settings** edits typed INI fields, ranges, and optional translations from a matching `.ini.tra` file. Select `de` for the German keyboard and available German labels. Device toggles control Wi-Fi, BLE initialization, modem operation, peripheral power rails, call microphone, sound and front-light timeout. The LoRa, GPS and gyroscope switches control power. They do not provide a mesh transport, positioning app or motion app.
- **Documents** starts at `/documents`. Space selects a file, Enter opens it, N creates, E edits, and Del requests deletion. The browser lists up to 512 entries per directory, sorted by ASCII filename. Names support letters, digits, dot, dash and underscore. Opening an INI uses the settings form. Opening a text file uses a paged UTF-8 reader that persists its byte position per file. The editor supports up to 1,048,576 Unicode characters with sufficient contiguous PSRAM.
- **Music** opens WAV or MP3 files and advances through subsequent audio files in the selected directory. Sym + Del stops playback. Incoming calls interrupt playback.
- **Phone** places calls, accepts or declines incoming calls, and sends SMS. Confirmed web links can also dial or open the SMS composer. Incoming SMS is saved under `/incomming`, matching the directory spelling in the design. Save queues a copy with control characters replaced by spaces. The queue binds the endpoint, account and room selected when saving. Delete discards the local message. After an interrupted upload, a stable receipt ID lets the updated server acknowledge a retry without creating another message. The device removes the queued copy only after receiving its matching receipt. A server without receipt support can still serve ordinary pages.

The original backend's terminal records are accepted. With `native_layout=grid1`, the included renderer also emits group, list and plain table records. Web navigation posts the form's visible and hidden values and the selected encoded route. Anonymous idle checks send only user ID and revision to the sibling `poll.php`. An indicated change triggers an authenticated sync. HTTP work runs in a separate task, with one request in flight.

## Verify

From this project directory, on a host with PHP CLI and a C++17 compiler:

```sh
php tests/render_fixture.php > /tmp/communicator-page.bin
c++ -std=c++17 -Wall -Wextra -Werror tests/terminal_test.cpp src/terminal.cpp -o /tmp/communicator-terminal
/tmp/communicator-terminal /tmp/communicator-page.bin
php tests/receipt_test.php
```

These checks cover PHP-to-C++ rendering, malformed framing and UTF-8, wrapping, visible shortcuts, full form values, scrolling limits, keyboard layers, editor commands and SMS receipt replay. The receipt test uses an in-memory backing store. Hardware verification still requires a MAX, a provisioned card and a reachable installation. On the board, open a room, submit a Unicode message, reboot and reopen the session. For modem verification, make a call and save an incoming SMS with Wi-Fi off, then reconnect and check the target room.

## Source attribution

- `src/phone` and `src/adapter` contain the selected MIT-licensed drivers from Paul Wilke's Phone OS, revision `f7873893a93d2457f873e10d18838cca13bdb676`. The modem scheduler includes an added microphone mute command. The generated operator APN table includes its Android Open Source Project notice. See `licenses/`. [Phone OS](https://github.com/paulwilke/Phone-OS)
- `lib/codec` contains the ES8311 portion of the LILYGO codec implementation, revision `64a94511ce8180d8b9fe9a755d48f5b24d874fa9`. Source headers and accompanying licenses identify the original authors. [LILYGO T-Deck MAX](https://github.com/Xinyuan-LilyGO/T-Deck-MAX)
- The font bitmaps derive from Daniel Hepper's public-domain font8x8 collection and DejaVu Sans Mono. Notices are in `licenses/`. PlatformIO fetches ArduinoJson and ESP8266Audio at the versions pinned in `platformio.ini`.
