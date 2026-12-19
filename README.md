# Inotify File Watcher

A Linux file monitoring application with a C backend and a Python Tkinter desktop interface. The backend uses the Linux inotify API to detect file creation, modification and deletion. It sends JSON Lines to the frontend, which displays events and updates live counters.

## Features

- Real-time file creation, modification and deletion events
- Tkinter interface with directory selection, Start and Stop controls
- Event history, counters, type filtering and filename search
- CSV and text export
- Append-only JSON event logging
- Background readers and a thread-safe queue for responsive GUI updates
- Automated integration tests for the C backend and Python bridge

## Requirements

- Linux with inotify support, such as Ubuntu
- C compiler and Make
- Python 3 with Tkinter
- A graphical desktop session to run the GUI

On Ubuntu, install the dependencies with

```bash
sudo apt update
sudo apt install build-essential python3 python3-tk
```

## Quick Start

Run these commands from the project root, where the Makefile is located.

```bash
make
make test
mkdir -p ~/inotify_demo
python3 frontend/gui.py
```

The build produces `build/watcher`. The test command runs the automated integration suite.

In the GUI, browse to `inotify_demo` in your home directory and click **Start**. Wait for the status to become **Active**.

Open a second terminal and run

```bash
cd ~/inotify_demo
touch ta_demo.txt
echo "Hello TA" >> ta_demo.txt
rm ta_demo.txt
```

The GUI should show CREATED, MODIFIED and DELETED events. Some operations may generate multiple modification events. Click **Stop** to end monitoring. Click **Start** to resume.

Use a fresh demo directory if `ta_demo.txt` already exists. The remove command deletes that file.

## Run the Backend Directly

After building, run

```bash
./build/watcher ~/inotify_demo
```

The backend writes JSON messages to standard output. Press **Ctrl+C** to stop it.

Example messages

```json
{"type":"status","status":"ACTIVE"}
{"type":"event","event":"CREATED","filename":"example.txt","path":"/home/user/inotify_demo/example.txt","timestamp":"2026-12-10T16:30:00+02:00"}
{"type":"status","status":"STOPPED"}
```

The CLI also supports `--no-log`, `--log FILE` and `--help`. For example

```bash
./build/watcher --no-log ~/inotify_demo
```

## Architecture

```mermaid
flowchart TD
    A[Linux inotify] --> B[C watcher and event parser]
    B --> C[JSON Lines on stdout]
    C --> D[Python backend bridge]
    D --> E[Thread-safe queue]
    E --> F[Tkinter main thread]
    B --> G[JSON event log]
```

1. The C watcher registers an inotify watch and reads kernel events.
2. The event parser constructs event records with a type, filename, path and timestamp.
3. The output module emits one JSON object per line and flushes standard output.
4. The Python bridge launches the backend as a subprocess and reads its output in a background thread.
5. The GUI polls the queue using Tkinter's `after()` method and updates widgets on the main thread.
6. Stop and window close request backend termination. The bridge can force termination if graceful shutdown times out.

## Project Layout

```text
Final_Project/
├── backend/
│   ├── main.c
│   ├── watcher.c / watcher.h
│   ├── events.c / events.h
│   ├── cli.c / cli.h
│   ├── logger.c / logger.h
│   └── output.c / output.h
├── frontend/
│   ├── gui.py
│   └── backend_bridge.py
├── tests/
│   ├── test_integration.py
│   └── gui_smoke.py
├── docs/
├── extras/
├── Makefile
└── README.md
```

The folder name can differ on your computer. Run commands from the directory containing the Makefile.

## Module Responsibilities

| Module | Responsibility |
| --- | --- |
| `watcher.c` | Set up inotify, wait for events and release resources |
| `events.c` | Parse kernel event records and construct file event data |
| `logger.c` | Append event records to the log |
| `cli.c` | Parse arguments and validate the watched directory |
| `output.c` | Serialize protocol messages as JSON |
| `main.c` | Coordinate startup, signals and shutdown |
| `backend_bridge.py` | Manage the subprocess, parse messages and queue them for the GUI |
| `gui.py` | Display events, controls, counters, filters and exports |
| `tests/` | Exercise backend and frontend integration |

## Communication Protocol

Messages have a `type` field. Each message occupies one line.

| Type | Fields |
| --- | --- |
| `status` | `status` with ACTIVE or STOPPED |
| `event` | `event`, `filename`, `path`, `timestamp` |
| `error` | `code`, `message` |

The GUI consumes messages through the bridge's thread-safe queue. Backend diagnostics go to standard error.

## Logging and Export

By default, events are appended to `logs/events.log` relative to the project working directory. Inspect the latest records with

```bash
tail -n 10 logs/events.log
```

Keep the log and export destination outside the watched directory to avoid generating additional file events. Use the GUI Export control to save the displayed event history in CSV or text format.

## Testing

Run the integration suite

```bash
make test
```

The suite covers real file events, restart, duplicate starts, invalid directories, missing executables, directory removal and unexpected backend exit.

Run the GUI smoke test in a desktop session

```bash
python3 tests/gui_smoke.py
```

The GUI smoke test exercises event display, filtering, stopping, restarting and closing. Test results depend on the local Linux environment.

## Scope and Limitations

- The application targets Linux. Native Windows and macOS do not provide Linux inotify.
- The integrated version watches the selected directory. Recursive monitoring and rename tracking are not enabled.
- The optional recursive watch-table work is preserved in `extras/` for future integration.
- Test on a local Linux filesystem. VMware shared folders may behave differently for filesystem notifications.
- Non-UTF-8 filenames may not round-trip through the JSON and GUI interface.

## Troubleshooting

| Problem | What to check |
| --- | --- |
| `make` is missing | Install `build-essential` |
| `No module named tkinter` | Install `python3-tk` |
| Backend executable not found | Run `make` from the project root |
| No file events appear | Confirm the GUI is Active and the selected directory is correct |
| Permission denied | Check read and search permissions on the directory |
| GUI cannot open a display | Run from the Ubuntu desktop session |

## Development and Contributions

Build and test changes before opening a pull request.

```bash
make clean
make
make test
```

Keep commits focused on actual changes. Include a short description of the change and the tests you ran in each pull request.

The project combines contributions across the inotify engine, event parsing, logging, CLI and JSON output, GUI, Python integration, testing and build documentation. Review the source and test results when preparing a demonstration.
