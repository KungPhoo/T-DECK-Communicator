# Communicator

Communicator is a text-only, message-oriented application platform.
Applications are virtual users that communicate through messages
containing text, input controls and executable actions.

It's implemented as a self-hosted, independent PHP-based
application platform for low-spec client devices.

It provides a collection of server-side applications accessible
through a conventional web browser or a lightweight client,
such as an ESP32-based mobile phone (LILYGO T-Deck MAX).

All application logic, data storage and computationally intensive
tasks run on the server. Clients provide only the user interface,
input, audio, interrupts and communication with the server.

Applications use a common set of output functions to generate
either HTML or a more lightweight, text-based backend.
New applications can be installed on the server without updating
the client firmware.

Communicator is designed for small, private installations of fewer
than 100 users and requires only standard, inexpensive PHP web
hosting with a MySQL database. No dedicated server, background
services or additional infrastructure are required.

## Requirements

### Server

Minimum requirements are:
- HTTPS
- PHP 8.3+ with PDO + mbstring
- MySQL 5.7
- A writable private directory

### Client

- Https
- No cookies support
    - The web interface might store username/password in a cookie
      of data storage
    - Native clients store username/password in a file
    - All required information is always passed as POST and GET data
- Text based, monospaced output
- Text input, pointer device or similar
- Targeting the `T-Deck MAX` and very old mobile web browsers

## Workflow

### Installation

`install.php` will guide through the process to specify a database
and administrator user. All data is written to `config.php` and
`install.php` gets deleted.

The database is (optionally deleted if present) and gets generated.

The user `@system` is created to store system-wide settings.

Then, the settings are shown (which collects all installed apps - see below).

Any administrator can create new users and assign them the roles
`user` or `admin`.

The portal page requires a login and password.
Only administrators can create new user accounts.

The `home` app's portal shows the list of available apps.

All printout can be either HTML or a special format for a native client
backend. The $_GET parameter 'format' can toggle the output format.
Default is 'html'.

There's an api to poll for new notifications for each user.

### Usage

1. Client calls status.php - Authenticated polling request
2. Core checks flag and event files - No database
   query necessary for an idle poll
3. HTTP 200 or 204 - 200 if synchronization is necessary
4. Client calls status_sync.php - Core finds pending scheduled messages
5. Original app handles the event - Creates
   notification and completes the event
6. Core updates cache files - Recalculates next event
   and synchronization state


poll.php accepts an anonymous POST with user_id and an optional revision.
It calls the existing poll_status($privateDir, $userId) directly and
returns its result: 204 No Content or 200 {"sync":true}

---

# Apps

- The subfolder `apps` holds a list of `appname.app.php` files
- When the `contacts` room gets shown, 
- Each app represents a user, that responds by a program
- Each app is presented by a separate php file
- Each app is accessible through its own per-user room.
- Apps provide actions, that can be called on messages from/to this app
- If an app is not found (deleted e.g.) the message
  gets rendered by the default message renderer.
  No handler gets invoked. Instead an error
  message text will be added to the unhandled message
- Each app has a `apps/appname.app.json` that defines app specific properties:
    - `required   =true/false` - Every human user must have a room
                                 with this app
    - `single_room=true/false` - A human user may belong to at most
                                 one room of this app type
    - `join=true/false`        - The `@app` user can join as if it was a
                                 regular user.
                                 Otherwise, apps can only act in their rooms
    - `persistent=true/false`  - Can rooms with this `app` be deleted?

- `single_room` Rooms are not allowed to enable `join`

## Home

The user's `Home` room is initially created with each new user and
is the default room to show. The `@home` app user is in this room.

Instead of messages, this room displays the list of all rooms,
where the user is a member.

Rooms are grouped by the room's app. Everything is sorted newest
`changedat` at the top.

The header allows to create a new room with any other user
(which might be an app).

Some apps cannot create multiple rooms for a user (`home`, `contacts`, ...)

## Events
This room is just a list of all events for that user. There's no header
input.

## Contacts

A list of people, independent from the users table.
The "messages" in this room display represent each contact.
The `appdata` field is a json representation of the contact's
vCard. The fields correlate to vCard specification RFC 6350.

Contacts are separated from the system's user list.

Contacts might have a user-id assigned.

## Settings

Here system parameters can be specified.
This app is available to all users. Admins will see more options.


### Admin Options
Admin options are stored in the `settigns` table at the `@system` user.

- Max. number of messages per month
- Max. number of messages per page to show
- Max. number of cascading events

### All User Options

Per user options are stored in the `settings` table.

- Timezone for user interface

## Calendar

A calendar app showing a month view as a table.
Days with an event are embraced by '[]'.
The current day is embraced by `::`.

The room header shows buttons to:
- create a new event
- set a different date for the month view

Example month view:
```
========2026-12========
 Mo  Tu  We  Th  Fr  Sa  Su
      1   2   3   4   5[ 6]
  7   8   9  10  11  12  13
:14: 15  16  17  18  19  20
 21  22  23 [24][25][26] 27
 28  29  30  31
```

A calender event triggers at the given time. When the appointment is later,
the user has to write this in the message. There's no extra field.

## Timer

A simple timer app, where you can type a number in HH:MM format
that will trigger a notification.
Then, a button to go to the events room


## Search

This room allows you to search for text in messages across all rooms.

## Favorites

This room shows all favored messages across all rooms.
In each room, you can star a message which adds an entry in the table
`favorites`.


# User-Side Details

## Title Bar
The title bar is printed for every page.
If renders:
    - Home button
    - Back button
    - Current time
    - Star button to pin this room/message to favorites
    - Two optional buttons: "<" and ">" to view previous and next pages


## Room View

Everything is rendered as a room in this way:

- The user interface for that room. It's defined in the room's app
  php file. e.g.
    - A button to invite other users via their user name (separate page)
    - a button to delete this room
- All messages of a room
    - Newest `changed_at` at the top
    - Only show titles
    - Display as links the message view
- Any user can message anyone. No acceptance required.
- Rooms only show 20 messages per page. Then, there must be a
  `more...` button for the next messages.

## MessageView

When a single message gets viewed, show the full message text,
then a list of actions.

### System Actions
- Delete (if allowed)
- Add to/remove from favorites
- Go to original room

### App Actions
In message view, each app provides its actions by the optional
`getMessageActions()` function.


# Server-Side Details

## Fundamental Objects

### Data Model

Here's a possible sketch of the database structure:

```text
users
    id, username, type=user/app, password_hash,
    role=user/admin, enabled=true/false

rooms
    id, name, user_id, app

room_members
    room_id, user_id, role=owner/member

messages
    id, room_id, sender_id, title, text, app_data,
    last_changed_at, event_at, event_done_at

unread_messages
    message_id, user_id
PRIMARY KEY (user_id, message_id)

favorites
    user_id, target_type=user/room/message, target_id, last_changed_at
PRIMARY KEY (user_id, target_type, target_id)


settings
    user_id, name, value
```

### Users

A user can send or receive messages. Apps provide virtual users,
with the name "@appname". Communication with an app is done by
sharing messages with that virtual user.

Everyone can invite every user (that can be invited to the current room).
Invited users see all past messages of that room.

### Rooms

A room is a conversation list. `room_members` is the list of users
in that group. Sending messages always is targeting a room.
The `app` field of the room has the app name, if this room is connected
to an app. It can never change. This field is empty for user-only rooms.
App-rooms cannot be deleted by the user. The room's app handles the rendering
of the messages. A room can have other app-users as members, which handle
new messages, too.

Example: an `@timer` room with `@home_automation` as an additional member.

### Messages

The table `unread_messages` holds the list of unread messages per user.
New messages will show up in this table. 
When a message gets rendered to a client, it's removed from this table
afterwards.

`app_data` is a free field to store per-app specific data for
a message. It could be json data and e.g. contain information if this
message can be edited or deleted.

The calender app e.g. keeps all appointments as messages. The due-date
and time is stored in app_data.

The `event_at` and `event_done_at` fields indicate when/whether an event
    must be triggered. If the event was not triggered, yet, the `event_done_at`
    field is empty.

When triggering an event, there's a local file `cache/user_id.event` for
each user which contains the next event time as a Unix time stamp.

When the event triggers, find it in the messages list and generate the
message for this event.

When a message is sent, create the `cache/user_id.flag` file to flag, that
new messages are available.


### Apps

The *.app.php files are PHP handlers that provide input controls and
interactions for rooms and messages.
Each app is a single php file, providing the same functions.

A context is passed to each call:

``` php
$ctx = [
    'user_id' => 12,
    'app'     => 'timer',
    'room_id' => 42,
    'view_room_id' => 43,
    'format'  => 'md'
];
```

`room_id` is the id of the room, this message belongs to.
`view_room_id` is the id of the currently shown room. The events
room, e.g. shows messages from other rooms.

Each app must have its own namespace like `namespace apps\timer`.


#### renderRoomHeader($ctx)

Renders the UI and header above the message list.
If omitted, the default room header gets printed.
No write access to the database happens.

#### renderRoomMessage($ctx, $message)

Renders a message's title in a room. This function is optional.
If omitted, the message's' title gets printed as a link to the message
in message-view.
No write access to the database happens.

#### renderRoomFooter($ctx)

Renders text below the message list of a room.
If omitted, the default room footer gets printed.
No write access to the database happens.

#### renderMessage($ctx, $message)

Renders a message item in message view. This function is optional.
If omitted, the default message item gets printed.
After this callback, the message must be removed from the `unread_messages`
table.


#### handleEvent($ctx, $event)

Everything that can happen is an event.
Write access to the database is possible.
Keep an internal event invoke counter and limit the number chain events
to prevent loops.

An example for a timer entry might be

``` php
$event = [
    'id' => 123,
    'type' => 'action/message/scheduled/system',
    'trigger' => 'timer_due',
    'message_id' => 123
];
```

Every app is free to add its own event arguments and actions for `trigger`.
Arguments are e.g. set in inputs in the room's header.

#### getMessageActions($ctx, $message): array

When in message view, these app-defined actions are presented to the user.
This function is optional.

Example implementation:
```
function getMessageActions($ctx, $message): array
{
    $actions = [];

    if ($message['event_done_at'] === null) {
        $actions['app.cancel'] = 'Cancel';
    }

    $actions['app.restart'] = 'Restart';
    $actions['app.edit'] = 'Edit';
}
```

## Common

- Each app includes the header.php which provides the variables
  $username, $userId
- The system is designed for less than 100 users
- It will finally run on very limited hardware. All computation
  is done on the server
- Each new page must be passed `room_id` etc. to know what
  where the `back` button links
- All text is wrapped in tr(). Translations might be added, later
- All DB times are UTC. Use a function to convert from/to local
  timezone

## Messages

The core idea of this project is to have messages with users,
apps and services.

Each message has a list of actions like `delete`, `edit`
and `add to favorites`.
Each action is just an url that will be called to perform the action.

## Users

- Each user has an id, public username and a password
- Only admins can register new users
- When creating a new user, provide an option to send an email
  to the new user. The email address is never stored in the database!

## Events

- For each user ID a flag file is generated to quickly poll if
  new messages arrived
- There's also a per-user file `cache/user_id.event` indicating the next
  timer/calender event, that needs triggering.
- The client polls status.php with it's user-id
- The server either returns with `HTTP/1.1 200 OK`
  or `HTTP/1.1 204 No Content`
- Then, there's status_sync.php which gets and maintains the current revision

### Format

#### Inline Helpers

These functions can be used to generate text within the common
text for special tags

- `$bold=b($text)`
- `$text=href($url, $displayText)` - GET request

#### Output Functions

Use only the functions below for returning output.
Each function call will generate a separate line with a line break
  if not said otherwise.
Functions:

- `group(title)` - Begins a new grouped box with title.
                   Groups get closed when a new group starts
                   or the document ends
- `p($text)` - Text paragraph
- `hr()` - Horizontal rule
- `br()` - End the current paragraph and start a new one
- `li($text)` - List item (HTML lists automatically wrap in `ul` tags)
- `table($cell_text_array)` - only plain text is allowed in tables!
- `pre($text_with_newlines)` - Pre-formatted text with `\n` newlines.
- Input fields - each has parameters: `(variable_name, label, defaultValue="")`
  - `line_input`- Single line
  - `text_input`- Text area
  - `number_input`
  - `bool_input`
  - `date_input`
  - `time_input`
  - `hidden_input` - Hidden text field
  - `action(action, $label)` - Submit button, POST request

Each html page is wrapped in a form. No two forms per page.
Generate separate pages instead.
All input is wrapped in
`<form method='POST' action='app.php?room_id=12&room_view_id=23>`.
The CSRF token is posted as a `hidden_input()` variable.

#### Native Terminal Protocol

The final device will have
- Fixed screen character cell grid (e.g. 30x40)
- Cache-file based text layout.
- UTF-32 scrollable page buffer.
- Separate interactive control metadata.
- 128 Fixed and 128 dynamically cached bitmap glyphs.
- Keyboard shortcuts for visible controls.
- Local input editing.

For the server, that means
- UTF-8 byte stream
- POST requests for actions
- No application-specific logic in the firmware

The file format to communicate with the device is thus:

- command_id
- field_separator
- argument_1
- [field_separator argument_2 [...] ] 
- end_command

Where
| command_id | command | arguments |
| --- | --- | --- | ---  |
| T | Text               | Text                             |
| > | Start of list items| None                             |
| c | Cells of a table   | cell1, cell2, ...                |
| i | Line input         | Label            , name, default |
| I | Text area          | Label            , name, default |
| b | Checkbox           | Label            , name, default |
| d | Date input         | Label            , name, default |
| t | Time input         | Label            , name, default |
| h | Hidden input       | Name             , value         |
| a | Action             | Action identifier, label         |
| s | Local substitution | Type             , identifier    |
| - | Horizontal line    | None             ,               |
| n | Newline            | None             ,               |

Each command ends with an group separator character `0x1D`.
The arguments are separated by the `0x09` tab character.
These characters are to be replaced by space characters in the text to send.

The `n` newline is used to end a list item.

The '\x16' character toggles inverse mode.

#### TODO: SMS Messages
How to use SMS on the T-Deck?
Idea:
- Keep SMS on device, send an ID to the server.
- When rendering the message in message view, substitute the id-placeholder
  with the locally stored SMS message.
- the app `@sms` finds or creates a `contact` and stores in in the message's
  `app_data`


## PHP Files

- All php files have lowercase, snake case file names
- All app namespaces must equal the php file name: `apps/timer.app.php`
  must have `namespace apps\timer`.
- All files are UTF-8, no BOM
- All requests must be authenticated
- GET request is only used for the initial login
- All actions use POST
- Every page contains at most one input form
- Only the submit action processes input values
- Native clients authenticate using an explicit bearer token and do not require
  cookies or CSRF tokens
- Browser authentication and CSRF protection are handled entirely by the core
- Apps are independent of the authentication mechanism
- The core validates every action, its parameters and the user's permissions
- The only externally called file is `index.php`. All other files just
  include functions


### authenticate.php
- Verifies $_POST['user'] and $_POST['password']
- Exit on failure
- Remove password from $_POST
- Fills `$ctx` context

### render_html.php
This function implements the rendering functions for the html output.

### view_room.php
Prints a room's content.

$_POST['id'] = 'room_id'
- Require `authenticate.php`
- Query the room into $room
- Extract app name and require `apps/appname.app.php`
- Write all-pages header
- Query $messages to be displayed (might want paged output using $_GET)
- Call `renderRoomHeader`, `renderRoomMessage` and `renderRoomFooter`

### view_message.php
Prints a message's content and all actions for this message.


## Housekeeping

Housekeeping is a time intensive task, that is performed when

- The installation finishes
- A new user is created
- An admin triggers it in the admin-settings

Tasks performed by `housekeeping` are:

- Discover app PHP and JSON files
    - All apps are reiterated `/apps/*.app.php` and `/apps/*.app.json`
- Validate app configurations
- Create or reactivate app-users
    - New per-app `@app` users are created
- Disable missing apps
- Create missing required rooms
- Rebuild affected caches