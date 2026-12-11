#!/usr/bin/env python3
"""Black-box checks against an installed, disposable HTTPS deployment."""
import argparse
import getpass
import json
import secrets
import time
import sys
import urllib.error
from pathlib import Path
from html.parser import HTMLParser
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'client'))
from terminal import Client


def control(page, label):
    return next(c for c in page['controls'] if c.get('label') == label)


def activate(client, page, label, **fields):
    return client.post(**{**page['hidden'], **fields, **control(page, label)['route']})


def verify_denied(fn, code):
    try:
        fn()
    except urllib.error.HTTPError as e:
        assert e.code == code, (e.code, e.read())
    else:
        raise AssertionError('Unexpectedly allowed')


class Form(HTMLParser):
    def __init__(self):
        super().__init__()
        self.forms = 0
        self.hidden = {}

    def handle_starttag(self, tag, attrs):
        a = dict(attrs)
        if tag == 'form':
            self.forms += 1
        if tag == 'input' and a.get('type') == 'hidden':
            self.hidden[a['name']] = a.get('value', '')


def browser_checks(url, name, password):
    import urllib.parse
    import urllib.request
    from terminal import NoRedirect
    http = urllib.request.build_opener(NoRedirect())

    def post(fields):
        req = urllib.request.Request(url, urllib.parse.urlencode(fields).encode())
        with http.open(req, timeout=15) as result:
            form = Form()
            form.feed(result.read().decode())
            assert form.forms == 1
            return form.hidden

    session = post(dict(op='login', user=name, password=password))
    assert session['session'] and session['csrf']
    post(dict(session, op='open'))
    verify_denied(lambda: post(dict(session, op='star', csrf='invalid')), 403)
    post(dict(session, op='logout'))
    verify_denied(lambda: post(dict(session, op='open')), 401)


def run(url, admin, password, wait_for_timer):
    client = Client(url, 30, 40)
    auth = client.post(op='login', user=admin, password=password)
    client.token = auth['bearer']
    home = client.post(op='open')
    names = ['Home', 'Contacts', 'Calendar', 'Events', 'Favorites', 'Search', 'Settings', 'Timer']
    # The toolbar and the app directory both have a Home link.
    rooms = {name: control(home, name)['route']['room_id'] for name in names}
    stamp = secrets.token_hex(5)
    peer, secret = 'test_' + stamp, secrets.token_urlsafe(18)
    client.post(op='app.user', room_id=rooms['Settings'], new_user=peer, new_password=secret)
    other = Client(url, 30, 40)
    other.token = other.post(op='login', user=peer, password=secret)['bearer']
    verify_denied(lambda: other.post(op='open', room_id=rooms['Contacts']), 404)
    other_home = other.post(op='open')
    other_settings = control(other_home, 'Settings')['route']['room_id']
    verify_denied(lambda: other.post(op='app.housekeeping', room_id=other_settings), 403)
    chat = client.post(op='new_room', room_id=rooms['Home'], name='Smoke '+stamp, peer=peer)
    chat_id = chat['hidden']['room_id']
    chat = client.post(op='send', room_id=chat_id, title=stamp, body='<test> & 🙂')
    message = activate(client, chat, stamp)
    assert '<test> & 🙂' in message['lines']
    mid = message['hidden']['message_id']
    activate(client, message, '☆ Add favorite')
    favorites = client.post(op='open', room_id=rooms['Favorites'])
    assert control(favorites, stamp)['route']['message_id'] == mid
    search = client.post(op='app.search', room_id=rooms['Search'], term=stamp)
    assert control(search, stamp)
    assert other.post(op='status')['sync']
    sync = other.post(op='sync')
    assert sync['next_event_at'] == 0
    assert any(str(row['id']) == str(mid) for row in sync['unread'])
    assert other.post(op='status', revision=sync['revision']) is None
    other.post(op='read', room_id=chat_id, message_id=mid)
    assert other.post(op='status') is None
    assert not other.post(op='sync')['unread']
    timer = client.post(op='app.start', room_id=rooms['Timer'], duration='00:01', label=stamp)
    deadline = client.post(op='sync')['next_event_at']
    assert isinstance(deadline, int) and deadline > 0
    timer_message = activate(client, timer, stamp)
    activate(client, timer_message, 'Cancel timer')
    contact = client.post(op='app.add', room_id=rooms['Contacts'], fn='Contact '+stamp, email='test@example.invalid')
    assert control(contact, 'Contact '+stamp)
    phone = '+49' + str(int(stamp, 16))
    client.post(op='app.add', room_id=rooms['Contacts'], fn='Phone '+stamp, tel=phone)
    page = client.post(op='phone_contacts')
    rows = list(page['contacts'])
    while len(rows) < page['total']:
        page = client.post(op='phone_contacts', offset=str(len(rows)), version=page['version'])
        assert page['contacts']
        rows.extend(page['contacts'])
    assert [phone, 'Phone '+stamp] in rows
    assert all(name != 'Contact '+stamp for _, name in rows)
    assert other.post(op='phone_contacts')['contacts'] == []
    if wait_for_timer:
        title = 'Due ' + stamp
        client.post(op='app.start', room_id=rooms['Timer'], duration='00:01', label=title)
        rev = client.post(op='sync')['revision']
        deadline = time.monotonic() + 80
        while time.monotonic() < deadline:
            if client.post(op='status', revision=rev):
                result = client.post(op='sync')
                rev = result['revision']
                if any(title in row['title'] for row in result['unread']):
                    break
            time.sleep(2)
        else:
            raise AssertionError('Scheduled reminder was not delivered')
        again = client.post(op='sync')['unread']
        assert sum(title in row['title'] for row in again) == 1
    browser_checks(url, admin, password)
    client.post(op='logout')
    verify_denied(lambda: client.post(op='status'), 401)
    other.post(op='logout')
    print('Passed browser and native account, room, message, app and polling checks.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('url')
    parser.add_argument('admin')
    parser.add_argument('--wait-for-timer', action='store_true')
    args = parser.parse_args()
    run(args.url, args.admin, getpass.getpass('Administrator password: '), args.wait_for_timer)
