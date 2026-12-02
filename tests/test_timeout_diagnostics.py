import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest


fixture = sys.argv.pop(1)


class TimeoutDiagnosticsTest(unittest.TestCase):
    def run_fixture(self, debugger=None):
        with tempfile.TemporaryDirectory() as temporary:
            if debugger is not None:
                executable = Path(temporary) / "gdb"
                executable.write_text("#!/bin/sh\n" + debugger)
                executable.chmod(0o755)
            env = dict(os.environ, PATH=temporary)
            return subprocess.run([fixture], env=env, stdout=subprocess.PIPE,
                                  stderr=subprocess.STDOUT, universal_newlines=True, timeout=25)

    def test_capture_before_failure(self):
        result = self.run_fixture(
            'for last do :; done\n'
            'kill -0 "$last" || exit 1\n'
            'echo "debugger saw live process: $*"\n')
        self.assertEqual(result.returncode, 1)
        self.assertIn("debugger saw live process:", result.stdout)
        self.assertIn("thread apply all bt", result.stdout)
        self.assertIn("The timeout (1 sec) was reached", result.stdout)

    def test_missing_and_failed_debugger(self):
        for debugger, message in ((None, "Cannot start timeout backtrace debugger"),
                                  ("exit 2\n", "Timeout backtrace debugger failed")):
            with self.subTest(debugger=debugger):
                result = self.run_fixture(debugger)
                self.assertEqual(result.returncode, 1)
                self.assertIn(message, result.stdout)
                self.assertIn("The timeout (1 sec) was reached", result.stdout)

    def test_stalled_debugger_is_stopped(self):
        result = self.run_fixture("exec /bin/sleep 30\n")
        self.assertEqual(result.returncode, 1)
        self.assertIn("Timeout backtrace debugger did not finish within 15 seconds",
                      result.stdout)
        self.assertIn("The timeout (1 sec) was reached", result.stdout)

    @unittest.skipUnless(sys.platform.startswith("linux") and shutil.which("gdb"),
                         "requires Linux and GDB")
    def test_real_debugger(self):
        env = dict(os.environ, FD_TEST_ALLOW_PTRACE="1")
        result = subprocess.run([fixture], env=env, stdout=subprocess.PIPE,
                                stderr=subprocess.STDOUT, universal_newlines=True, timeout=25)
        if result.returncode == 2 or "ptrace: Operation not permitted" in result.stdout:
            self.skipTest("debugger attachment is not permitted")
        self.assertEqual(result.returncode, 1)
        self.assertGreaterEqual(result.stdout.count("Thread "), 2)
        self.assertIn("signal_catch", result.stdout)
        self.assertIn("The timeout (1 sec) was reached", result.stdout)


if __name__ == "__main__":
    unittest.main()
