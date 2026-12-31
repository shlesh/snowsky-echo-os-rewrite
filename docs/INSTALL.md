# Install it on a SNOWSKY ECHO

> **An early version, tried on one player so far.** You do this at your own risk. FiiO's own firmware stays on the player as
> a second copy, and the way back is one command, [below](#the-way-back).
>
> **Bluetooth is currently broken:** headphones connect, but there is no sound in them. Use the headphone socket.

Only for the **SNOWSKY ECHO**, the one with the 480 x 222 screen. **Never put it on an Echo Mini.**

## What you need

- the player with FiiO's own firmware on it (tried with V3.0.0), and its USB cable
- a computer with Windows
- [Python 3](https://www.python.org/downloads/): the normal installer, with "Add python.exe to PATH" ticked
- [Zadig](https://zadig.akeo.ie/), for the USB driver
- `snowsky-echo-os-...-player.zip` from the [releases](https://github.com/shlesh/snowsky-echo-os-rewrite/releases), unpacked
  into a folder

Your music, your card and FiiO's settings are not touched. All of this is needed only once:
[newer versions](#a-newer-version) are just copied onto the player.

## 1. Rescue mode

The player's chip has a loader of its own that works whatever firmware is installed. To get there:

1. Take the card out, unplug the cable, and press the reset button.
2. Hold **all buttons except Power** and plug the player into the computer. Let go after about 5 seconds.

The screen stays black. That is right. To leave rescue mode: unplug, press reset, hold Power.

## 2. The driver (only once)

1. With the player in rescue mode start Zadig and choose **Options > List All Devices**.
2. Choose the device with the USB ID **2207 262D**. Its name can be "Unknown Device #1". Take no other one: the driver of
   whatever is chosen there gets replaced.
3. Choose **WinUSB** as the new driver and click **Install Driver**.

## 3. A backup (only once)

Open the folder, click into its address bar, type `powershell` and press Enter. Then, with the player in rescue mode:

    python rescue_read.py report.txt backup.bin

Keep `backup.bin` for yourself. It has FiiO's firmware and your settings in it, so do not publish it.

## 4. Install

    python rescue_write.py try ECHO_OS.IMG

It asks you to type a word first. It writes to the first of the player's two firmware copies, reads it back, and checks that the
second copy, FiiO's, is whole and did not change. It refuses everything that is not this firmware.

When it says "ready": unplug the player, press reset, and hold Power until Home appears.

## The way back

In rescue mode:

    python rescue_write.py back

This copies FiiO's firmware from the second copy over the first and compares the two.

**If the player does not start**, hold all buttons except Power while plugging it in, and use the same command. In its first
minute the firmware goes into rescue mode by itself when something hangs.

## A newer version

From 0.1.52 on, without rescue mode, Zadig or Python:

1. Download `ECHO_OS.IMG` from the [releases](https://github.com/shlesh/snowsky-echo-os-rewrite/releases).
2. Copy it onto the player or its card, next to the folders, not into one. The name has to stay `ECHO_OS.IMG`.
3. Eject the player on the computer, or switch it off and on again if the file came another way.

The player checks the whole file, installs it with a bar on the screen, and restarts, or asks you to switch it on again. Then it
says that the new version is installed and deletes the file. A damaged or wrong file is refused and nothing is changed. Below
about a fifth of the battery it asks for the cable first.

It only ever writes the first of the two firmware copies, never FiiO's. If the power fails in the second or two in which the first
copy is written, the player should start with FiiO's firmware; then install as in step 4.

**This was tried in software only so far**, with the power failing after every single write. If the screen stays black for more
than 10 seconds after an update: press the reset button and hold Power.

**From 0.1.51 or older** install once more as in step 4. There is a shorter way into rescue mode with this firmware on the player:
switch it off, hold **Volume -** and **Power** for about 4 seconds until it says so, then plug in the cable.

## What works

What was seen on a real player, and what was not looked at yet: [ECHO.md](ECHO.md#seen-on-a-real-echo). Every release's file also
has to pass its tests on a player in software first: starting, music, card, settings, USB disk, a crash, a hang and broken
storage.

If something is wrong, please open an [issue](https://github.com/shlesh/snowsky-echo-os-rewrite/issues). `ECHOLOG.TXT` on the
player's internal storage says what happened, but it can have song names and the address of your headphones in it: look through it
before you post it.
