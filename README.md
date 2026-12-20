# MeshQuest

**Pokémon Go meets Dragon Quest, with a bit of Ingress flair, in a Tamagotchi-sized mesh radio.**

MeshQuest is a game built into [MeshCore](https://github.com/meshcore-dev/MeshCore) companion firmware. You earn
Intel by doing the things that make a LoRa mesh better: finding nodes, exploring new map squares, getting
messages through and running repeaters. Behind the game is the real goal, which is building out your local mesh.

It runs on the **Muzi Works Base Duo + Super IO** (and the Base Uno + Super IO). The radio keeps working as a normal
MeshCore companion, with Bluetooth to the phone app, while the game runs on its own screen.

> Not affiliated with MeshCore, Muzi Works, or any game it's compared to.

<p>
<img src="docs/screenshots/MeshQuest-00-home.png" alt="Home screen with a Veteran Ranger avatar" width="240">
<img src="docs/screenshots/MeshQuest-04-bandit-fight.png" alt="Bandit arrow fight" width="240">
<img src="docs/screenshots/MeshQuest-12-public-chat.png" alt="Public channel chat" width="240">
</p>

Screenshots come straight from the firmware. See more in [`docs/screenshots`](docs/screenshots/), and the full
overview in **[docs/MeshQuest-brief.md](docs/MeshQuest-brief.md)**.

## What's in it

- **Six classes:** Ranger, Rogue, Mage, Artificer, Paladin and Herald. Each has a +50% specialty, a stick-figure
  avatar that gains gear as you rank up, and a class feat that earns a switch token.
- **Ranks:** Initiate, Scout, Adept, Veteran, Champion and Legend.
- **Mini-games** that can double a find: Signal Tuning, Satellite Lock and Raven Post.
- **Encounters:** a Wandering Merchant sells charms, and Bandits fire arrows. They show up from 9 a.m. to 9 p.m.
  and wait for you.
- **Deja vu:** from 9 p.m. to 9 a.m., encounters are rarer and often turn out to be only a dream. You also get a
  no-stakes demo of each encounter in Mini-games.
- **Bandit Camp,** a catapult game played for glory.
- **42 trophies** for the game and for using the radio.
- **Tools:** a coverage map, a Scrying Orb (fox hunt with a compass), a power saver, a journal, and backup over USB.
- **Messages on the device:** an on-screen keyboard and quick replies, an inbox, and chat views for channels
  (like Public) and room servers, with timestamps.
- **Screen mirror** for your phone over Bluetooth, at **https://landsrsend.github.io/MeshQuest/**.

## Web tools

**https://landsrsend.github.io/MeshQuest/** has the screen mirror (Chrome on Android) and the backup and restore page
(Chrome or Edge on a computer).

## Get it on your device

See **[INSTALL.md](INSTALL.md)**. In short, either flash the ready-made firmware from [`firmware/`](firmware/),
or build the `muzi_base_duo_superIO_meshquest` environment with PlatformIO.

## Bring it to another radio

See **[PORTING.md](PORTING.md)**. It's written so you can hand it, together with your board's MeshCore variant
folder, to an AI assistant such as Claude and get a working port.

## Where things live

| Path | What it is |
|---|---|
| `src/helpers/ui/companion-new/MeshQuest.*` | The game: scoring, classes, encounters, trophies and every screen |
| `src/helpers/ui/companion-new/MeshQuestConfig.h` | Every tunable number: points, ranks, odds and times |
| `src/helpers/ui/companion-new/MeshQuestText.h` | The random splash and dream lines, easy to edit |
| `src/helpers/ui/companion-new/BanditCamp.h` | Bandit Camp |
| `src/helpers/ui/companion-new/Compose.h` | Keyboard, inbox, and channel and room chats |
| `src/helpers/ui/companion-new/UITask.*` | The companion UI that hosts it all |
| `variants/muzi_base/` | Muzi Base board support, plus the MeshQuest build environments |
| `web/` | The MeshQuest website (screen mirror and backup), published to GitHub Pages |
| `tools/meshquest/` | The same web pages, for opening straight from your computer |
| `test/meshquest-host/` | Tests that run the game on a computer (`./run_tests.sh`) |
| `docs/meshcore-readme.md` | The original MeshCore README |

## Credits and license

MeshQuest is built on **MeshCore** by Scott Powell / rippleradios.com and its contributors, under the MIT License
(see `license.txt`). Muzi Base board support is from Muzi Works and the MeshCore community. MeshQuest itself was
created by Marcus ([@landsrsend](https://github.com/landsrsend)) and is released under the same MIT License.
See [NOTICE.md](NOTICE.md).
