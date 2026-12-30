# Android 12 on the iPad mini 3: build scripts

Work in progress. LineageOS 19.1 (Android 12) runs on an iPad mini 3 Wi-Fi (iPad4,7, J85m, Apple A7) with these
parts: display, touch, GPU, sound, Wi-Fi, Bluetooth and rotation work; cameras, microphone and sleep do not yet.
This repository builds the parts, not a whole system, and the finished files are under Releases:

- **`kernel/`**: settings on top of [Orchard's Linux](https://github.com/OrchardLinux/linux),
  so that it can run Android: Binder (the version in Rust), the old control groups, SELinux and
  the rest of Google's list. After the build it starts in QEMU, where `bindertest.c` lets two
  programs talk through Binder.
- **`graphics/`**: [Orchard's Mesa](https://github.com/OrchardLinux/mesa) for Android 12L with the
  NDK: the Vulkan driver for the PowerVR G6430, and OpenGL ES through Zink or in software.
  On the iPad, Android draws with it.

- **`overlay/`**: small resource packages, for the navigation buttons and see-through bars.

The kernel is under the GPL, version 2, Mesa mostly under the MIT licence. Every release names its exact
sources; the changes are in `kernel/patch.py` and `graphics/`. No Apple firmware is included.

The files are made for this one iPad model, come without any warranty, and are of little use alone.

The workflows only start by hand. The exact source commit is in each workflow (`LINUX`, `MESA`).
All the hard work on the drivers is Orchard's and Mesa's. This is not an official project of
Orchard, Google or Apple.
