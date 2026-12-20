import csv
import tkinter as tk
from tkinter import ttk, filedialog, messagebox
from queue import Empty
from backend_bridge import BackendBridge
import sys

# Row background colors per event type
EVENT_COLORS = {
    "CREATED": "#b7f0b1",   # green
    "MODIFIED": "#e3f8e0",  # lighter green
    "DELETED": "#f5b7b1",   # red
}


class WatcherApp(tk.Tk):
    def __init__(self):
        super().__init__()
        self.title("Inotify File Watcher")
        self.geometry("1050x550")

        self.dir_var = tk.StringVar()
        self.status_var = tk.StringVar(value="Idle")
        self.filter_var = tk.StringVar(value="All")
        self.search_var = tk.StringVar()
        self.counts = {"CREATED": 0, "MODIFIED": 0, "DELETED": 0}
        self.all_events = []  # every event received, oldest first

        self.bridge = BackendBridge()
        self.closing = False
        self.start_deadline = None
        self.failed = False
        self.build_top_bar()
        self.build_stats()
        self.build_filter_bar()
        self.build_table()

        self.filter_var.trace_add("write", lambda *a: self.refresh_table())
        self.search_var.trace_add("write", lambda *a: self.refresh_table())
        self.protocol("WM_DELETE_WINDOW", self.close_app)
        self.after(50, self.poll_backend)

    def build_top_bar(self):
        frame = ttk.Frame(self, padding=10)
        frame.pack(fill="x")

        ttk.Label(frame, text="Directory:").pack(side="left")
        ttk.Entry(frame, textvariable=self.dir_var, width=50).pack(side="left", padx=5)
        ttk.Button(frame, text="Browse", command=self.browse).pack(side="left")
        self.start_btn = ttk.Button(frame, text="Start", command=self.start_monitoring)
        self.start_btn.pack(side="left", padx=5)
        self.stop_btn = ttk.Button(frame, text="Stop", state="disabled", command=self.stop_monitoring)
        self.stop_btn.pack(side="left")

        ttk.Label(frame, text="Status:").pack(side="left", padx=(15, 0))
        ttk.Label(frame, textvariable=self.status_var).pack(side="left", padx=5)

    def build_stats(self):
        frame = ttk.Frame(self, padding=(10, 0, 10, 5))
        frame.pack(fill="x")
        self.stat_vars = {}
        for key in ("Created", "Modified", "Deleted", "Total"):
            var = tk.StringVar(value=f"{key}: 0")
            ttk.Label(frame, textvariable=var, relief="groove", padding=8).pack(side="left", padx=5)
            self.stat_vars[key] = var

    def build_filter_bar(self):
        frame = ttk.Frame(self, padding=(10, 0, 10, 5))
        frame.pack(fill="x")

        ttk.Label(frame, text="Filter:").pack(side="left")
        ttk.Combobox(frame, textvariable=self.filter_var, state="readonly", width=10,
                     values=["All", "Created", "Modified", "Deleted"]).pack(side="left", padx=5)

        ttk.Label(frame, text="Search:").pack(side="left", padx=(15, 0))
        ttk.Entry(frame, textvariable=self.search_var, width=25).pack(side="left", padx=5)

        ttk.Button(frame, text="Clear", command=self.clear_events).pack(side="left", padx=(10, 0))
        ttk.Button(frame, text="Export", command=self.export_events).pack(side="left", padx=5)



    def build_table(self):
        frame = ttk.Frame(self, padding=(10, 0, 10, 10))
        frame.pack(fill="both", expand=True)

        cols = ("timestamp", "event", "filename")
        self.tree = ttk.Treeview(frame, columns=cols, show="headings")
        self.tree.heading("timestamp", text="Timestamp")
        self.tree.heading("event", text="Event")
        self.tree.heading("filename", text="Filename")
        self.tree.column("timestamp", width=220)
        self.tree.column("event", width=120)
        self.tree.column("filename", width=350)

        for name, color in EVENT_COLORS.items():
            self.tree.tag_configure(name, background=color)

        scroll = ttk.Scrollbar(frame, orient="vertical", command=self.tree.yview)
        self.tree.configure(yscrollcommand=scroll.set)

        self.tree.pack(side="left", fill="both", expand=True)
        scroll.pack(side="right", fill="y")

    def matches(self, event_row):
        _, event, filename, _ = event_row
        flt = self.filter_var.get()
        if flt != "All" and event.upper() != flt.upper():
            return False
        text = self.search_var.get().strip().lower()
        if text and text not in filename.lower():
            return False
        return True

    def insert_row(self, row):
        """Insert one row at the top, colored by its event type."""
        self.tree.insert("", 0, values=row[:3], tags=(row[1].upper(),))

    def refresh_table(self):
        self.tree.delete(*self.tree.get_children())
        for row in self.all_events:  # oldest first, so newest ends up on top
            if self.matches(row):
                self.insert_row(row)

    def add_event(self, timestamp, event, filename, path=""):
        """The real backend bridge will call this for every event."""
        row = (timestamp, event, filename, path)
        self.all_events.append(row)
        if event in self.counts:
            self.counts[event] += 1
        self.update_stats()
        if self.matches(row):
            self.insert_row(row)

    def update_stats(self):
        total = sum(self.counts.values())
        self.stat_vars["Created"].set(f"Created: {self.counts['CREATED']}")
        self.stat_vars["Modified"].set(f"Modified: {self.counts['MODIFIED']}")
        self.stat_vars["Deleted"].set(f"Deleted: {self.counts['DELETED']}")
        self.stat_vars["Total"].set(f"Total: {total}")

    def clear_events(self):
        # Clears the displayed history only; counters stay (per the PRD)
        self.all_events.clear()
        self.tree.delete(*self.tree.get_children())

    def export_events(self):
        if not self.all_events:
            messagebox.showinfo("Export", "There are no events to export.")
            return
        path = filedialog.asksaveasfilename(
            defaultextension=".csv",
            filetypes=[("CSV file", "*.csv"), ("Text file", "*.txt")],
        )
        if not path:  # user cancelled
            return
        try:
            with open(path, "w", newline="", encoding="utf-8") as f:
                if path.lower().endswith(".txt"):
                    for ts, ev, name, path in self.all_events:
                        f.write(f"{ts}  {ev}  {name}  {path}\n")
                else:
                    writer = csv.writer(f)
                    writer.writerow(["timestamp", "event", "filename", "path"])
                    writer.writerows(self.all_events)
            messagebox.showinfo("Export", "Events exported successfully.")
        except OSError as e:
            messagebox.showerror("Export failed", f"Could not save the file:\n{e}")

    def browse(self):
        path = filedialog.askdirectory()
        if path:
            self.dir_var.set(path)

    def start_monitoring(self):
        if not self.dir_var.get().strip():
            messagebox.showerror("Error", "Please select a directory first.")
            return
        try:
            self.bridge.start(self.dir_var.get())
        except (OSError, ValueError, RuntimeError) as exc:
            self.status_var.set("Error")
            messagebox.showerror("Backend", str(exc))
            return
        self.failed = False
        self.status_var.set("Starting")
        self.start_btn.config(state="disabled")
        self.stop_btn.config(state="normal")
        self.start_deadline = self.after(5000, self.start_timeout)

    def cancel_deadline(self):
        if self.start_deadline is not None:
            self.after_cancel(self.start_deadline)
            self.start_deadline = None

    def start_timeout(self):
        self.start_deadline = None
        self.failed = True
        self.stop_monitoring()
        messagebox.showerror("Backend", "No ACTIVE JSON message received within 5 seconds.")

    def stop_monitoring(self):
        self.cancel_deadline()
        self.status_var.set("Stopping")
        self.stop_btn.config(state="disabled")
        self.bridge.stop()

    def poll_backend(self):
        for _ in range(200):
            try:
                msg = self.bridge.messages.get_nowait()
            except Empty:
                break
            kind = msg["type"]
            if kind == "event" and not self.closing:
                self.add_event(msg["timestamp"], msg["event"], msg["filename"], msg["path"])
            elif kind == "status" and msg["status"] == "ACTIVE" and not self.bridge.stopping:
                self.cancel_deadline()
                self.status_var.set("Active")
            elif kind == "error":
                print(msg["code"], msg["message"], file=sys.stderr)
                if not self.closing:
                    messagebox.showwarning("Backend", msg["code"] + ": " + msg["message"])
            elif kind == "diagnostic":
                print(msg["message"], file=sys.stderr)
            elif kind == "exit":
                self.cancel_deadline()
                expected = self.bridge.stopping
                code = msg["returncode"]
                self.bridge.acknowledge_exit()
                if self.closing:
                    self.destroy()
                    return
                failed = self.failed or not expected or code != 0
                self.status_var.set("Error" if failed else "Stopped")
                self.start_btn.config(state="normal")
                self.stop_btn.config(state="disabled")
                if failed:
                    messagebox.showerror("Backend", f"Backend exited (code {code}).")
        self.after(50, self.poll_backend)

    def close_app(self):
        self.closing = True
        if self.bridge.process is None:
            self.destroy()
        else:
            self.stop_monitoring()


if __name__ == "__main__":
    app = WatcherApp()
    app.mainloop()