# Porting MeshQuest to another device

MeshQuest is written to be moved to other MeshCore radios. This guide is for people, and also for an AI
assistant (Claude, for example) that you ask to do the port. If you're using an assistant, give it:

1. this file,
2. this repository (or at least the files listed under "What MeshQuest is made of"),
3. your board's MeshCore **variant folder** (`variants/<your_board>/`: `platformio.ini`, `target.h`,
   `target.cpp`, `variant.h`), and
4. what your device has: screen size and type, buttons, GPS, motion sensor, buzzer or LEDs, and battery.

Then ask: *"Port MeshQuest to this board following PORTING.md. Add a `<board>_meshquest` build environment and
tell me anything that needs a decision."*

---

## What MeshQuest needs from a device

| Need | Why | If it's missing |
|---|---|---|
| A MeshCore **companion** build with the `companion-new` UI | The game lives inside that UI | Required |
| A screen of **128 × 128 or larger** (monochrome is fine) | Every MeshQuest screen is laid out for 128 × 128 | Smaller screens need layout work in `MeshQuest.cpp` and `Compose.h` |
| **Up / Down / Left / Right / Select + Back** | Menus, mini-games and the keyboard | With fewer buttons, map them to `KEY_*` codes in the variant (see "Buttons") |
| A **long press** on Select (`KEY_CONTEXT_MENU`) | Delete and other second actions | Strongly recommended |
| **GPS** | Map squares, the coverage map and some class feats | The game still runs; square-based scoring just doesn't happen |
| A real-time clock set from the app | Daily scoring, day and night encounters | Required (MeshCore sets it from the phone) |
| A **flash filesystem** (`InternalFS` or QSPI) | Saving the game, journal and coverage log | Required (nRF52 boards have it) |
| Motion sensor (ICM-20948) | Shake to escape, compass, motion power saver | Optional: `MQ_IMU_ICM20948` |
| Buzzer | Game sounds | Optional |

The game is plain C++. It remembers up to 512 nodes in RAM (8 bytes each, `MQ_MAX_NODES`) and keeps its save,
nodes, journal and coverage log as small files on the flash filesystem.

## What MeshQuest is made of

**Game (device-independent):**
- `src/helpers/ui/companion-new/MeshQuest.h`, `MeshQuest.cpp`: game logic and all of its screens
- `src/helpers/ui/companion-new/MeshQuestConfig.h`: every tunable number
- `src/helpers/ui/companion-new/MeshQuestText.h`: the random text pools
- `src/helpers/ui/companion-new/BanditCamp.h`: Bandit Camp
- `src/helpers/ui/companion-new/Compose.h`: on-device messaging (keyboard, inbox, channel and room chats)
- `src/helpers/ui/companion-new/UITask.h`, `UITask.cpp`: hosts the game and messaging in the companion UI
  (look for `#ifdef MESHQUEST` and `#ifdef UI_COMPOSE`)

**Small hooks in MeshCore core (needed by any port):**
- `src/helpers/MeshEventListener.h`: `onPacketHeard`, `onMessageDelivered` and `onLoginResult`
- `src/helpers/BaseChatMesh.h`: `uiStartLogin`, `uiSendText` and `uiSendChannel` (sending from the device)
- `examples/companion_radio/MyMesh.cpp`: calls those listener hooks

**Muzi Base specific (the parts you'll rewrite for your board):**
- `variants/muzi_base/platformio.ini`: the `*_meshquest` environments
- `variants/muzi_base/target.h` / `target.cpp`: buttons (`user_btn`, `joystick_*`, `back_btn`), the display
  object, and the quick-press power-off
- `src/helpers/ui/SH1107Display.cpp` and `src/helpers/nrf52/ScreenMirrorBLE.h`: the screen mirror
  (`SCREEN_MIRROR`, optional)

## Build flags

Add these to your board's companion environment (copy the pattern of `[env:muzi_base_duo_superIO_meshquest]`):

```ini
[env:<board>_meshquest]
extends = env:<board>_companion_radio_ble
build_flags = ${env:<board>_companion_radio_ble.build_flags}
  -D MESHQUEST=1            ; the game
  -D MQ_UPDOWN_BUTTONS=1    ; the board has separate Up and Down buttons
  -D MQ_IMU_ICM20948=1      ; only if an ICM-20948 is fitted (on Wire1, address 0x68 or 0x69)
  -D SCREEN_MIRROR=1        ; only for SH1107 displays on nRF52 with BLE
build_src_filter = ${env:<board>_companion_radio_ble.build_src_filter}
  +<helpers/ui/companion-new>
```

The companion environment must already use the `companion-new` UI, with `-I src/helpers/ui/companion-new`
and `+<helpers/ui/companion-new>`, and define `UI_HAS_JOYSTICK=1` if it has a d-pad.

## Buttons

`UITask::loop()` reads `MomentaryButton` objects defined in the variant's `target.cpp`:
`user_btn` (Select), `joystick_left`, `joystick_right`, `joystick_up` and `joystick_down` (with
`MQ_UPDOWN_BUTTONS`), and `back_btn`. Give each one your board's pin. A long press on `user_btn` becomes
`KEY_CONTEXT_MENU`.

**Power-off on quick presses:** If your board turns off after N quick presses of a button that's also used in
the UI, only count those presses while `ui_power_clicks_allowed` is true. `UITask` sets that flag, and it's true
only on the home screen. Declare it in `target.cpp` as `__attribute__((weak)) bool ui_power_clicks_allowed = true;`.
See `variants/muzi_base/target.cpp`.

## Checklist for a port

1. Add the `<board>_meshquest` environment and build it once. Fix any missing includes.
2. Map the buttons and test every direction in the MeshQuest menu.
3. Check that the screen is 128 × 128 (`DisplayDriver(128, 128)`). For other sizes, review the layouts.
4. Check that GPS works: MeshQuest → Tools → Coverage map should clear the fog as you move.
5. Check saving: play a little, reboot, and confirm your Intel and Journal are still there.
6. Optional: the motion sensor (shake to escape, Scrying Orb compass) and the screen mirror.
7. Run the host tests in `test/meshquest-host` (`./run_tests.sh`). They don't need hardware.

## Tuning without code changes

Almost every game number (points, ranks, encounter odds, the day and night hours, the dream chance) is in
`MeshQuestConfig.h`. Values wrapped in `#ifndef` can be overridden from `build_flags`, for example
`-D MQ_PTS_NODE_NEW=15`. The random splash and dream lines are in `MeshQuestText.h`.
