"""Read JSON Lines from the C watcher without blocking Tkinter."""
import json
import os
import queue
import subprocess
import threading
from pathlib import Path


class BackendBridge:
    def __init__(self, executable=None):
        self.root = Path(__file__).resolve().parent.parent
        self.executable = Path(executable or self.root / 'build/watcher').resolve()
        self.messages = queue.Queue()
        self.process = None
        self.worker = None
        self.stopping = False

    def start(self, directory):
        if self.process is not None:
            raise RuntimeError('Previous session has not finished')
        if not str(directory).strip():
            raise ValueError("Select a valid directory")
        directory = Path(directory).expanduser().resolve()
        if not directory.is_dir():
            raise ValueError('Select a valid directory')
        if not os.access(directory, os.R_OK | os.X_OK):
            raise PermissionError('Cannot access directory')
        self.stopping = False
        self.process = subprocess.Popen(
            [str(self.executable), str(directory)], cwd=self.root,
            stdout=subprocess.PIPE, stderr=subprocess.PIPE,
            text=True, encoding='utf-8', errors='replace', bufsize=1)
        self.worker = threading.Thread(target=self._read, args=(self.process,), daemon=True)
        self.worker.start()

    def _read(self, process):
        def diagnostics():
            with process.stderr:
                for line in process.stderr:
                    self.messages.put({'type': 'diagnostic', 'message': line.rstrip()})
        stderr_worker = threading.Thread(target=diagnostics, daemon=True)
        stderr_worker.start()
        try:
            with process.stdout:
                for line in process.stdout:
                    try:
                        msg = json.loads(line)
                        if not isinstance(msg, dict):
                            raise ValueError('Expected JSON object')
                        kind = msg.get('type')
                        fields = {'event': ('event', 'filename', 'path', 'timestamp'),
                                  'status': ('status',), 'error': ('code', 'message')}
                        if kind not in fields or any(not isinstance(msg.get(k), str) for k in fields[kind]):
                            raise ValueError('Invalid protocol fields')
                        if kind == 'status' and msg['status'] not in ('ACTIVE', 'STOPPED'):
                            raise ValueError('Unknown status')
                        self.messages.put(msg)
                    except (ValueError, TypeError) as exc:
                        self.messages.put({'type': 'error', 'code': 'INVALID_MESSAGE', 'message': str(exc)})
        finally:
            code = process.wait()
            stderr_worker.join()
            self.messages.put({'type': 'exit', 'returncode': code})

    def stop(self):
        process = self.process
        if process is None or self.stopping:
            return
        self.stopping = True
        def terminate():
            try:
                process.terminate()
                process.wait(timeout=3)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()
            except ProcessLookupError:
                pass
        threading.Thread(target=terminate, daemon=True).start()

    def acknowledge_exit(self):
        """Call on the GUI thread after consuming the exit message."""
        self.process = None
        self.stopping = False
