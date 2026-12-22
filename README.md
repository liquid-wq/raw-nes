# RAW-NES

English | [Deutsch](README.de.md)

**[Project page and downloads &rarr;](https://liquid-wq.github.io/raw-nes/)**

RetroAchievements on a real NES, over USB from an EverDrive N8 PRO.
No emulator involved.

![RAW-NES in action](docs/rawnes_uebersicht.gif)

Custom FPGA cores on the EverDrive follow the NES CPU and keep track of the
console's RAM. RAW-NES reads those values over USB, evaluates the
RetroAchievements condition sets on the PC, and unlocks achievements while
you play on original hardware.

---

## What's new in 3.1.1

* **Update with one click.** From now on, new versions can be installed from
  within the program.
* **Improved achievement detection.** Some achievements that did not unlock
  before now unlock correctly.

## 3.1.0

* **Popups via the OSSC with [RAW-BEAM](https://liquid-wq.github.io/raw-beam/).**
  With an OSSC running RAW-BEAM and a USB-Blaster on its JTAG port, your
  achievements also appear right in the OSSC picture while you play. Turn it
  on under Options &rarr; Popup &rarr; "Enable popup via the OSSC (RAW-BEAM)".
* **Achievement list on the TV.** Press OK on the OSSC remote and the list of
  the current game opens on top of the picture. Scroll through it, open the
  details, BACK closes it.
* **Status in the picture.** The OSSC shows when the EverDrive is connected,
  when RAW-NES is waiting for a game and which game it has recognized.
* **Works with the EverDrive in-game menu.** Open and close it as you like.
  Leave a game with "Exit Game" and RAW-NES ends monitoring right away and
  picks up the next game you start.

## 3.0.0

* **One program file.** No installation, no runtime libraries. The FPGA
  cores are built in and set up onto the SD card from inside the program.
* **Exact game detection.** RAW-NES asks the EverDrive which file was
  started and identifies the game by its RetroAchievements hash. It always
  picks the right game on its own.
* **Every frame counts.** The new cores hand over the values of every single
  frame, so even the shortest events are caught and values from different
  frames are never mixed.
* **Safe unlocks.** Achievements are only evaluated while a game is
  actually running. Switching the console off or leaving a game never
  triggers anything.
* **Starts by itself.** RAW-NES connects to the EverDrive on its own and
  starts monitoring as soon as a game runs. The status line shows whether
  the console is off, in the EverDrive menu, or being monitored.
* **Seven languages:** English, German, Spanish, Portuguese (Brazil), French,
  Italian, Polish.

---

## Requirements

* NES or compatible console
* EverDrive N8 PRO with a USB cable to the PC
* Windows 64-bit
* A RetroAchievements account
* Optional, for popups on the TV: an OSSC with the
  [RAW-BEAM](https://liquid-wq.github.io/raw-beam/) firmware and a USB-Blaster
  on its JTAG port (driver libusb-win32, e.g. installed with Zadig)

---

## Getting started

1. Download the release and unpack it.
2. Start `raw-nes.exe`. The first-run setup asks for your language and
   installs the FPGA cores onto the EverDrive SD card.
3. Log in to RetroAchievements.
4. Put the SD card back into the EverDrive and start a game from the
   EverDrive menu. RAW-NES detects it and starts monitoring.

Supported mappers include NROM, UxROM, CNROM and AxROM, MMC1 and MMC3,
MMC5, the Konami VRC family and a number of further mappers.

Hardcore mode is planned but not active yet: unlocks are recorded as
softcore, and leaderboard entries are not submitted.

---

## Older versions

The Qt version (2.x) and the Python version are kept in
[`legacy/`](legacy/) for reference only. They are no longer maintained.
Please use the current version.

---

## Reporting bugs

GitHub Issues only, with the game name, the version, and the log from the
program window ("Copy log").

---

## License

Source-available, not open source. See [`LICENSE`](LICENSE). Third-party
components and their licenses are listed in
[`THIRD-PARTY-NOTICES.txt`](THIRD-PARTY-NOTICES.txt).

Built by Liqui.
