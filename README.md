# Communicator

Communicator runs private conversations and server-side apps on ordinary PHP hosting. One HTML form works without cookies or JavaScript. A second renderer serves a fixed-width terminal over the same HTTPS endpoint. Scheduled reminders are delivered on the next synchronization by a member of the room.

## Install

1. Extract this directory outside the public document root. Point the site's HTTPS document root at **public/**. Serve **index.php** and **poll.php** from that public directory. The native client posts to both.
2. Enable PHP 8.3 or newer, PDO MySQL and mbstring. Use MySQL 5.7 or newer and an empty utf8mb4 database. Give the setup account table creation privileges. If the database does not yet exist, it also needs database creation privileges. Forward the Authorization header to PHP. Configure the web server to set HTTPS after verified TLS termination.
3. As the hosting account, create the private directory alongside public/. Its contents must be writable by the PHP worker. For a different location, set the server environment variable COMMUNICATOR_PRIVATE to an absolute directory outside the web root.

   ```sh
   umask 077
   mkdir -p private
   openssl rand -hex 32 > private/setup.key
   ```

4. Open the site's index.php over HTTPS. Enter the contents of setup.key, database credentials, and an administrator username and password (12–72 bytes). Leave the replacement field blank for a fresh database. Entering the exact database name authorizes removal of existing Communicator tables. Back up an existing installation first. MySQL schema creation can commit one table at a time. If setup is interrupted, inspect the database before retrying.
5. Sign in. Settings lists the installed apps and lets an administrator create accounts. The optional welcome email contains the username. Select **Include initial password in welcome email** to include the password as well. **Manage users** lists accounts and lets administrators set replacement passwords, invalidating that user’s sessions. The installer removes the setup key, writes private/config.php, and removes core/install.php when the source directory permits deletion. A configured installation never routes to the installer.

Back up the MySQL database and config.php. Sessions are opaque files under the private directory. Removing a session file revokes its token. The PHP worker must share a filesystem with reliable flock and atomic rename across requests. Browser tokens last 12 hours and native tokens last 30 days. Protect the private directory and database backups as credentials.

## Use

Home lists your rooms. Enter a username or an installed @app name to open a conversation. In ordinary chat rooms, invite a member by username, send messages, edit your messages, or star rooms and messages. Invited members see the room history.

| App | Use |
| --- | --- |
| Home | Group and open rooms, create conversations |
| Events | Review pending and completed scheduled messages |
| Contacts | Save independent contacts as jCard data, optionally linked to an account |
| Settings | Set a time zone, administer accounts, limits and housekeeping |
| Calendar | Browse months and create local-time reminders |
| Timer | Start an HH:MM countdown or cancel a pending timer |
| Search | Search message titles and bodies in rooms you belong to |
| Favorites | Reopen starred rooms and messages |

Use **Check notifications** to synchronize from an old browser. The terminal client polls automatically while waiting for keyboard commands. No cron task is needed. A reminder due while all clients are offline is delivered at the next sync.

## Lightweight client

On a POSIX computer with Python 3, run:

```sh
python3 client/terminal.py https://your-host.example/index.php
```

Select a visible control by its number. Input controls edit local values, action controls submit the page, and + / - scroll the UTF-32 buffer. The default viewport is 30 columns by 40 rows. Set --width and --height for other displays. A private per-endpoint file remembers the bearer token. Sign out revokes it.

The native C++ firmware for the LILYGO T-Deck MAX is in [client/tdeck](client/tdeck/README.md). That directory contains the PlatformIO project, SD-card files, setup instructions and host tests.

## Wire format

Send UTF-8 form-urlencoded POST requests to index.php. Set format=native in the query or POST data. GET opens the login or first-time setup screen. All authenticated navigation and changes use POST.

| op | Fields | Successful result |
| --- | --- | --- |
| login | user, password, format=native | JSON bearer token and Unix expiry |
| open | room_id (optional), page (zero-based), width, height | Home or room page |
| read | message_id, room_id (viewing room) | Message page with permitted controls |
| status | revision (optional) | HTTP 204 when idle, HTTP 200 when sync is needed |
| sync | none | revision and up to 100 most recent unread message summaries |
| logout | none | Session revoked |

After login, send Authorization: Bearer TOKEN on every native request. Use the same viewport and format on subsequent requests. Each page contains version, width, height, UTF-8 lines, controls and hidden fields. Each control has an id and a zero-based row. Input controls supply a name, type, label and default. Action controls supply a label and route object. Merge the hidden fields, edited inputs and selected route in that order. The route takes precedence. The server performs wrapping. The client clips to its viewport. A sync processes at most 20 due events; poll again for the rest. Reading a full message clears its unread entry.

Idle polls authenticate from a private session file, then read cache files only. Serialized mutation transactions and a durable dirty marker protect cache rebuilding across failures. Revisions fingerprint the unread set and next due time. An unchanged unread set can be acknowledged independently by each client.

## Add an app

Install a trusted PHP handler at apps/name.app.php with namespace apps\name and a matching apps/name.app.json. Run housekeeping in Settings. PHP handlers run with the server's privileges. The manifest has four boolean keys: required, single_room, join and persistent. A single-room app cannot join other rooms. A persistent app room is protected from user deletion. Required rooms are provisioned during housekeeping.

Implement any of renderRoomHeader, renderRoomMessage, renderRoomFooter, renderMessage, getMessageActions and handleEvent. A custom renderRoomList replaces the standard message query for aggregate views. Context contains user_id, app, room_id, view_room_id and format. A global helper call from an app namespace can use a leading backslash. Built-in app files are working examples. Views produce nodes with the common helpers. Actions run inside the front controller's transaction. handleEvent checks its trigger, typed fields and app-specific permissions. getMessageActions is also checked on submission of a message action. Missing app handlers fall back to ordinary message display.

## Verify

```sh
python3 -B -m unittest discover -s tests -v
g++ -std=c++11 -Wall -Wextra -Werror tests/glyph_cache.cpp -o /tmp/communicator-glyph-test
/tmp/communicator-glyph-test
find public core apps -name '*.php' -exec php -l '{}' ';'
python3 -B tests/integration.py https://your-test-host.example/index.php admin --wait-for-timer
```

Run the integration check on a disposable installation. It creates a user, rooms and sample messages. It checks browser CSRF, bearer authentication, room isolation, authorization, favorites, search, contacts, timers, notification synchronization and logout.
