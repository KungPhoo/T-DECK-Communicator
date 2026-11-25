import io
import sys
import unittest
from contextlib import redirect_stdout
from pathlib import Path
from unittest.mock import patch
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'client'))
from terminal import Client, Screen, safe


class ScreenTests(unittest.TestCase):
    def test_edit_scroll_and_submit(self):
        page = {'lines': ['Title', '[1] Name', '雪', '🙂', '', '[2] Save'],
                'hidden': {'room_id': 3},
                'controls': [{'row': 1, 'id': 1, 'name': 'name', 'type': 'text',
                              'label': 'Name', 'default': 'A'},
                             {'row': 5, 'id': 2, 'label': 'Save', 'route': {'op': 'send'}}]}
        s = Screen(page, 4)
        with redirect_stdout(io.StringIO()) as out:
            self.assertEqual(list(s.draw()), ['1'])
            with patch('builtins.input', return_value='B'):
                s.activate(s.controls[0])
            s.scroll(1)
            self.assertEqual(list(s.draw()), ['2'])
        self.assertIn('🙂', out.getvalue())
        self.assertEqual(s.activate(s.controls[1]), {'room_id': 3, 'op': 'send', 'name': 'B'})
        s.scroll(-1)
        self.assertEqual(s.offset, 0)

    def test_transport(self):
        for url in ['http://host/', 'https://a:b@host/', 'file:///index.php']:
            with self.assertRaises(ValueError):
                Client(url, 30, 40)
        c = Client('https://example.com/index.php', 30, 40)
        c.token = 'abc'
        with patch.object(c.http, 'open') as remote:
            response = remote.return_value.__enter__.return_value
            response.status = 204
            self.assertIsNone(c.post(op='status'))
            req = remote.call_args.args[0]
            self.assertEqual(req.get_header('Authorization'), 'Bearer abc')
            self.assertIn(b'op=status', req.data)
            self.assertNotIn(b'abc', req.data)

    def test_control_characters(self):
        self.assertNotIn('\x1b', safe('Hello\x1b[2J'))


if __name__ == '__main__':
    unittest.main()
