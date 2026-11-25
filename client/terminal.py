#!/usr/bin/env python3
"""Cookie-free Communicator client. Run with the HTTPS index.php URL."""
import argparse
import array
import getpass
import json
import os
from pathlib import Path
import select
import sys
import tempfile
import urllib.error
import urllib.parse
import urllib.request


class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        raise ValueError("Use the final HTTPS index.php URL directly.")


class Client:
    def __init__(self, url, width, height):
        parsed = urllib.parse.urlsplit(url)
        if parsed.scheme != 'https' or not parsed.hostname or parsed.username or parsed.query or parsed.fragment:
            raise ValueError('Expected an HTTPS endpoint URL without credentials or a query.')
        self.url = url
        self.width, self.height = width, height
        self.token = ''
        self.revision = ''
        self.http = urllib.request.build_opener(NoRedirect())

    def post(self, **fields):
        body = dict(fields, format='native', width=self.width, height=self.height)
        headers = {'Authorization': 'Bearer ' + self.token} if self.token else {}
        request = urllib.request.Request(self.url, urllib.parse.urlencode(body).encode(), headers)
        with self.http.open(request, timeout=20) as response:
            return None if response.status == 204 else json.load(response)

    def notifications(self):
        if self.post(op='status', revision=self.revision) is None:
            return
        reply = self.post(op='sync')
        self.revision = reply['revision']
        for item in reply['unread']:
            print('Reminder / unread:', safe(item['title']))


def safe(text):
    return ''.join(c if c.isprintable() else ' ' for c in str(text))


class Screen:
    def __init__(self, page, height):
        self.height = height
        self.offset = 0
        self.lines = [array.array('I', map(ord, line)) for line in page['lines']]
        self.controls = page['controls']
        self.values = dict(page['hidden'])
        for c in self.controls:
            if 'name' in c and (c['type'] != 'checkbox' or c['default']):
                self.values[c['name']] = c['default']

    def draw(self):
        visible = self.lines[self.offset:self.offset+self.height]
        for line in visible:
            print(safe(''.join(map(chr, line))))
        return {str(c['id']): c for c in self.controls
                if self.offset <= c['row'] < self.offset + self.height}

    def scroll(self, pages):
        self.offset = min(max(0, len(self.lines)-self.height),
                          max(0, self.offset + self.height*pages))

    def activate(self, c):
        if 'route' in c:
            return {**self.values, **c['route']}
        name = c['name']
        if c['type'] == 'checkbox':
            if name in self.values:
                self.values.pop(name)
            else:
                self.values[name] = '1'
        else:
            read = getpass.getpass if c['type'] == 'password' else input
            self.values[name] = read(safe(c['label']) + ': ')
        print('Updated', safe(c['label']))
        return None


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


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('url')
    parser.add_argument('--width', type=int, choices=range(12, 241), default=30, metavar='12..240')
    parser.add_argument('--height', type=int, choices=range(4, 161), default=40, metavar='4..160')
    args = parser.parse_args()
    client = Client(args.url, args.width, args.height)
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
        auth = client.post(op='login', user=input('Username: '), password=getpass.getpass())
        client.token = auth['bearer']
        remember(path, client.token)
        page = client.post(op='open')
    screen = Screen(page, args.height)
    while True:
        controls = screen.draw()
        print('[number] select · + / - scroll · q quit', flush=True)
        while not select.select([sys.stdin], [], [], 15)[0]:
            client.notifications()
        line = sys.stdin.readline()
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
                    print(safe(' '.join(json.load(error).get('lines', []))))
                    continue
                if route.get('op') == 'logout':
                    path.unlink(missing_ok=True)
                    return
                screen = Screen(page, args.height)


if __name__ == '__main__':
    try:
        main()
    except (ValueError, OSError, KeyboardInterrupt) as error:
        sys.exit(str(error))
