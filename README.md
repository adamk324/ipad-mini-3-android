# Android 12 on the iPad mini 3: build scripts

Work in progress. **Android does not run on the iPad yet.** This repository only builds two
parts for it, for the iPad mini 3 Wi-Fi (iPad4,7, J85m, Apple A7):

- **`kernel/`**: settings on top of [Orchard's Linux](https://github.com/OrchardLinux/linux),
  so that it can run Android: Binder (the version in Rust), the old control groups, SELinux and
  the rest of Google's list. After the build it starts in QEMU, where `bindertest.c` lets two
  programs talk through Binder.
- **`graphics/`**: [Orchard's Mesa](https://github.com/OrchardLinux/mesa) for Android 12L with the
  NDK: the Vulkan driver for the PowerVR G6430, and OpenGL ES through Zink or in software.
  It compiles; it has not drawn anything on the iPad yet.

Both workflows only start by hand. The exact source commit is in each workflow (`LINUX`, `MESA`).
All the hard work on the drivers is Orchard's and Mesa's. This is not an official project of
Orchard, Google or Apple.
