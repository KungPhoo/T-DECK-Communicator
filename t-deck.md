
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
The interface language is described in concept.md `Native Terminal Protocol`.

Internally prepare the final screen output in UTF-32 format in memory
and scroll a viewport portion of it tot he screen.
When encountering an input field, remember the start position and length
in the UTF-32 screen buffer.

Add an inverse character on the screen. A, B, C, ...

Store the input like:
- key character for the input
- variable name
- variable value
- start index in UTF-32 buffer
- width in that buffer
- (optionally) height in that buffer for text area input

### Interaction
When pressing one of the inverse character keys, the input can be made
in a popup dialog.
Scroll this input nicely into view.
Store the variable values and print the new input values in the screen space
that was initially reserved for that input. Truncate longer texts on the
screen.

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
SMS needs an app installed, that 

