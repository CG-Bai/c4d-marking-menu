"""Temporary startup probe; excluded from the installable package."""
import runpy
from pathlib import Path
import c4d


class Probe(c4d.plugins.MessageData):
    def __init__(self):
        self.done = False

    def GetTimer(self):
        return 0 if self.done else 1500

    def CoreMessage(self, message_id, container):
        if message_id != c4d.MSG_TIMER or self.done:
            return True
        self.done = True
        runpy.run_path(str(Path(__file__).resolve().parents[2] / "tools" / "probe_c4d.py"))
        return True


if __name__ == "__main__":
    c4d.plugins.RegisterMessagePlugin(1000004, "Marking Menu Runtime Probe", 0, Probe())
