#!/usr/bin/env python3
"""Our small changes to Orchard's Linux, for Android. Usage: patch.py LINUX"""
import pathlib, sys

top = pathlib.Path(sys.argv[1])


def change(path, old, new):
    f = top / path
    s = f.read_text(encoding="utf8")
    assert s.count(old) == 1, (path, old, s.count(old))
    f.write_text(s.replace(old, new), encoding="utf8")


# The A7's display pipe. Android's pictures always have an alpha channel; with one opaque layer
# it means nothing, and the bytes are the same.
change("drivers/gpu/drm/adbe/adbe_h4.c", "static const u32 h4_formats[] = {\n\tDRM_FORMAT_XRGB8888,\n", "static const u32 h4_formats[] = {\n\tDRM_FORMAT_XRGB8888,\n\tDRM_FORMAT_ARGB8888,\n")
