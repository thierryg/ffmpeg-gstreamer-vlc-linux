#!/usr/bin/env python3
"""Classify the installed plug-ins by module: number of plug-ins, elements, licenses, ranks.

    classify.py            table by module
    classify.py list       plug-ins of each module, with the number of elements
    classify.py rank KLASS decoders, encoders, sinks... in the order of autoplugging
"""
import collections
import sys

import gi
gi.require_version("Gst", "1.0")
from gi.repository import Gst

Gst.init(None)
registry = Gst.Registry.get()


# BOOK:modules
def modules():
    """{source module: [(plug-in, [element factories])]}: "source" is written by the build."""
    out = collections.defaultdict(list)
    for plugin in registry.get_plugin_list():
        features = registry.get_feature_list_by_plugin(plugin.get_name())
        elements = [f for f in features if isinstance(f, Gst.ElementFactory)]
        out[plugin.get_source()].append((plugin, elements))
    return out
# BOOK:end


def table():
    print("| Module | Plug-ins | Elements | Rank > none | Licenses |\n|---|---|---|---|---|")
    for source, items in sorted(modules().items()):
        elements = [e for _, es in items for e in es]
        lic = collections.Counter(p.get_license() for p, _ in items)
        print(f"| `{source}` | {len(items)} | {len(elements)} | "
              f"{sum(e.get_rank() > 0 for e in elements)} | "
              f"{', '.join(f'{k} ({v})' for k, v in lic.most_common())} |")


def listing():
    for source, items in sorted(modules().items()):
        names = sorted(f"{p.get_name()} ({len(e)})" for p, e in items)
        print(f"{source}: {', '.join(names)}\n")


def rank(klass):
    found = [(f.get_rank(), f.get_name(), f.get_plugin().get_source())
             for f in registry.get_feature_list(Gst.ElementFactory)
             if klass.lower() in f.get_metadata("klass").lower() and f.get_rank() > 0]
    for r, name, source in sorted(found, key=lambda x: (-x[0], x[1])):
        print(f"{r:4} {name:28} {source}")


if __name__ == "__main__":
    a = sys.argv[1:]
    listing() if a[:1] == ["list"] else rank(a[1]) if a[:1] == ["rank"] else table()
