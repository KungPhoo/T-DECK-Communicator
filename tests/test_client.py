import io
import shutil
import subprocess
import sys
import unittest
from contextlib import redirect_stdout
from pathlib import Path
from unittest.mock import patch
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'client'))
from terminal import Client, Screen, commands, safe


class ScreenTests(unittest.TestCase):
    def test_edit_scroll_and_submit(self):
        page = ('T\tTitle\x1dn\x1di\tName\tname\tA\x1dn\x1d'
                'T\t雪\x1dn\x1dT\t🙂\x1dn\x1dn\x1dh\troom_id\t3\x1d'
                'a\top=send\tSave\x1d').encode()
        s = Screen(page, 4)
        self.addCleanup(s.close)
        with redirect_stdout(io.StringIO()) as out:
            self.assertEqual(list(s.draw()), ['1'])
            with patch('builtins.input', return_value='B'):
                s.activate(s.controls[0])
            s.scroll(1)
            self.assertEqual(list(s.draw()), ['2'])
        self.assertIn('🙂', out.getvalue())
        self.assertEqual(s.activate(s.controls[1]), {'room_id': '3', 'route': 'op=send', 'name': 'B'})
        s.scroll(-1)
        self.assertEqual(s.offset, 0)

    def test_protocol_and_cache(self):
        page = ('s\tlocal\t42\x1d-\x1dn\x1db\tActive\tactive\t0\x1dn\x1d'
                'I\tBody\tbody\tfirst\nsecond\x1dn\x1dd\tDay\tday\t\x1dn\x1d'
                't\tTime\ttime\t\x1dn\x1da\top=open&room=5\tOpen\x1d').encode()
        s = Screen(page, 3, 6, lambda kind, key: '雪🙂')
        self.addCleanup(s.close)
        self.assertEqual(s.cache.seek(0, 2), s.rows * 6 * 4)
        s.cache.seek(0)
        self.assertEqual(s.cache.read(8).decode('utf-32-le'), '雪🙂')
        s.activate(s.controls[0])
        with patch('builtins.input', side_effect=['new', 'body', '.']):
            s.activate(s.controls[1])
        self.assertEqual(s.activate(s.controls[-1]), {
            'route': 'op=open&room=5', 'active': '1', 'body': 'new\nbody', 'day': '', 'time': ''})

    def test_malformed_records(self):
        for data in (b'T\tx', b'h\tname\x1d', b'n\t\x1d', b'T\t\xff\x1d'):
            with self.assertRaises(ValueError):
                list(commands(data))

    def test_response_formats(self):
        client = Client('https://example.com/index.php', 30, 40)
        with patch.object(client.http, 'open') as remote:
            reply = remote.return_value.__enter__.return_value
            reply.status = 200
            reply.headers.get_content_type.return_value = 'application/json'
            reply.read.return_value = b'{"bearer":"example"}'
            self.assertEqual(client.post(op='login')['bearer'], 'example')
            reply.headers.get_content_type.return_value = 'text/plain'
            reply.read.return_value = b'T\tHome\x1d'
            self.assertEqual(client.post(op='open'), reply.read.return_value)

    def test_php_renderer_round_trip(self):
        if not shutil.which('php'):
            self.skipTest('PHP CLI unavailable')
        root = Path(__file__).resolve().parent
        renderer = next((p for p in (root / 'render.php', root.parent / 'core' / 'render.php')
                         if p.exists()), None)
        self.assertIsNotNone(renderer, 'Cannot locate render.php')
        script = r'''require $argv[1];
            p("snow 雪\tX\x1dY"); hr(); br(); hidden_input("room_id", "3");
            control("text", "name", "Name", "");
            local_substitution("sms", "7"); nav("Open", ["op"=>"open", "id"=>"4"]);
            render_native($GLOBALS["nodes"], 30, 40);'''
        wire = subprocess.check_output(['php', '-r', script, str(renderer)])
        self.assertEqual(list(commands(wire)), [
            ('T', ['snow 雪 X Y']), ('n', []), ('-', []), ('n', []), ('n', []),
            ('h', ['room_id', '3']), ('i', ['Name', 'name', '']), ('n', []),
            ('s', ['sms', '7']), ('a', ['op=open&id=4', 'Open']), ('n', [])])

    def test_transport(self):
        for url in ['http://host/', 'https://a:b@host/', 'file:///index.php']:
            with self.assertRaises(ValueError):
                Client(url, 30, 40)
        c = Client('https://example.com/index.php', 30, 40)
        c.token = 'abc'
        with patch.object(c.http, 'open') as remote:
            response = remote.return_value.__enter__.return_value
            response.status = 204
            response.headers.get.return_value = '7'
            c.post(op='open')
            self.assertIsNone(c.post(op='status'))
            req = remote.call_args.args[0]
            self.assertIsNone(req.get_header('Authorization'))
            self.assertEqual(req.data, b'user_id=7&revision=')
            self.assertEqual(req.full_url, 'https://example.com/poll.php')
            c.post(op='sync')
            self.assertEqual(remote.call_args.args[0].full_url, c.url)
            self.assertIn(b'bearer=abc', remote.call_args.args[0].data)
            c.form_bearer = False
            c.post(op='open')
            self.assertNotIn(b'bearer=', remote.call_args.args[0].data)

    def test_control_characters(self):
        self.assertNotIn('\x1b', safe('Hello\x1b[2J'))


if __name__ == '__main__':
    unittest.main()
