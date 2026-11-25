
# The T-Deck OS
For the T-Deck, I target a text-only output of 30x40 characters, Unicode.

The text to be rendered comes from a webserver or an internal script,
in the file format specified below.

The text of a page is rendered to an UTF-32 buffer. The screen will display
only a viewport of it, when the text overflows. This should allow fast
refreshes. Texts exceeding the buffer simply get truncated.

Drawing the character pixels uses 256 in-rom character bytes and
256 characters mapped to code points, loaded on demand.
Whenever a new character is missing, it's added to the next
table index, wrapping around.


## Server Command language
The output text is sent in a pre-formatted way. The server must know the
screen resolution for this.

All indices and lengths in the commands refer to UTF-32 codepoints.

The first character indicates the type of the following parameters.
All parameters are separated by the tab character. Individual commands are
separated by the newline character.

### Parameters

| Command | Parameters | Description |
| --- | --- | --- |
| L | start_index length url | A simple link URL |
| i | start_index length variable_name default_value | A single line text input |
| I | start_index length variable_name default_value | A multiline text input |
| d | start_index length variable_name default_value | Date input |
| t | start_index length variable_name default_value | Time input |
| h | variable_name value | Hidden input |
| T | text | The final page source in UTF-8 format. This is the last command |

### Interaction
Each user input field will print an inverse character at the start of the
input field of the text view, starting with 'A'. The server will leave
a space character at this place.

When the user presses any of these keys, the input field scrolls into view,
a popup appears, where the actual input happens.

### Example Screen

Here's the basic idea of how the screen layout might look. The title bar
is static.

Instead of the [] braces, the real device shows inverted letters.
```
▒▒▒▒▒▒▒▒▒▒12:05▒Bat90%▒▒▒▒▒▒▒▒
▒▒▒▒▒▒▒▒▒▒▒▒▒▒[A]Home▒[B]Back▒
CALENDAR
╔════════════════════════════╗
║ New Appointment            ║
╟────────────────────────────╢
║ Title: [C]Meet Alice       ║
║ Date: [D]2026-12-06        ║
║ Time: [E]15:30             ║
║ [F]Add event               ║
╚════════════════════════════╝
╔════════════════════════════╗
║ Appointments               ║
╟────────────────────────────╢
║[G] 2026-11-15 12:00        ║
║Call Mom                    ║
╟────────────────────────────╢
║[H] 2026-12-06 13:00        ║
║End work                    ║
╚════════════════════════════╝
```

## Native Events
Native events can be triggered with the `tel:`
or `sms:` protocol instead of `https:`.


### Phone calls
An incoming phone call will generate a new screen
with an accept and decline button.

### SMS messages
TODO

