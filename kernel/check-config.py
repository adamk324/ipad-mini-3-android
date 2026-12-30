#!/usr/bin/env python3
"""Compares a Linux configuration with what Android asks for.

    check-config.py android-base.config KERNEL.config

android-base.config comes from https://android.googlesource.com/kernel/configs (s/android-5.10
for Android 12). KERNEL.config is best a complete .config. With a defconfig, "not mentioned"
can also mean that the kernel's default already fits.
"""
import re, sys


def read(path):
    c = {}
    for line in open(path, encoding="utf8"):
        if m := re.match(r"(CONFIG_\w+)=(.*)", line):
            c[m[1]] = m[2].strip()
        elif m := re.match(r"# (CONFIG_\w+) is not set", line):
            c[m[1]] = "n"
    return c


want, have = read(sys.argv[1]), read(sys.argv[2])
kinds = {"fits": [], "module instead of built in": [], "different": [], "not mentioned": []}
for k, v in sorted(want.items()):
    h = have.get(k)
    if h == v or (h is None and v == "n"):
        kinds["fits"].append(k)
    elif h is None:
        kinds["not mentioned"].append(f"{k}={v}")
    elif (v, h) == ("y", "m"):
        kinds["module instead of built in"].append(k)
    else:
        kinds["different"].append(f"{k}: wanted {v}, is {h}")
for name, l in kinds.items():
    print(f"{name}: {len(l)}")
    if name != "fits":
        print("".join(f"    {x}\n" for x in l), end="")
