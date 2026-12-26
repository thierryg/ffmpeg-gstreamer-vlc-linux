"""Safe execution of external commands: argument vectors only, time limit, no shell, no root."""

import os
import shutil
import subprocess
import time
from pathlib import Path


# BOOK:runner
class Runner:
    """Runs commands and remembers what happened, so that the report can explain gaps."""

    def __init__(self, timeout=10, disabled=()):
        self.timeout, self.disabled, self.log = timeout, set(disabled), []
        self.env = {
            **os.environ,
            "LC_ALL": "C",
            "GST_DEBUG_NO_COLOR": "1",
            "AV_LOG_FORCE_NOCOLOR": "1",
        }

    def run(self, *argv, timeout=None, merge=False):
        """Return standard output, or "" when the command is missing or takes too long."""
        rec = {"argv": list(argv), "status": "ok", "rc": None, "seconds": 0.0}
        self.log.append(rec)
        if argv[0] in self.disabled:
            rec["status"] = "disabled"
            return ""
        if not shutil.which(argv[0]):
            rec["status"] = "missing"
            return ""
        t0 = time.monotonic()
        try:
            p = subprocess.run(
                argv,
                stdin=subprocess.DEVNULL,
                stdout=subprocess.PIPE,
                stderr=subprocess.STDOUT if merge else subprocess.PIPE,
                env=self.env,
                timeout=timeout or self.timeout,
                text=True,
                errors="replace",
            )
        except subprocess.TimeoutExpired:
            rec["status"] = "timeout"
            return ""
        except OSError as e:
            rec.update(status="error", error=str(e))
            return ""
        finally:
            rec["seconds"] = round(time.monotonic() - t0, 2)
        rec["rc"] = p.returncode
        if p.returncode:
            err = ((p.stdout if merge else p.stderr) or "").strip()
            denied = "permission denied" in err.lower() or "not permitted" in err.lower()
            rec.update(status="denied" if denied else "error", error=err[:600])
        return p.stdout
# BOOK:end


def read(path, default=""):
    """One small text file of sysfs or procfs."""
    try:
        return Path(path).read_text(errors="replace").strip("\0\n ")
    except OSError:
        return default


def link_name(path):
    """Last component of the target of a symbolic link: driver, subsystem, module."""
    try:
        return os.path.basename(os.readlink(path))
    except OSError:
        return ""
