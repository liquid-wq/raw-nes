# RAW-NES

English | [Deutsch](README.de.md)

**[Project page and downloads &rarr;](https://raw-tools.de/raw-nes/)**

RetroAchievements on a real NES, over USB from an EverDrive N8 PRO.
No emulator involved.

![RAW-NES in action](docs/rawnes_uebersicht.gif)

Custom FPGA cores on the EverDrive follow the NES CPU and keep track of the
console's RAM. RAW-NES reads those values over USB, evaluates the
RetroAchievements condition sets on the PC, and unlocks achievements while
you play on original hardware.

---

## What's new in 3.3.0

* **Preparations for a possible Hardcore mode.** RAW-NES notices when a
  savestate is loaded and starts all achievement counters over.
* **Your RetroAchievements profile shows what you are doing.** While you play, RetroAchievements
  shows the status text of the game, for example where you are and what you
  carry.
* **New FPGA cores.** Set them up once: leave the console in the EverDrive
  menu and choose Options &rarr; Set up FPGA mappers.

Whether Hardcore will be available is up to RetroAchievements. Until then,
unlocks are recorded as softcore.

## 3.2.1

* **Improved achievement engine.**

## 3.2.0

* **Achievement popups right in the NES picture.** Your unlocks now appear in
  the game picture itself, on any TV and without an extra device. When a game
  starts, a short note shows its name and your progress.
* **Your choice.** Show popups in the NES picture, via an OSSC with RAW-BEAM,
  or turn them off. RAW-NES asks once at the first start, and you can change
  it at any time under Options &rarr; Popup.
* **Setup over USB.** The SD card stays in the EverDrive while RAW-NES sets up
  the FPGA cores. Your original files are backed up first and can be restored
  from the Options menu. A card reader works as well.

The popup in the NES picture needs the FPGA cores of this version. RAW-NES
offers to set them up when you choose it.

## 3.1.1

* **Update with one click.** From now on, new versions can be installed from
  within the program.

## 3.1.0

* **Popups via the OSSC with [RAW-BEAM](https://raw-tools.de/raw-beam/).**
  With an OSSC running RAW-BEAM and a USB-Blaster on its JTAG port, your
  achievements also appear right in the OSSC picture while you play. Turn it
  on under Options &rarr; Popup &rarr; "Via the OSSC (RAW-BEAM)".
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
* Optional, for popups via the OSSC: an OSSC with the
  [RAW-BEAM](https://raw-tools.de/raw-beam/) firmware and a USB-Blaster
  on its JTAG port (driver libusb-win32, e.g. installed with Zadig)

---

## Getting started

1. Download the release and unpack it.
2. Connect the EverDrive to the PC by USB, switch the console on and leave it
   in the EverDrive menu.
3. Start `raw-nes.exe`. The first-run setup asks for your language and
   installs the FPGA cores onto the SD card in the EverDrive.
4. Switch the console off and on once, then log in to RetroAchievements.
5. Start a game from the EverDrive menu. RAW-NES detects it and starts
   monitoring.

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
