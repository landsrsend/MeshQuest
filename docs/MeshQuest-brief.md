# MeshQuest brief

By Marcus ([@landsrsend](https://github.com/landsrsend)) · December 2026

## The pitch

**Pokémon Go meets Dragon Quest, with a bit of Ingress flair, in a Tamagotchi-sized mesh radio.**

MeshQuest is a free, open-source game that lives on a MeshCore LoRa radio. You level up by finding nodes, exploring new ground, getting messages through and running repeaters. The secret goal is to get people out building a stronger local mesh, and to make it fun to do.

## How it plays

MeshQuest runs on the radio’s own screen while it keeps working as a normal MeshCore companion, so the phone app still connects over Bluetooth. Pick a class, carry the radio and go about your day.

1. **Hear the mesh.** Every new node you hear, and every repeater that carries your messages, earns Intel.
2. **Explore.** With GPS, each new map square you visit pays out and clears fog on your coverage map.
3. **Play for bonuses.** A quick mini-game can double a find.
4. **Face encounters.** Merchants and bandits turn up, wait for you, and test your timing.
5. **Rank up.** Intel moves you from Initiate to Legend, and your avatar picks up gear on the way.

## Features

| Feature | What you get |
| --- | --- |
| Six classes | Ranger, Rogue, Mage, Artificer, Paladin and Herald. Each earns +50% on its specialty, such as the Artificer on your own repeaters or the Herald on messages. |
| Ranks and avatar | Six ranks, from Initiate to Legend. A stick-figure hero gets its class hat, cloak and weapon upgrades as you rise. |
| Class feats and tokens | Real-world feats, like running a repeater that relays for five players, earn tokens that let you switch class. |
| Mini-games | Signal Tuning, Satellite Lock and Raven Post. Nail one and the find pays double. |
| Encounters | From 9 a.m. to 9 p.m., a Wandering Merchant haggles over charms and Bandits fire arrows. They wait until you deal with them. |
| Deja vu | From 9 p.m. to 9 a.m., encounters are rarer and 70% turn out to be dreams. Some dreams give themselves away; some don’t. |
| Bandit Camp | A catapult game played for glory, from Hideout to Citadel. |
| 42 trophies | For the game, like Untouchable and Lucid Dreamer, and for using the radio, like First Words and Marathon. |
| Field tools | Coverage map, a Scrying Orb for fox hunting with a compass, power saver and an adventure journal. |
| On-device messaging | A keyboard and quick replies, an inbox, and chat views for Public, your channels and room servers, with timestamps. |
| Screen mirror and backup | Mirror the screen to an Android phone over Bluetooth, and back up your game over USB, from the MeshQuest website. |

## Screenshots

These come from the MeshQuest firmware itself, drawn pixel for pixel as the radio’s 128 × 128 screen shows them.

**Your hero on the home screen.** A Veteran Ranger with cloak and longbow, rank, Intel and today’s progress.

<img src="screenshots/MeshQuest-00-home.png" alt="MeshQuest home screen with a Veteran Ranger avatar" width="360">

**An encounter waiting.** Bandits are on the road, and they’ll wait until you’re ready.

<img src="screenshots/MeshQuest-03-encounter-bandits.png" alt="Bandit encounter splash screen" width="360">

**The arrow fight.** Your own avatar, in your gear, dodging arrows lane by lane.

<img src="screenshots/MeshQuest-04-bandit-fight.png" alt="Bandit arrow fight with the player's mini avatar" width="360">

**Deja vu.** A night encounter that turned out to be only a dream.

<img src="screenshots/MeshQuest-07-deja-vu.png" alt="Deja vu wake-up screen" width="360">

**Trophies.** 42 to earn, for the game and for using the radio.

<img src="screenshots/MeshQuest-08-trophies.png" alt="Trophy list showing 9 of 42 earned" width="360">

**Chat on the device.** The Public channel as a chat, with names and times.

<img src="screenshots/MeshQuest-12-public-chat.png" alt="Public channel chat view with timestamps" width="360">

## Why it matters

Every point in MeshQuest comes from something that makes the real network better. It’s a deliberate fourth-wall break: the game is the hook, and the mesh is the prize.

- **More coverage.** Players head into new map squares and find out where the gaps are.
- **More repeaters.** Artificers score when the repeaters they put up carry other players’ messages.
- **More people.** Paladins earn their token by mentoring newcomers up to Scout rank.
- **More traffic.** Heralds and room-server feats reward real conversations on the mesh.

The rules also look after the network. Points come from listening and moving, and only 5 messages a day score, so there’s nothing to gain from flooding the airwaves.

## Get it

MeshQuest runs on the **Muzi Works Base Duo + Super IO**: a d-pad, a 128 × 128 screen, GPS and LoRa in one handheld. A Base Uno + Super IO build is included too.

- **Flash it:** download the ready-made firmware (.uf2 drag-and-drop or .zip) from GitHub, or build it in VS Code with PlatformIO.
- **Keep your radio:** it’s still a full MeshCore companion, so your contacts, channels and phone app keep working.
- **Web tools:** the screen mirror and backup page run in Chrome, with nothing to install.
- **Port it:** the repository includes a porting guide written so you can hand it, with your board’s files, to an AI assistant and get MeshQuest running on another MeshCore radio.
- **Free and open source:** MIT licensed, built on MeshCore.

## What’s next

Planned, not finished yet:

- **More radios:** ports to whichever devices players request most.
- **Leaderboards:** room-server firmware for a local leaderboard, plus an internet-connected option for a wider one.
- **An original case:** a pager-style body with grip details and a dovetail rail for slide-on accessories, designed to be shared.

## Help spread the word

Feel free to share MeshQuest with these.

**Short post (social media):**

> Meet MeshQuest: Pokémon Go meets Dragon Quest, in a Tamagotchi-sized mesh radio. Pick a class, find nodes, explore new ground, dodge bandit arrows, and level up by building a better MeshCore mesh. Free and open source for the Muzi Works Base Duo + Super IO. github.com/landsrsend/MeshQuest

**Longer post (forums, Discord, Reddit):**

> I’ve been building **MeshQuest**, a game that runs right on a MeshCore radio. Your radio stays a normal companion node, and on its own screen you play a class (Ranger, Rogue, Mage, Artificer, Paladin or Herald) and earn Intel for things that help the mesh: hearing new nodes, exploring new map squares, getting messages through and running repeaters.
>
> There are mini-games that double your finds, merchants and bandit ambushes, night-time encounters that might just be a dream, a catapult game, 42 trophies, a fox-hunt compass and a coverage map. You can also mirror the screen to your phone.
>
> It’s free and open source (MIT, built on MeshCore). Ready-made firmware for the Muzi Works Base Duo + Super IO is on GitHub, along with a porting guide if you want it on your own radio. Feedback and ports welcome!
>
> github.com/landsrsend/MeshQuest

**One-liner:** A mesh-building RPG in your pocket. Play the game, grow the network.

## Links and credits

- Firmware and source: [github.com/landsrsend/MeshQuest](https://github.com/landsrsend/MeshQuest)
- Screen mirror and backup: [landsrsend.github.io/MeshQuest](https://landsrsend.github.io/MeshQuest/)
- Built on [MeshCore](https://github.com/meshcore-dev/MeshCore) (MIT License)

Created by Marcus (@landsrsend). MeshQuest isn’t affiliated with or endorsed by MeshCore, Muzi Works, Nintendo, Niantic or Square Enix.


More screenshots are in [`docs/screenshots`](screenshots/).
