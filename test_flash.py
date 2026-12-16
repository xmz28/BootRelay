import subprocess
import unittest
from unittest.mock import patch
import flash


class Sequence(unittest.TestCase):
    @patch("flash.subprocess.run")
    def test_success(self, call):
        flash.run("target", ["writer", "image.bin"])
        commands = [c.args[0] for c in call.call_args_list]
        self.assertEqual(commands[0][-2:], ["enter", "target"])
        self.assertEqual(commands[1], ["writer", "image.bin"])
        self.assertEqual(commands[2][-2:], ["reset", "target"])
        self.assertTrue(all(c.kwargs["check"] for c in call.call_args_list))

    def test_stop_on_error(self):
        for stage in (0, 1):
            with patch("flash.subprocess.run", side_effect=[None]*stage + [subprocess.CalledProcessError(1,"failed")]) as call:
                with self.assertRaises(subprocess.CalledProcessError):
                    flash.run("target", ["writer"])
                self.assertEqual(call.call_count, stage+1)
