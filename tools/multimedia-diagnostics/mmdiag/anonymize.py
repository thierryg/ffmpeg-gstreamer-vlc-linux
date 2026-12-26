"""Remove values that identify a machine or a person. On by default."""

import getpass
import platform
import re

KEYS = {"serial": "SERIAL", "mac": "MAC", "uuid": "UUID", "hostname": "HOST"}
KEEP = {"libraries", "version", "kernel"}  # version numbers look like addresses


# BOOK:anon
def anonymize(rep):
    host, user = platform.node(), getpass.getuser()
    secrets = set()

    def find(x):
        if isinstance(x, dict):
            for k, v in x.items():
                if k in KEYS and isinstance(v, str) and len(v) > 3:
                    secrets.add((v, KEYS[k]))
                find(v)
        elif isinstance(x, list):
            for v in x:
                find(v)

    def clean(s):
        for v, name in sorted(secrets, key=lambda t: -len(t[0])):
            s = s.replace(v, name)
        s = re.sub(
            r"\b(?:[0-9A-Fa-f]{2}[:_]){5}[0-9A-Fa-f]{2}\b", "MAC", s
        )  # also Bluetooth nodes
        s = re.sub(r"GPU-[0-9a-f-]{36}", "UUID", s)
        s = re.sub(
            r"(?<![\w.:-])(?!127\.|0\.|255\.)\d{1,3}(?:\.\d{1,3}){3}(?![\w.-])", "ADDRESS", s
        )
        for v, name in ((host, "HOST"), (user, "USER")):
            if len(v) > 2:
                s = re.sub(rf"(?<!\w){re.escape(v)}(?!\w)", name, s)
        return re.sub(r"/home/[^/\s\"']+", "/home/USER", s)

    def walk(x):
        if isinstance(x, dict):
            return {k: v if k in KEEP else walk(v) for k, v in x.items()}
        if isinstance(x, list):
            return [walk(v) for v in x]
        return clean(x) if isinstance(x, str) else x

    find(rep)
    return {**walk(rep), "anonymized": True}
# BOOK:end
