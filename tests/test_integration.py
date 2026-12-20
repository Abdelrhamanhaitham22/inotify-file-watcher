import json
import os
import queue
import signal
import sys
import tempfile
import time
import unittest
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'frontend'))
from backend_bridge import BackendBridge

class Integration(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.folder = Path(self.tmp.name)
        self.bridge = BackendBridge()
    def tearDown(self):
        p = self.bridge.process
        if p is not None and p.poll() is None:
            p.kill(); p.wait()
        if self.bridge.worker:
            self.bridge.worker.join(timeout=3)
        self.tmp.cleanup()
    def receive(self, predicate):
        deadline = time.monotonic() + 5
        while time.monotonic() < deadline:
            m = self.bridge.messages.get(timeout=max(.01, deadline-time.monotonic()))
            if predicate(m): return m
        self.fail('Expected message not received')
    def start(self):
        self.bridge.start(self.folder)
        self.receive(lambda m: m.get('status') == 'ACTIVE')
    def stop(self):
        self.bridge.stop()
        self.receive(lambda m: m.get('status') == 'STOPPED')
        m = self.receive(lambda m: m['type'] == 'exit')
        self.assertEqual(m['returncode'], 0)
        self.bridge.acknowledge_exit()
    def test_real_events_and_restart(self):
        self.start()
        f = self.folder / 'my "file".txt'
        f.touch()
        self.receive(lambda m: m.get('event') == 'CREATED' and m['filename'] == f.name)
        f.write_text('hello')
        self.receive(lambda m: m.get('event') == 'MODIFIED' and m['path'] == str(f))
        f.unlink()
        self.receive(lambda m: m.get('event') == 'DELETED')
        self.stop()
        self.assertIsNone(self.bridge.process)
        self.start(); self.stop()
        logs = [json.loads(x) for x in (ROOT/'logs/events.log').read_text().splitlines()]
        self.assertTrue(any(m['path'] == str(f) for m in logs))
    def test_invalid_directory(self):
        with self.assertRaises(ValueError): self.bridge.start(self.folder/'missing')
    def test_missing_executable(self):
        self.bridge = BackendBridge(self.folder/'missing')
        with self.assertRaises(FileNotFoundError): self.bridge.start(self.folder)
    def test_unexpected_exit(self):
        self.start(); self.bridge.process.kill()
        m = self.receive(lambda m: m['type'] == 'exit')
        self.assertEqual(m['returncode'], -signal.SIGKILL)
        self.assertFalse(self.bridge.stopping)
        self.bridge.acknowledge_exit(); self.start(); self.stop()
    def test_duplicate_start(self):
        self.start()
        with self.assertRaises(RuntimeError): self.bridge.start(self.folder)
        self.stop()
    def test_removed_directory(self):
        self.start(); self.folder.rmdir()
        self.receive(lambda m: m.get('code') == 'DIR_REMOVED')
        self.assertEqual(self.receive(lambda m: m['type']=='exit')['returncode'], 1)
