# Mortal Kombat Deception Definitive Edition

A native port of *Mortal Kombat: Deception* (2004) to modern computers. It runs the game's own decompiled code directly, with a new renderer, and aims to look and feel exactly like the original.

This is an unofficial fan project, not connected to or endorsed by the owners of Mortal Kombat. **It contains no game files. You need your own copies of the game.**

## What works today

This is an early version, not the whole game: fights between Scorpion and Sub-Zero in two arenas (Beetle Lair and Falling Cliffs), against the computer or another person, with weapons, throws, rounds, blood, fatalities, hara-kiris, sound and music. The original's character select, arena picker, pause menu and move list work.

The other characters are dark on the select screen and can't be chosen yet. There is no main menu, opponent tower or other game mode. It runs only on Macs with Apple silicon; Windows is planned.

## Which discs you need

| Disc (USA version) | Now | Goal |
|---|---|---|
| GameCube | Required | Enough for the basic game |
| PS2 | Required | Optional, for the best result |

**The GameCube disc alone does not work yet.** Today it supplies data tables, while the models, textures, scripts, sound and music come from the PS2 disc. [What is missing](docs/DECISIONS.md#two-discs).

## Setup

1. Install the tools. You need Apple's command line tools and [Homebrew](https://brew.sh).

   ```sh
   xcode-select --install
   brew install sdl3 pkg-config
   ```

2. Get this repository.

   ```sh
   git clone https://github.com/joaodforce/Mortal-Kombat-Deception-Definitive-Edition.git
   cd Mortal-Kombat-Deception-Definitive-Edition
   ```

3. Point setup at your two games: disc images, or `.7z` or `.zip` archives with one inside. Archives need about 5 GB of free space while they are unpacked.

   ```sh
   ./setup.py --gamecube "path/to/gamecube game" --ps2 "path/to/ps2 game"
   ```

4. Build and play.

   ```sh
   ./build.sh
   ./scorpion
   ```

After updating with `git pull`, run steps 3 and 4 again.

This opens the character select against the computer. A second player joins there by pressing Start.

| Option | What it does |
|---|---|
| `--versus` | Character select for two players |
| `--skill 0` to `--skill 4` | How hard the computer fights; 2 is the original's default |
| `--arena data/beetlelair.ssf --fight SCORPION SUB-ZERO` | Straight into a practice fight; the other arena is `data/fallingcliff.ssf` |
| `--deep-blacks` | Darker blacks than the PS2 version |

## Controls

| | Player 1 | Player 2 | Controller |
|---|---|---|---|
| Move | W A S D | Arrows | D-pad or left stick |
| Attacks 1, 2, 3, 4 | J, I, K, L | Keypad 4, 8, 5, 6 | Square, triangle, cross, circle |
| Block | Space | Keypad 0 | R2 |
| Change style | U | Keypad 7 | L1 |
| Throw | O | Keypad 9 | R1 |
| Pick up | Y | Keypad 1 | L2 |
| Start, pause | Return | Keypad Enter | Start |

In menus, cross (K, or keypad 5) chooses and triangle (I, or keypad 8) goes back. On the select screen, throw opens the arena picker.

Controllers go to player 1 first, then player 2. Esc quits.

Fatalities work as in the original: when the opponent is dizzy, enter the whole sequence within 0.83 seconds, from the right distance.

| | Sequence | Distance |
|---|---|---|
| Scorpion 1 | toward, down, toward, toward, attack 1 | A few steps back |
| Scorpion 2 | toward, away, toward, away, attack 1 | Close |
| Sub-Zero 1 | toward, away, down, toward, attack 2 | Close |
| Sub-Zero 2 | away, down, toward, down, attack 1 | A few steps back |

## More

- [Decisions](docs/DECISIONS.md): why the port is built this way, how it works, and what is missing.
- [NOTICE](NOTICE.md): where the code comes from and who owns what. Our own code is under the [MIT licence](LICENSE).
