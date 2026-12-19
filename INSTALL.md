# Installing MeshQuest

This is for the **Muzi Works Base Duo + Super IO**. For the Base Uno + Super IO, use the `uno` build environment
instead of `duo`.

> Flashing replaces the companion firmware on the radio. Your MeshCore contacts and settings are normally kept,
> as long as you don't erase the flash. Make a note of anything important first.

## Option 1: ready-made firmware

The [`firmware/`](firmware/) folder holds the files for the latest build of `muzi_base_duo_superIO_meshquest`:

- **`.uf2`**: drag and drop. Put the board into bootloader mode (on most nRF52 boards, double-tap the reset
  button). If a USB drive appears on your computer, copy the `.uf2` onto it. The board reboots when it's done.
- **`.zip`**: a DFU package for the MeshCore web flasher, `adafruit-nrfutil` or `nrfutil`, if your board doesn't
  show a drive.

## Option 2: build it yourself (VS Code + PlatformIO)

1. Install [VS Code](https://code.visualstudio.com/) and the **PlatformIO IDE** extension.
2. Clone this repository, or download it as a ZIP and extract it.
3. In VS Code, go to **File → Open Folder** and open the folder that contains `platformio.ini`.
4. Wait for PlatformIO to finish loading. The first time, it downloads the nRF52 toolchain.
5. In the status bar at the bottom, click `env:` and choose **`muzi_base_duo_superIO_meshquest`**.
6. Plug in the radio and click **→ (Upload)**. It builds first, and the first build takes a few minutes.
   Don't use any "erase" option.

From a terminal, run `pio run -e muzi_base_duo_superIO_meshquest -t upload`.

## First run

1. On the device, page across the home screen to the **MeshQuest** page and press to open it.
2. Turn **Game: ON**, then choose a class.
3. Make sure the device's clock and time zone are set (from the MeshCore phone app). Encounters and daily
   scoring go by your local time.

## Controls (Super IO)

- **D-pad:** move. **Center press:** select. **Back:** go back.
- **Hold the center** for the second action on most screens, like deleting a message, or "Delete all" on Inbox.
- **Five quick center presses on the home screen** power the device off. Anywhere else, quick presses just do
  their normal job.
- **Back twice** locks the buttons.

## Backup

Under MeshQuest → **Backup / restore**, connect USB and open `tools/meshquest/MeshQuest-Backup.html` in Chrome or
Edge to save or restore your game.
