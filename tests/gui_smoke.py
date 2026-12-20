"""Run with xvfb-run -a python3 tests/gui_smoke.py or a desktop display."""
import sys, tempfile, time
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'frontend'))
from gui import WatcherApp
app = WatcherApp()
def until(predicate):
    end=time.monotonic()+6
    while time.monotonic()<end:
        app.update()
        if predicate(): return
        time.sleep(.02)
    raise AssertionError('GUI condition timed out')
with tempfile.TemporaryDirectory() as folder:
    app.dir_var.set(folder); app.start_monitoring()
    until(lambda: app.status_var.get()=='Active')
    f=Path(folder)/'gui file.txt'; f.touch()
    until(lambda: app.counts['CREATED']>=1)
    f.write_text('hello'); until(lambda: app.counts['MODIFIED']>=1)
    f.unlink(); until(lambda: app.counts['DELETED']>=1)
    app.filter_var.set('Created'); assert len(app.tree.get_children())==1
    app.search_var.set('no match'); assert len(app.tree.get_children())==0
    app.stop_monitoring(); until(lambda: app.status_var.get()=='Stopped')
    assert app.bridge.process is None
    app.start_monitoring(); until(lambda: app.status_var.get()=='Active')
    child=app.bridge.process; app.close_app()
    until(lambda: app.bridge.process is None)
    assert child.poll()==0
print('GUI smoke test passed')
