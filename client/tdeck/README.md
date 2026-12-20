# Communicator for LILYGO T-Deck MAX

This PlatformIO project targets the ESP32-S3 T-Deck MAX with the 240 × 320 GDEQ031T10 e-paper panel, TCA8418 keyboard and CST66xx touch controller. The phone functions use the A7682E modem. Check the board and modem markings before flashing. The original color-LCD T-Deck and A7670G modem variants need different drivers.

## Set up the device

1. For a new installation, install the supplied backend normally. For an existing installation, deploy `core/render.php`, `core/views.php`, `apps/sms.app.json` and `apps/sms.app.php`. Sign in as an administrator and choose **Settings → Run housekeeping**. This creates a private SMS room for each user. The device learns its room ID from authenticated page responses.
2. Copy the contents of `sd/` to the root of a FAT32 card, including `ba67-font.bin`. On an existing card, the old `font.bin` can be removed. Place the endpoint's root certificate at `/ca.pem` as described below.
3. Edit `/device.ini` to set the final HTTPS endpoint, username, password and optional Wi-Fi credentials. Set `cellular__bool=1` to allow carrier data, calls and SMS. The modem uses its operator APN table or existing profile. Set `apn` in the network section if your carrier provides a specific APN, then restart. On an existing configuration, add `apn=` if you need the override. The old numeric SMS-room setting is ignored. The card contains credentials and should be kept private.
4. Insert the card. Open **client/tdeck** as the PlatformIO project, connect the board over USB and run the following commands there.

```sh
pio run -e tdeck-max
pio run -e tdeck-max -t upload
```

The device starts at its local menu while Wi-Fi and network time initialize. It opens the server automatically if provisioned and left idle. Select **Web Rooms** to connect manually or retry. A successful login stores a bearer in NVS for this endpoint and username. The firmware verifies the server certificate and declines redirects. The firmware prefers Wi-Fi and uses a registered A7682E packet-data connection when Wi-Fi is down. A Wi-Fi connection failure before the HTTP request is sent also triggers a cellular attempt. Wi-Fi becomes eligible again after 45 seconds. The client never automatically resends an ordinary POST whose delivery is uncertain. Login, pages, polling, sync and SMS uploads all use the same selection logic.

Cellular HTTPS uses a modem TCP socket with certificate-chain and hostname verification on the ESP32. A cellular-only cold boot gets UTC from the network clock reported by the modem. Packet transfers wait for the command UART to become idle. Calls have priority between transfers. Incoming SMS notifications are retained, and a ring interrupts the transfer at a modem-command boundary.

The inactivity timer switches off the frontlight. A keypress wakes it. Touch works while the frontlight is on. After 30 seconds without keyboard or touch input, the ESP32 reduces its CPU clock from 240 to 80 MHz when the modem is idle and there is no call, music or HTTP request. Input restores the active clock, and HTTP transfers use the active clock even when started by a background poll. This applies in all three modes. Enable **Always 80 MHz** in Device settings to keep that clock speed even during input, audio, and HTTP. The default is off.

### Obtain the root CA certificate

On a computer and network you trust, from this project directory, use Python 3.13 or newer. Substitute your actual endpoint.

```sh
python tools/export_root_ca.py https://your-host.example/communicator/public/index.php
```

The helper verifies the hostname and chain against the computer's trusted CAs, exports its trust anchor as `ca.pem` in the current directory and prints its SHA-256 fingerprint. It refuses to overwrite an existing file. Copy the result to the card root. If your organization runs a private CA, obtain its root from the administrator and add `--trust company-root.pem` to the command. Use the same DNS name on the device as in the certificate. If the certificate chain changes to a different root, repeat the export.

For an existing card, keep your settings and BA67 font. **Open server** reloads the certificate from the card on each manual retry. You can enter the HTTPS directory or the full index.php URL. A missing file, an invalid PEM, an invalid endpoint, and a certificate verification failure have separate messages.

You can also export the root at the top of your browser's verified certification path as Base-64 X.509 / PEM. Confirm the fingerprint with the issuing CA if needed. The last certificate printed by `openssl s_client -showcerts` may be an intermediate because servers frequently omit the root. [Python verified-chain API](https://docs.python.org/3.13/library/ssl.html#ssl.SSLSocket.get_verified_chain) · [OpenSSL s_client](https://docs.openssl.org/3.5/man1/openssl-s_client/)

## Controls

### System Wide
| Gesture | Result |
| --- | --- |
| Q | Home to the main menu |
| ⎇ ↲ | Toggle keyboard and touch lock |
| Left / middle / right capacitive key | Favorite the web page / Home / SMS |
| Touch screen | When screen is lit: Fully update the display |

### Navigation Mode
| Gesture | Result |
| --- | --- |
| Highlighted letter | Activate the visible field or action |
| SPC  | Next  page, wrapping at end |
| 🗚 + SPC | Previous page, wrapping at end |
| ↲ / N in a dialog | Confirm / decline. For a received SMS, the displayed choices are Save / Delete. |


### Text Editor
| ⎈ ⇦ | Cancel the editor or dialog, leave a web page for the device menu, or move up a directory |
| ⎈ ↲ / right touch key | Commit an edit |
| ⎈ W/A/S/D | Move the editor cursor |
| 🗚 ⇦       | Insert a spacee |
| 🗚 ↲       | Insert a line above |
| ⎇ ⎈       | Pick a special character |

The screen has 8-pixel top and bottom margins. Each BA67 glyph is drawn at 8 × 16 pixels, giving 30 columns and 19 rows. One row below the status bar is reserved for messages. The footer shows Space scroll only on pages that extend beyond the viewport. The status shows local time, Wi-Fi and cellular signal levels, battery percentage and charging, lock and modifier state. The buffer holds up to 768 rows and marks layout truncation. Missing glyphs use a question mark. The supplied BA67 file contains eight bitmap bytes per code point (one byte per row, most significant pixel first). Its 1,040,376 bytes cover offsets for U+0000 through U+1FBFE. The first 256 glyphs are compiled into the firmware. Extended glyphs are read at byte offset `codepoint * 8` and cached; out-of-range points use the built-in question mark. Blank entries in the supplied font remain blank.

Device settings include a POSIX timezone rule. The default uses Berlin winter and summer time. Set it to `UTC0` for UTC.

Date fields open a keyboard picker. W selects the year, E the month, R the day, T today and N tomorrow. Time fields use W for hours, E for minutes and T for the current local time. All editors use ⎈↲ to save and ⎈⇦ to cancel the current level. In text and numeric fields, ⇦ deletes a character. C clears an optional date or time from the main picker.

## Local apps

- **Settings** edits typed INI fields, ranges, and optional translations from a matching `.ini.tra` file. Enable **Show Passwords** to see characters while typing. The saved settings form still masks password fields. Select `de` for the German keyboard and available German labels. Device toggles control Wi-Fi, BLE initialization, modem operation, peripheral power rails, call microphone, sound and front-light timeout. The LoRa, GPS and gyroscope switches control power. They do not provide a mesh transport, positioning app or motion app.
- **Documents** opens in `/documents`. Choose `..` to open the parent folder. During playback the highlight follows the next track in the displayed folder. Space and Shift + Space move the highlight through files and folders. Enter opens the item, N creates, E edits, and Del requests deletion. The browser lists up to 512 entries per directory, sorted by ASCII filename. Names support letters, digits, dot, dash and underscore. Opening an INI uses the settings form. Opening a text file uses a paged UTF-8 reader that persists its byte position per file. In the reader, press Del to return to the folder with the same file highlighted. Sym + Del also returns to Files. Q opens the device home screen. The editor supports up to 1,048,576 Unicode characters with sufficient contiguous PSRAM.
- **USB drive** shares the entire SD card, including settings and credentials, as a writable USB flash drive. From the device menu select **USB drive** and press Enter to confirm. The MAX restarts into storage mode and pauses normal apps, calls and networking. Connect the USB-C data cable, copy files and use the computer’s Eject or Safely Remove command. When the MAX shows **SD card ejected**, press Enter to restart Communicator and reload the card. If the computer has finished ejecting but the MAX still shows the sharing screen, unplug USB and press the hardware Reset button. Keep the existing FAT32 format.
- **Modes** saves the active mode across restarts. Normal uses the device settings. Bedtime turns off Wi-Fi, cellular, Bluetooth, LoRa and GNSS. Do not disturb silences the call speaker, defers SMS prompts and forwarding, and pauses automatic Communicator requests. You can still open the server manually. The keyboard LED flashes for a newly received SMS or newly discovered unread server message.
- **Music** opens WAV or MP3 files and advances through subsequent audio files in the selected directory. Sym + Del stops playback. Incoming calls interrupt playback.
- **Multipart SMS reception** uses the segment number and 8-bit or 16-bit concatenation reference supplied by the sender. The device saves each part on the SD card under `/sms-parts` before releasing its modem slot. Once all parts arrive, the device shows one Save / Delete prompt. Keep the same card installed across reboots. Completed receipts remain on the card to recognize repeated deliveries. Binary SMS and unsupported headers stay in modem storage.
- **BASIC** opens a fresh interpreter at `READY.`. In Documents, ↲ on a `.bas` file loads it at the prompt. E opens its source in the text editor. Relative BASIC filenames start in `/documents`, and a leading slash starts at the SD root. Type a command and press ↲ or ⎈↲. To start a numbered line, press Space at an empty direct prompt. It inserts ten more than the highest stored line number, or 10 for an empty program. Type `RUN` to execute your program. Q interrupts a running program and preserves its listing. At an input prompt Q types a letter. ⎈⇦ cancels a program's INPUT or exits BASIC from direct mode. Use `SAVE "name.bas"` before leaving and `LOAD "name.bas"` to reopen a program in the SD card's `/documents` directory.
- **Device settings → Download contacts** refreshes `/contacts.tsv` from the saved server account. Deploy the updated `public/index.php` first. The download includes only names and phone numbers, up to 512 KiB. Calls and SMS use these names offline. Select the number field to see or edit the actual number.
- **Missed calls** are stored locally under `/incomming`. Press ↲ to open Phone with the caller selected or N to dismiss the entry. Manually declined calls are skipped.
- **Phone** places calls, accepts or declines incoming calls, and sends SMS. Confirmed web links can also dial or open the SMS composer. Incoming SMS is saved under `/incomming`, matching the directory spelling in the design. Save queues a copy with control characters replaced by spaces. The queue binds each saved SMS to the endpoint and account, so it can be saved before the first login. When connected, the device sends it to the private SMS room announced by that account. The server independently checks the room owner and app. Previously queued messages addressed to a different numeric room require confirmation before migration. Delete discards the local message. Both Save and Delete open the SMS composer with the sender filled in. The composer returns home when the modem confirms the last message part. A send failure leaves the draft available. After an interrupted upload, a stable receipt ID lets the updated server acknowledge a retry without creating another message. The device removes the queued copy only after receiving its matching receipt. Until the server announces an SMS room, saved messages remain queued.

The original backend's terminal records are accepted. With `native_layout=grid1`, the included renderer also emits group, list and plain table records. Web navigation posts the form's visible and hidden values and the selected encoded route. Anonymous idle checks send only user ID and revision to the sibling `poll.php`. An indicated change triggers an authenticated sync. HTTP work runs in a separate task, with one request in flight.

## Verify

From this project directory, on a host with PHP CLI and a C++17 compiler:

```sh
php tests/render_fixture.php > /tmp/communicator-page.bin
c++ -std=c++17 -Wall -Wextra -Werror tests/terminal_test.cpp src/terminal.cpp -o /tmp/communicator-terminal
/tmp/communicator-terminal /tmp/communicator-page.bin
php tests/receipt_test.php
c++ -std=c++17 -Wall -Wextra -Werror tests/basic_app_test.cpp src/basic.cpp src/basic_impl.cpp src/terminal.cpp -o /tmp/communicator-basic
/tmp/communicator-basic
c++ -std=c++17 -Wall -Wextra -Werror tests/packet_test.cpp -o /tmp/communicator-packet
/tmp/communicator-packet
```

These checks cover PHP-to-C++ rendering, malformed framing and UTF-8, wrapping, visible shortcuts, full form values, scrolling limits, keyboard layers, editor commands and SMS receipt replay. The receipt test uses an in-memory backing store. Hardware verification still requires a MAX, a provisioned card and a reachable installation. On the board, open a room, submit a Unicode message, reboot and reopen the session. For modem verification, disable Wi-Fi, cold boot, open a page over cellular, save an incoming SMS and check that it appears once in your SMS room. Restore Wi-Fi and confirm that the next page opens. The packet test uses a scripted modem and covers binary reads and writes, unsolicited notifications and transport selection.

## Source attribution

- `src/phone` and `src/adapter` contain the selected MIT-licensed drivers from Paul Wilke's Phone OS, revision `f7873893a93d2457f873e10d18838cca13bdb676`. The modem scheduler includes an added microphone mute command. The generated operator APN table includes its Android Open Source Project notice. See `licenses/`. [Phone OS](https://github.com/paulwilke/Phone-OS)
- `lib/codec` contains the ES8311 portion of the LILYGO codec implementation, revision `64a94511ce8180d8b9fe9a755d48f5b24d874fa9`. Source headers and accompanying licenses identify the original authors. [LILYGO T-Deck MAX](https://github.com/Xinyuan-LilyGO/T-Deck-MAX)
- The fixed and SD glyphs come from the supplied `ba67-font.bin`. PlatformIO fetches ArduinoJson and ESP8266Audio at the versions pinned in `platformio.ini`.



TODO:
-first display row is not visible - leave it blank
-font is too small. Scale the font to be 8x16 pixels (double height)
-modal dialog (or call or sms)
  -don't use 'Y' for accept/confirm. Use Enter to confirm, 'N' to neglect
  -draw a group box around the message
-screen timout must reset when a key gets pressed
-I like the status bar idea. Keep the line below the status bar always
 free for status messages. Clear it on success (don't write "OK" messages)
-Settings work and save just fine
-Add an optino to show passwords when typing
-Internet connects, time gets set. I'm stuck in "Check endpoint and /ca.pem"
-Documents
  -start at the root directory instead of /documents
  -I can't select the documents folder (space does not advance the selection?)
  -documents show files as actions (with navigation letters). Just show as list items
  -terminal logs "remove(): /documents/test.txt.bak does not exists or is directory" the edited file is /test.txt. I think the `documents` folder is not taken care of properly.
-Print the "Space scroll" message only, if there is content to scroll.
-the bottom line "Sym+Del device" does not make sense to me. The Q shortcut always returns to home
-does the device sleep when no interaction is done?
-flash the LED when a new message is present

New app, please: ### Modes
- Normal (as in settings)
- Bedtime mode (disable all networks)
- Do not disturb (mute call and SMS. Don't poll communicator)



## Power, light and alerts

**Modes → Power off** disconnects the battery through the MAX charger after confirmation. Unplug USB power first. Reconnect USB to leave ship mode. The previous network mode is retained. The e-paper image can remain visible after power is removed.

Settings are added to existing cards in memory on startup and written when you save Settings.

| Setting | Range | Default |
| --- | --- | --- |
| Poll seconds | 0–86400 seconds | 15 |
| Backlight seconds (display frontlight) | 0–600 seconds | 15 |
| Keyboard seconds | 0–600 seconds | 10 |
| Frontlight percent / Keyboard percent | 0–100% each | 31% |

In Normal mode, entering the device home screen requests a poll as soon as the network and session are ready. Zero disables timed polls.

The client can queue up to four pending network actions during a transfer. Returning home cancels queued actions. Saving settings during a transfer waits until the network is idle while the settings form stays open.

Keyboard activity and touches on the lit screen restart both light timers. Locking turns both lights off immediately and hides the clock. Unlocking restores the current time. Zero disables the corresponding activity light. New messages flash the keyboard LED while unlocked. Changed frames use partial refreshes. Tap the lit screen to force one full refresh and clear ghosting. The three capacitive buttons keep their shortcuts.

After 30 seconds idle, or immediately on lock, the driver requests registered sleep on an idle cellular modem. Calls and SMS can signal the ESP32 through the modem ring pin. Cellular transfers wake the modem before borrowing its serial port.

While locked, the ESP32 enters light sleep once the modem is asleep or off. Keyboard and modem interrupts wake it immediately. A timer wakes it at most five seconds later for housekeeping, or earlier for a scheduled poll. Active calls, audio, registration, and transfers keep the processor awake. Wi-Fi and Bluetooth pause during light sleep. When a poll is due the client gives configured Wi-Fi up to ten seconds to reconnect, then uses available cellular data. Unlocking restores the configured radios.

Keep the supplied `ringtone.wav` and `notification.wav` at the SD root. The ringtone repeats while an incoming call is ringing. Answering restores modem audio. A newly stored SMS or newly discovered unread server message plays the notification sound. Mute and Do not disturb silence both sounds. An interrupted music track restarts from the beginning after the alert.

Press Alt, then Enter, to lock or unlock input, including while Sym is latched. Press Alt, then Sym, for the editor character picker.

Files remembers the last opened file and its folder until the device restarts.

**Info** on the device home screen shows battery charge, free internal RAM, PSRAM and SD space, Wi-Fi and cellular reception, and device and network status. Next event counts down to the earliest pending event from the last authenticated sync. Deploy the updated `public/index.php` to supply this field. Readings update about every five seconds while Info is visible. Wi-Fi strength uses a relative scale from −100 to −50 dBm. Cellular strength uses the modem's most recent CSQ reading (0–31).

**Lock screen.** Place UTF-8 text files at the SD root. Below 30% charge the device uses `/lock-battery.txt`. Otherwise it uses `/lock-bell.txt` for unread Communicator messages or an SMS received while locked. The bell remains visible in the upper-left cell even on the battery screen. The default and fallback is `/lock.txt`, followed by “Keyboard locked” if that file is unavailable. The device reads the visible page when locking or changing artwork. Incoming calls can temporarily replace it. Alt + Enter unlocks the keyboard.
