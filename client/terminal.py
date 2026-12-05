#!/usr/bin/env python3
"""Cookie-free Communicator client. Run with the HTTPS index.php URL."""
import argparse
import getpass
import json
import os
from pathlib import Path
import select
import sys
import tempfile
import time
import urllib.error
import urllib.parse
import urllib.request


class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        raise ValueError("Use the final HTTPS index.php URL directly.")


class Client:
    def __init__(self, url, width, height, form_bearer=True):
        parsed = urllib.parse.urlsplit(url)
        if parsed.scheme != 'https' or not parsed.hostname or parsed.username or parsed.query or parsed.fragment:
            raise ValueError('Expected an HTTPS endpoint URL without credentials or a query.')
        self.url = url
        self.poll_url = urllib.parse.urljoin(url, 'poll.php')
        self.form_bearer = form_bearer
        self.width, self.height = width, height
        self.token = ''
        self.revision = ''
        self.user_id = None
        self.http = urllib.request.build_opener(NoRedirect())

    def post(self, **fields):
        if fields.get('op') == 'status' and self.user_id is not None:
            endpoint = self.poll_url
            body = {'user_id': self.user_id, 'revision': fields.get('revision', '')}
            headers = {}
        else:
            endpoint = self.url
            body = dict(fields, format='native', width=self.width, height=self.height)
            headers = {'Authorization': 'Bearer ' + self.token} if self.token else {}
            if self.token and self.form_bearer:
                body['bearer'] = self.token
        request = urllib.request.Request(endpoint, urllib.parse.urlencode(body).encode(), headers)
        with self.http.open(request, timeout=20) as response:
            if endpoint == self.url:
                user_id = response.headers.get('X-Communicator-User-Id')
                if user_id:
                    self.user_id = int(user_id)
            if response.status == 204:
                return None
            if response.headers.get_content_type() == 'application/json':
                return json.load(response)
            return response.read()

    def notifications(self):
        if self.post(op='status', revision=self.revision) is None:
            return
        reply = self.post(op='sync')
        self.revision = reply['revision']
        for item in reply['unread']:
            print('Reminder / unread:', safe(item['title']))


def safe(text):
    return ''.join(c if c.isprintable() else ' ' for c in str(text))


ARITY = {'T': 1, 'i': 3, 'I': 3, 'b': 3, 'd': 3, 't': 3,
         'h': 2, 'a': 2, 's': 2, '-': 0, 'n': 0}


def commands(data):
    with open("rawdata.txt", "w") as text_file:
        print(data, file=text_file)

    records = data.decode('utf-8').split('\x1d')
    if records.pop():
        raise ValueError('Incomplete native command')
    for record in records:
        op, *args = record.split('\t')
        if ARITY.get(op) != len(args):
            raise ValueError('Invalid native command or argument count')
        yield op, args


class Screen:
    def __init__(self, page, height, width=30, substitute=None):
        self.height, self.width = height, width
        self.offset = 0
        self.records = list(commands(page))
        self.substitute = substitute
        self.values = {}
        for op, args in self.records:
            if op == 'h':
                self.values[args[0]] = args[1]
            elif op in ('i', 'I', 'd', 't', 'b'):
                label, name, default = args
                if op != 'b' or default not in ('', '0'):
                    self.values[name] = '1' if op == 'b' else default
        self.cache = tempfile.TemporaryFile()
        try:
            self.layout()
        except BaseException:
            self.close()
            raise

    def close(self):
        self.cache.close()

    def layout(self):
        self.cache.seek(0)
        self.cache.truncate()
        self.controls = []
        self.rows = 0
        line = ''

        def newline():
            nonlocal line
            self.cache.write(line.ljust(self.width).encode('utf-32-le'))
            self.rows += 1
            line = ''

        def write(text):
            nonlocal line
            for char in text:
                if char == '\n':
                    newline()
                else:
                    if len(line) == self.width:
                        newline()
                    line += safe(char)

        for op, args in self.records:
            if op == 'T':
                write(args[0])
            elif op == 'n':
                newline()
            elif op == '-':
                if line:
                    newline()
                write('-' * self.width)
            elif op == 's':
                write(self.substitute(*args) if self.substitute else '[' + '/'.join(args) + ']')
            elif op != 'h':
                key = str(len(self.controls) + 1)
                if len(line) == self.width:
                    newline()
                start = self.rows
                if op == 'a':
                    action, label = args
                    display = label
                else:
                    label, name, _ = args
                    value = self.values.get(name, '')
                    display = label + ' ' + (('[x]' if value else '[ ]') if op == 'b' else value)
                write(f'[{key}] {display}')
                self.controls.append((key, start, self.rows, op, args))
        if line:
            newline()
        self.scroll(0)

    def draw(self):
        self.cache.seek(self.offset * self.width * 4)
        for _ in range(self.height):
            data = self.cache.read(self.width * 4)
            if data:
                print(data.decode('utf-32-le').rstrip())
        return {c[0]: c for c in self.controls
                if self.offset <= c[2] and c[1] < self.offset + self.height}

    def scroll(self, pages):
        self.offset = max(0, min(self.rows - self.height, self.offset + self.height * pages))

    def activate(self, control):
        _, _, _, op, args = control
        if op == 'a':
            return {**self.values, 'route': args[0]}
        label, name, _ = args
        if op == 'b':
            if name in self.values:
                del self.values[name]
            else:
                self.values[name] = '1'
        elif op == 'I':
            print(safe(label) + ' (finish with a single . on a line)')
            lines = []
            while (line := input()) != '.':
                lines.append(line)
            self.values[name] = '\n'.join(lines)
        else:
            self.values[name] = input(safe(label) + ': ')
        self.layout()


def error_detail(error):
    data = error.read()
    try:
        if error.headers.get_content_type() == 'application/json':
            return safe(' '.join(json.loads(data)['lines']))
        return safe(' '.join(args[0] for op, args in commands(data) if op == 'T')) or str(error.reason)
    except (ValueError, KeyError, TypeError):
        return str(error.reason)


def session_path(url):
    import hashlib
    root = Path.home() / '.communicator'
    root.mkdir(mode=0o700, exist_ok=True)
    return root / hashlib.sha256(url.encode()).hexdigest()


def remember(path, token):
    fd, name = tempfile.mkstemp(dir=path.parent)
    with os.fdopen(fd, 'w') as handle:
        handle.write(token)
    os.replace(name, path)


def read_command(notify):
    if os.name == 'nt':
        # Windows select() only accepts sockets. Let readline handle console editing.
        if sys.stdin.isatty():
            import msvcrt
            deadline = time.monotonic() + 15
            while not msvcrt.kbhit():
                if time.monotonic() >= deadline:
                    notify()
                    deadline = time.monotonic() + 15
                time.sleep(0.1)
    else:
        while not select.select([sys.stdin], [], [], 15)[0]:
            notify()
    return sys.stdin.readline()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('url')
    parser.add_argument('--width', type=int, choices=range(12, 241), default=30, metavar='12..240')
    parser.add_argument('--height', type=int, choices=range(4, 161), default=40, metavar='4..160')
    parser.add_argument('--form-bearer', action=argparse.BooleanOptionalAction, default=True,
                        help='also send the session token in the POST body for PHP hosts that require it')
    args = parser.parse_args()
    client = Client(args.url, args.width, args.height, args.form_bearer)
    path = session_path(client.url)
    if path.exists():
        client.token = path.read_text().strip()
    try:
        page = client.post(op='open') if client.token else None
    except urllib.error.HTTPError as error:
        if error.code != 401:
            raise
        client.token, page = '', None
    if page is None:
        try:
            auth = client.post(op='login', user=input('Username: '), password=getpass.getpass())
        except urllib.error.HTTPError as error:
            if error.code == 401:
                sys.exit('Login request rejected (401): ' + error_detail(error))
            raise
        client.token = auth['bearer']
        try:
            page = client.post(op='open')
        except urllib.error.HTTPError as error:
            if error.code == 401:
                sys.exit('Login succeeded, but opening the session returned 401: ' + error_detail(error))
            raise
        remember(path, client.token)
    screen = Screen(page, args.height, args.width)
    try:
        while True:
            controls = screen.draw()
            print('[number] select · + / - scroll · q quit', flush=True)
            line = read_command(client.notifications)
            if not line or line.strip() == 'q':
                return
            choice = line.strip()
            if choice in ('+', '-'):
                screen.scroll(1 if choice == '+' else -1)
            elif choice in controls:
                route = screen.activate(controls[choice])
                if route:
                    try:
                        page = client.post(**route)
                    except urllib.error.HTTPError as error:
                        if error.code not in (400, 403, 404, 409):
                            raise
                        print(error_detail(error))
                        continue
                    if urllib.parse.parse_qs(route['route']).get('op') == ['logout']:
                        path.unlink(missing_ok=True)
                        return
                    screen.close()
                    screen = Screen(page, args.height, args.width)
    finally:
        screen.close()


if __name__ == '__main__':
    try:
        main()
    except urllib.error.HTTPError as error:
        sys.exit(f'HTTP {error.code}: {error_detail(error)}')
    except (ValueError, OSError, KeyboardInterrupt) as error:
        sys.exit(str(error))
