# The T-Deck OS
For the T-Deck, I target a text-only output of 30x40 characters, Unicode.

The text to be rendered comes from a webserver or an internal script,
in the file format specified below.

The text of a page is rendered to an UTF-32 buffer. The high bit of each cell
indicates, the character must be printed inverse.
The screen buffer has the width of the viewport but may exceed its height.
Only vertical scrolling is supported.
The screen will display only a viewport of it, when the text overflows.
This should allow fast refreshes. Texts exceeding the buffer size simply
get truncated with an error message.

Drawing the character pixels uses 256 in-rom character bytes and
256 characters mapped to code points, loaded on demand.
Whenever a new character is missing, it's added to the next
table index, wrapping around.

## Server Command language
The interface language is described in concept.md `Native Terminal Protocol`.

Internally prepare the final screen output in UTF-32 format in memory
and scroll a viewport portion of it to the screen. Each code point renders
to exactly one character cell.
When encountering an input field, remember the start position and length
in the UTF-32 screen buffer.
Limit the processed data per line and total number of lines to avoid
out-of-memory issues.

Add an inverse navigation characters on the screen.

Store the input like:
- key character for the input
- variable name
- variable value
- start index in UTF-32 buffer
- width in that buffer
- (optionally) height in that buffer for text area input

### Interaction

#### Keyboard
When pressing one of the inverse character keys, the input can be made
in a popup dialog.
Scroll this input nicely into view.
Store the variable values and print the new input values in the screen space
that was initially reserved for that input. Truncate longer texts on the
screen.

The order of the inverse navigation character is sorted for simpler navigation:
`Q P A WS OL EDX IKM RFC UJN TGV BH YZ 123 456 789 0` (spaces were only
added for better readability)

When scrolling, the characters begin again. Only visible inputs are assigned.

In all examples below, the character `⛾` is a placeholder for the inverse
navigation character.

The general keyboard navigation for apps is:
- Pressing the space key, scrolls down (next page or item)
- Pressing Shift+Space scrolls up (previous page or item)
- Scrolling below the bottom scrolls all the way back up to the top
- Alt+Enter toggles the device input lock (keyboard and touch)
- The `Q` key is used to go back to the home screen unless in text-edit mode
- `Sym+DEL` sends the ESC character 0x1B
- `Sym+WASD` send the ASCII codes W:0x17 A:0x01 S:0x13 D:0x04 which
  represent cursor movement


#### Touchscreen
Touching the area of an input field opens the popup dialog editor.

Touching the border sides of the screen scrolls up and down.

The bottom area shows 3 symbols: heart, message, send. These are used to
- toggle the favorite state of the currently displayed page
- go to the home screen
- Start the SMS app


### Screen Design
Various symbols used in the native client:
- ⛾   Placeholder for a negative navigation character (here: Q for home)
- 🏠   Home symbol
- ♪   Ringtone/Sounds
- 📶   WIFI
- 🔋   Battery. Charging indicator character is 
- 🔌   Battery charging
- 📱   Cellular reception
- 🔒🔓  Input is locked (or not)
- 🗚   Shift key is toggled
- ⎇   Alt key is toggled
- ⎈   Sym key is toggled
- 🎙   Alt key is toggled
- ↲   Enter key
- ⇦   Back key
- SPC Space bar
- ▁▂▃▄▅▆▇█  percentage characters (one character per indicator)

💡 📅 📞 📫 🔋 🔧 🔙 🗘 🗚 🗩 🗲 🔔



#### Status Bar

Example:
```
⛾🏠     📱☑▅ ♪☒▇ 📶☑▃ 🔋🔌▆     🗚⎇⎈
▀▀▀▀▀▀▀▀▀▀▀▀12:05▀▀▀▀▀▀▀▀▀▀▀▀▀
```

#### UI Elements

All UI elements are presented in a list. There's no nesting like group in
a group etc. A new group ends the currently open group, if there is one.

Each text range is wrapped in it's parent container, where each
container is just a bit flag to indicate the text is within:
- group
- list
- table


##### Text
All text is wrapped at space characters. Text wraps within the parent
container's width. Texts longer than the provided width are hard-wrapped.

##### Group Box
- Always full screen width
- Height as required
- Title bar all uppercase
- Title bar is one line. Truncate longer texts
- Contents is multiline
```
╒■GROUP BOX■■■■■■■■■■■■■■■■■■╕
│Group box contents          │
└────────────────────────────┘
```
##### Horizontal rule
`━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━`

##### List Item
Start with bullet `•`. All following text wraps to the
column right of the bullet.


##### Table Cells
Table cells are printed per-line. The number of cells per line are assumed
to be equal for one table.
The cell widths are equally distributed within the parent container's width.
Longer texts are truncated. One screen line per row.
Only plain text is allowed within a table cell.
Tables use these Unicode characters for their boundary:
```
╭─┬─╮
│ │ │
├─┼─┤
│ │ │
╰─┴─╯
```

##### Input Fields
All input fields are rendered with a shaded background.
At least one shading character must be shown at the start and end.
The navigation character is printed before each input field.
Input fields use the full width of the parent container.

Truncation affects only the displayed value, never the stored variable value!

Example: `⛾▒2026-12-06▒▒▒▒▒▒`

##### Checkboxes
Checkbox characters are `☑☒`. Example `⛾☑ Mute`.

##### Buttons
Buttons render `▐⛾Add Event▌`.
They only occupy the required width.
Excessive text gets truncated.

A button simply triggers an URL. It's important to store whether a page was
rendered from the web or from the native device. Links that perform on-device
actions always require a confirmation dialog.

Button and Checkbox items are placed side-by-side. Do not line-wrap within
an input element. Buttons always call an URL. Present a message box before
doing the submit.

##### Text Area
The text area input is a simple fixed size input area. The input is treated as
a single string. Internally, a buffer remembers where a new screen line starts.

Trim texts longer than 1024*1024 characters (4 MB RAM).

- The area covers almost all of the screen (minus the status bar an a header)
- Text hard wraps
- Keyboard input overwrite characters
- `DEL` key moves all characters right of the cursor one character to the left
- `DEL` on an empty line will remove the line
- `Shift+DEL` will move all characters right of the cursor to the right and
  insert a space character. Longer text will be cut off to fit the window
- `Shift+Enter` will insert a new line above the currently edited line
- `Sym+Enter` key or the `Send` touch button will submit the input
- `Sym+Del` will send ESC and thus exit the input without changes
- Touchscreen can set the cursor position
- For single-line text input, use the same input but refuse vertical movement

Example editor structure:
```C++
    std::u32string document;
    std::vector<size_t> lineStarts;
    size_t cursor = 0;
```

### Example Screen

Here's the basic idea of how the screen layout might look. The title bar
is static.

Instead of the ⛾, the real device shows inverted navigation characters.
```
⛾🏠       12:05 📱☑▅ ♪☒▇ 📶☑▃ 🔋🔌▆
▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀
⛾☆Add to favourites

╒■NEW APPOINTMENT■■■■■■■■■■■■╕
│Title: ⛾▒Meet Alice▒▒▒▒▒▒▒▒▒│
│Date: ⛾▒2026-12-06▒▒▒▒▒▒▒▒▒▒│
│Time: ⛾▒15:30▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒│
│[⛾Add Event]                │
└────────────────────────────┘

╒■APPOINTMENTS■■■■■■■■■■■■■■■╕
│⛾•2026-11-15 12:00          │
│  Call Mom                  │
│⛾•2026-12-06 13:00          │
│  End Work                  │
└────────────────────────────┘

╒■TEST CONVERSATION■■■■■■■■■■╕
│⛾•And again                 │
│⛾•Try again                 │
│⛾•Did work                  │
│⛾•Initial test              │
└────────────────────────────┘
```

## Native Events
Native events can be triggered with the `tel:`
or `sms:` protocol instead of `https:`.


### Phone calls
A phone call shows a modal dialog with two buttons: "Accept", "Deny".

### Local Messages
When an SMS (or later maybe a LoRa message) arrives, it's stored as a
file in the `incomming` directory with it's ID as the file name.

### Incomming Messages
All messages stored in the `incomming` directory are presented in a 
modal message box with the option "Save" or "Delete".

"Delete" will simply delete the local file.

The "Save" button will move the message to the `outgoing` directory.
This will replace all characters below 0x20 with a space character.

When there is internet access, messages from `outgoing` are being sent
to the Communicator web server in the corresponding room. On success, the
message gets removed from the local directory. Otherwise a retry will occour
later.

Example message file:
```INI
[message]
id=83f41c02
protocol=sms
sender=+491711234567
timestamp=1796059800

[body]
Hello, how are you?
```


## Native Apps

### Settings
Settings provide an UI for editing .ini files. File format is
```
[section_name_no_spaces]
variable_name_no_spaces__type=value of the variable
...
```
The file is UTF-8, no BOM, '\n' for line separation.
Values don't use any escaping, thus newline characters must not be stored.

Section names are snake-case. The user input will print group titles in
all uppercase, replacing underscores with spaces.

Variable names are snake-case. The user input will print them in all words
start with uppercase letters (e.g. auto_light_mode -> Auto Light Mode).

Double underscores indicate the input type:
- __date
- __time
- __bool
- __int
- __number

For numbers, the range can be specified, optionally:
`brightness_percent__int_1_100=50`

If a filename.ini.tra is present, this file contains the translation of the
variable and section texts.
```
[de]
section_name_no_spaces=sektionsname_ohne_leerzeichen
variable_name_no_spaces=variablenname_ohne_leerzeichen
[es]
...
```

The input type can be omitted for translations.

The default UI elements are used for displaying and editing.

#### Settings to Set
- Toggle Wifi
- Toggle Cellular
- Toggle Bluetooth
- Toggle LoRa
- Toggle GPS
- Toggle Gyroscope
- Backlight duration after an interaction
- Toggle Microphone
- Mute/Unmute
- Confirm before submit
- Communicator status polling interval [sec]


### Modes
- Normal (as in settings)
- Bedtime mode (disable all networks)
- Do not disturb (mute call and SMS. Don't poll communicator)


### File Browser
A very simple file browser. Starting directory is `documents` on the SD card.
- Space bar advances the selection by one file
- Shift-Space goes backwards
- Enter opens the file with the default app
- Backspace will delete after a confirmation message box
- `N` will create a new text file. A popup window asks for the filename
- `E` will edit text files using the text-area input

### Music Player
The player should be able to play WAV and MP3 files. When a playback finished,
the next file in in the filesystem should be played. Never leave the
`documents` folder, though.
Files are sorted in alphabetical order.

### Text Reader
A simple text file reader for large files.
All files considered UTF-8. The BOM is optional, but if it's present and
differs from UTF-8, refuse to open the file.

The text is simply rendered in a text area.

`ESC` key combination of the `Send` touch panel returns to the home screen.
The current byte offset is stored in a cache file, so next time the file
opens at the same viewing position.
Only read the visible part of the file into ram.

### USB drive
Shares the entire SD card, including settings and credentials, as a writable
USB flash drive.
The MAX restarts into storage mode and pauses normal apps, calls and
networking. Connect the USB-C data cable, copy files and use the
computer's Eject or Safely Remove command.
When the MAX shows **SD card ejected**, press Enter to restart
Communicator and reload the card. If the computer has finished ejecting
but the MAX still shows the sharing screen, unplug USB and press the
hardware Reset button. Keep the existing FAT32 format.

# Keyboard

The modifier keys toggle their state when pressed and reset after
any non-modifier keys are pressed.

## Matrix
The T-Deck Keyboard has keys:

```
+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+
|  Q  |  W  |  E  |  R  |  T  |  Y  |  U  |  I  |  O  | P   |
+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+
|  A  |  S  |  D  |  F  |  G  |  H  |  J  |  K  |  L  | DEL |
+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+
| ALT |  Z  |  X  |  C  |  V  |  B  |  N  |  M  |  $  | RET |
+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+
      | LSH | MIC |     SPACE       | SYM | RSH |
      +-----+-----+-----+-----+-----+-----+-----+
```
LSH - left SHIFT key
RSH - right SHIFT key
RET - Return/enter key
DEL - Delete key. Sends '\b' U+0008
SYM+DEL - Escape key. Sends '\e' U+001B

The combination ALT+SYM will open the special chars/emoji picker.


They report as these hex key indices:
```
+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+
| 0A  | 09  | 08  | 07  | 06  | 05  | 04  | 03  | 02  | 01  |
+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+
| 14  | 13  | 12  | 11  | 10  | 0F  | 0E  | 0D  | 0C  | 0B  |
+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+
| 1E  | 1D  | 1C  | 1B  | 1A  | 19  | 18  | 17  | 16  | 15  |
+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+
      | 23  | 22  |       21        | 20  | 1F  |
      +-----+-----+-----+-----+-----+-----+-----+
```

## Layout

The LSH and RSH shift keys act as the same key.
The ALT key provides different characters, that are printed on the
keyboard.
The SYM key is used to generate non-printable keys.
The MIC key is used in combination with other keys to generate
extended characters like Umlaut etc.

Some special keys are mapped to Unicode points outside the Unicode range:
```
constexpr uint32_t KEY_UP    = 0x110000;
constexpr uint32_t KEY_DOWN  = 0x110001;
constexpr uint32_t KEY_LEFT  = 0x110002;
constexpr uint32_t KEY_RIGHT = 0x110003;
constexpr uint32_t KEY_MUTE  = 0x110004;
constexpr uint32_t KEY_OK    = 0x110005;
etc.
```

### English
The layout for without modifier keys is:
```
+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+
|  q  |  w  |  e  |  r  |  t  |  y  |  u  |  i  |  o  | p   |
+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+
|  a  |  s  |  d  |  f  |  g  |  h  |  j  |  k  |  l  | DEL |
+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+
| ALT |  z  |  x  |  c  |  v  |  b  |  n  |  m  |  $  | RET |
+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+
      | LSH | MIC |     SPACE       | SYM | RSH |
      +-----+-----+-----+-----+-----+-----+-----+
```

With SHIFT:
```
+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+
|  Q  |  W  |  E  |  R  |  T  |  Y  |  U  |  I  |  O  | P   |
+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+
|  A  |  S  |  D  |  F  |  G  |  H  |  J  |  K  |  L  | DEL |
+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+
| ALT |  Z  |  X  |  C  |  V  |  B  |  N  |  M  |  $  | RET |
+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+
      | LSH | MIC |     SPACE       | SYM | RSH |
      +-----+-----+-----+-----+-----+-----+-----+
```

With SYM - non-printable characters are sent to the input box.
```
+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+
|     | UP  |     |     |     |     |     |     |     |     |
+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+
| LEFT| DOWN|RIGHT|     |     |     |     |     |     | ESC |
+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+
| ALT |     |     |     |     |     |     |     |     | OK  |
+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+
      | LSH | MIC |     SPACE       | SYM | RSH |
      +-----+-----+-----+-----+-----+-----+-----+
```

With ALT:
```
+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+
|  #  |  1  |  2  |  3  |  (  |  )  |  _  |  -  |  +  |  @  |
+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+
|  *  |  4  |  5  |  6  |  /  |  :  |  ;  |  '  |  "  | DEL |
+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+
| ALT |  7  |  8  |  9  |  ?  |  !  |  ,  |  .  | MUTE| LOCK|
+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+
      | LSH |  0  |     SPACE       | SYM | RSH |
      +-----+-----+-----+-----+-----+-----+-----+
```

With SHIFT+ALT:
```
+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+
|  °  |     |  ²  |  ³  |  [  |  ]  |     |  |  |  &  |  §  |
+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+
|  ^  |  ~  |     |     |  \  |  %  |  ✓  |  ´  |  `  |     |
+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+
| ALT |  <  |  >  |  =  |  {  |  }  |  ✗  |     |     |     |
+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+
      | LSH | MIC |     SPACE       | SYM | RSH |
      +-----+-----+-----+-----+-----+-----+-----+
```


### German

- Copy the English keyboard and...
- Swap Y and Z
- € instead of $

With MIC
```
+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+
|  @  |     |     |     |     |     |  ü  |     |  ö  |     |
+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+
|  ä  |  ß  |     |     |     |     |     |     |     |     |
+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+
| ALT |     |     |     |     |     |     |     |     | RET |
+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+
      | LSH | mic |     SPACE       | SYM | RSH |
      +-----+-----+-----+-----+-----+-----+-----+
```
With SHIFT+MIC
```
+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+
|     |     |     |     |     |     |  Ü  |     |  Ö  |     |
+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+
|  Ä  |  ß  |     |     |     |     |     |     |     | DEL |
+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+
| ALT |     |     |     |     |     |     |     |     | RET |
+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+
      | LSH | mic |     SPACE       | SYM | RSH |
      +-----+-----+-----+-----+-----+-----+-----+
```

# Code
## Interface
The code is designed to run cross platform for better debugging.
Interface calls are used for hardware specific callbacks.

``` C++
using CStr = const char*; // utf-8 format
using CallId = uint32_t;

// Rules:
// - CStr arguments are only valid until the function call returns
// - pathes are relative to root of SD card, ASCII only, no spaces,
//   forward slashes, all lowercase. Every file has a 3 char file extension.
// - before sending network data, all other communications must have
//   finished. Block until then.

class HardwareInterface {
public:
    ~HardwareInterface();
    struct Pos{
    uint16_t x,y;
    };
    struct Rect{
        Pos topLeft, bottomRight; // character positions (including)
        uint16_t width()const;
        uint16_t height()const;
    };
    struct DeviceInfo{
        struct ScreenInfo {
            Rect display;
            Rect touchArea;
        }screen;
        struct Io{
            bool hasTouchscreen;
            bool hasKeyboard;
            bool hasWifi;
            bool hasCellular;
            bool hasBluetooth;
            bool hasLoRa;
            bool hasGPS;
            bool hasGyroscope;
            bool hasBacklight;
            bool hasMicrophone;
            bool hasSpeaker;
        }io;
    };
    enum class Service : uint8_t {
        Wifi,
        Cellular,
        Bluetooth,
        LoRa,
        GPS,
        Gyroscope,
        Backlight,
        Microphone,
        Speaker
    };

    enum class MessageProtocol : uint8_t {
        SMS,
        MeshCore,
        Bluetooth
    };

    enum class ServiceState : uint8_t {
        Disabled,
        Disconnected,
        Connecting,
        Connected,
        Error
    };
    struct ConnectionId {
        std::string id, displayName;
    };


    // events
    virtual void onCharTyped(uint32_t unicodeCharacter);
    virtual void onKeyToggled(int shift, int alt, int sym, int mic);
    virtual void onScreenTapped(int column, int row); // character positions
    virtual void onCallIncomming(CStr number, CallId callData);
    virtual void onCallConnected(CStr number, CallId callData);
    virtual void onCallEnded(CStr number, CallId callData);
    virtual void onMessageIncoming( MessageProtocol protocol, CStr sender, const  rtualivstd::string& data);
    virtual void onGPSUpdated(double lat, double lon, double height);
    virtual // void onUpdatedGyroscope(uint16_t pitch, uint16_t yaw, uint16_t roual ll);
    virtual void onSoundStarted();
    virtual void onSoundStopped();
    virtual void onServiceStateChanged(Service technology, ServiceState state);
    virtual void onSignalStrengthChanged(Service technology, uint8_t percent);

    // query
    DeviceInfo getDeviceInfo() const;
    uint8_t    getBatteryLevel(); // [%]
    virtual std::string getTempDirectory();
    virtual std::string getRootDirectory(); // root on SD card/Documents on PC

    // actions
    virtual void doProcessEssentialEvents(); // even in long blocking operl ations, rtuaivallow to accept phone calls etc.
    virtual void doRefreshScreen();
    virtual void setBlockingTimeout(uint32_t milliseconds); // max. timeout for ntual ext rivcalls
    virtual void doPowerOff();
    virtual void doRestart();
    virtual void doToggleKey(int shift, int alt, int sym, int mic);
    virtual bool doAcceptCall(CallId callData);
    virtual bool doDialPhone(CStr number);
    virtual void doHangUpPhone(CallId callData);
    virtual void doVibrate(int durationMs);
    virtual void doPlaySound(CStr pathToWavOrMP3);
    virtual void doStopSound();
    virtual void doSetVolume(uint8_t percent);
    virtual void doEnable(Service service, bool enable);
    virtual bool doConnectToDevice(ConnectionId id);
    virtual bool doDisconnectFromDevice(ConnectionId id);
    virtual bool doSendMessage(MessageProtocol protocol, CStr receiver, const std::string& data);
    std::vector<ConnectionId> doFindBluetoothDevices();
    std::vector<ConnectionId> doFindWifiNetworks();
    // Because of FAT32: write to a temporary file and move after close
    class File{
    public:
        ~File() {if(handle) {fclose(handle); handle=nullptr;}}
        size_t position;
        bool open(CStr path, CStr mode="r");
        bool seek(int position=-1 /* -1 is end */);
        int tell();
        int length() {int p=tell(); seek(-1); int len=tell(); seek(p);return len;}
        int read(void* buffer, int count);
        std::string readFull();
        int write(const void* buffer, int count);
        void close();
    private:
        FILE* handle; // or whatever internally needed
    };
    struct FindFile{};
    virtual FindFile doDirectoryStartListing(CStr directoryPath);
    virtual CStr doDirectoryListNext(FindFile ff);

    struct WebResponse {
        int status;
        std::string body;
        std::string error;
    };
    using Fields = std::unordered_map<std::string, std::string>;
    virtual WebResponse doGetWeb(
        CStr url,
        const Fields& postData
    );

};

```


## Hardware
Most of the driver and backend work has already been implemented by 
[paulwilke](https://github.com/paulwilke/Phone-OS) and should be taken
into account to avoid pitfalls.

