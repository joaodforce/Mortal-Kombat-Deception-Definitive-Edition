# Decisions

Why the port is built the way it is, how the parts fit together, and what is still missing.

## Goals

- **Keep the look and feel.** Where speed or a new feature would change how the original looks or plays, the original wins. The PS2 version is the reference.
- **Be a real port.** The game runs as an ordinary program. It does not imitate a console while you play, so an old game costs a modern machine very little.
- **Take the time to do it well.** macOS on Apple silicon comes first, then Windows. Comfort features for casual play come after the original is complete.
- **Publish no game files.** Everything that belongs to the game comes from your own discs.

## Why not a recompilation

A static recompilation of the PS2 version already existed ([ps2-native-recomp](https://github.com/exoteric33/ps2-native-recomp)), so we tried it first. It worked: every offline mode started on an Apple M5, and a fight ran at 60 frames per second at double resolution.

It translates the PS2 program, though, and then has to imitate the PS2's graphics chip while the game runs. At triple resolution the same fight fell to 44 frames per second. It is also hard to extend, because the translated code is not readable source.

We stopped working on it and kept it as a reference: we compare our pictures with the ones it draws. None of its code is in this repository.

## The approach we chose

The game is built on RenderWare, a graphics library that already separates the game from the machine. That is the right place to cut:

| Layer | What we use |
|---|---|
| Game rules, moves, camera, scripts | Decompiled C from [mk-deception](https://github.com/ShulkMaster/mk-deception), with small patches |
| RenderWare core (models, skeletons, materials) | [gameware](https://github.com/ShulkMaster/gameware), with small patches |
| Drawing | Our own renderer on SDL 3's GPU interface |
| Sound | Our own mixer, following the rules of the original sound library |
| Window, keyboard, controllers | SDL 3 |

In our tests of the first prototype, a frame took 1.2 to 2.1 milliseconds at 4K on an M5. A 60 frames per second game has 16.7.

### Why the GameCube code

The PS2 and GameCube versions are nearly the same game, and the GameCube one is the version being decompiled into readable C. Its shipped disc also includes names for the program's functions. The two versions do number some things differently, such as sounds and script functions, so the port translates between them.

### Why the PS2 art

We compared the files on all three versions:

- **Xbox and PS2** are close to identical. Of 5,312 textures they share, 4,799 have exactly the same colours, and all 12,580 animations match byte for byte. The Xbox adds some better files: clearer Konquest voices, larger character biographies and a few bump maps.
- **GameCube** is the weakest: compressed textures, lower quality voices and smaller videos. It is the only one with Goro and Shao Kahn as playable fighters.

So the PS2 version is the base. Better Xbox files may become an optional extra. Bump maps would be off unless you turn them on, because they change how the PS2 version looked.

## Two discs

The GameCube disc is enough to play. If you add the PS2 disc, its files take over, because they are better.

| What | GameCube disc only | Both discs |
|---|---|---|
| Data tables inside the program (moves, reactions, text) | GameCube | GameCube |
| Models, textures, animations, scripts, menus | GameCube | PS2 |
| Sound and music, and their tables | GameCube | PS2 |
| Goro and Shao Kahn | GameCube | GameCube |
| Character select | GameCube | GameCube layout, PS2 pictures |

`setup.py` leaves a marker in `data/`, and `build.sh` then builds for that disc. The two discs number their files, sounds and script functions differently, so one program cannot simply take files from both.

`tools/gamecube.c` turns the numbers in the GameCube's files around once, at setup, because that console stores them the other way round. Textures and model corners keep the GameCube's layout and are unpacked while loading (`src/gctexture.c`, `src/gcmesh.c`). `tools/gamecube_sounds.py` rearranges the sound banks; the sounds stay in the GameCube's own compression.

We compared the two sets of files. Of about 23,000 animations, 21,935 are exactly the same. All 13,138 sound commands in the banks we could match are the same, and the 6,151 waves we could match rise and fall together. All arenas and fighters were compared side by side and look nearly the same. These differences belong to the disc:

- Skies and some textures are a little blocky, and music is at 22 kHz instead of 32.
- Flames and a few other glowing parts have colours where the PS2 only has shades of grey.
- The rubble on Falling Cliffs is orange, where the PS2 has grey.

The GameCube's code reads one row past a table when Goro strikes while turned around. We added the row the console found there.

### Goro and Shao Kahn beside the PS2's fighters

The PS2 disc does not have them. We compared every script that both discs have, word by word, and that showed which numbers differ: script functions, sounds, sound banks and one column of the move lists. `tools/bosses.py` changes those numbers once, at setup, and adds the two to the PS2's files. The game itself has no special case for them.

- Their models, animations and voices are the GameCube's, so their textures are a little softer than the others'.
- The announcer's lines for them come from the GameCube too.
- Character select uses the GameCube's layout, because the PS2's has 24 places and this one has 27: the two of them and a random fighter. Pictures come from the PS2 wherever it has the same one. The fighters are in the GameCube's order. The sky, its lightning and the turning light behind VS are the PS2's, because the GameCube's screen does without most of their movement.
- The main menu shows a random fighter you can play. The PS2 has no large picture of these two, so theirs is the GameCube's.
- Three finishing moves have another version for when Goro is the loser: one each of Dairou's, Kenshi's and Sub-Zero's. Those come from the GameCube. Its other small changes to scripts stay out, so the PS2's 24 fighters play as they do on the PS2.

### Which copies work

`tools/discs.py` knows a game by the files in it, not by a hash, so a changed or repacked copy works if it has the files the port reads. It opens disc images and folders with the files already taken out, also when the names are in small letters or the game is one folder further down. A missing or cut-off file is named.

The main program is the exception. Its tables are read from fixed places, so it has to be laid out as in the USA version: the same parts, with the same addresses and sizes. Another region's program is refused.

## How setup works

`setup.py` leaves you with four folders that Git ignores:

- `game/`: the decompiled sources at fixed versions, with `patches/` applied.
- `geninclude/`: tables generated from the programs on your discs. The decompilation leaves this data out of its own repository, and so do we.
- `data/`: the files that the current build uses, from the PS2 disc or the GameCube disc.
- `icons/`: the app's icons, see below.

It checks that the discs are the exact USA versions, because the tables are read from known places. It fetches [decomp-toolkit](https://github.com/encounter/decomp-toolkit) to read the GameCube program. It does not need the original compilers, because it does not rebuild the original.

We publish patches instead of a modified copy of the decompilation. That keeps other people's work in its own place, shows exactly what we changed, and makes moving to a newer version a deliberate step.

`build.sh` compiles everything. `stubs.py` then writes placeholders for the game functions that are not ported yet. A placeholder that is reached prints `not ported yet: ...` once and does nothing.

### The icons

The icon is the game's title screen. Its picture is a part of the game, so the repository has only the recipe: `tools/icon.c` cuts the layers out of the title screen's video on your disc, and `tools/icon.py` packs them for Windows (`icons/mkd.ico`), for a Mac (`icons/mkd.icns`) and for an Apple TV (`apple-tv/Assets.xcassets`). Run `python3 tools/icon.py` to make them again.

- The finished screen is a loop in which PRESS START blinks. We take the mean of the pictures where it is darkest, which also removes the video's noise.
- An Apple TV moves an icon's layers against each other. Ours are the rays, the emblem, and the figure together with the lettering. No picture of the video shows those last two apart, so cutting between them would mean inventing what is behind the letters.
- The smallest icons for Windows and the Mac show only the emblem, because the lettering cannot be read there.
- The GameCube's video is the same film in another shape, so its icon looks the same, only softer.

## Running 32-bit code on a 64-bit machine

The game assumes that an address fits in 32 bits, and its scripts and tables store addresses that way. Rewriting every structure would have meant touching most of the code.

Instead, all of the game's memory sits in the same 4 GB region as the program. The upper half of every address is then the same, and `WIDE()` in `compat/runtime/wide.h` puts it back. Structures that scripts share with C get 32-bit twins.

Byte order matters too. Scripts set an object's flags by number, and the GameCube counts them from the other end of the word than a Mac or PS2 does.

Two more pieces depend on the machine:

- **Processes.** The game runs hundreds of small tasks that can sleep in the middle of a function. The original switched between them in assembly, and `src/proc.c` does the same for Apple silicon and for 64-bit Windows.
- **Rematches.** `src/snapshot.c` saves the whole state of the game once an arena is ready and restores it for the next match. Nothing is loaded again.

## Windows

The same source builds for both systems. What differs is small:

- **Addresses.** The program is linked at a fixed place below 4 GB and the game's memory goes there too, so the upper half of every address is zero. The memory stays below 2 GB, because some of the original's numbers are signed.
- **Alignment.** Intel processors stop on some 16-byte values that do not start at a multiple of 16, where a Mac does not mind. All of the game's memory now starts at one.
- **`long`** is 32 bits on Windows, so a structure that holds an address must not use it.
- **`longjmp`** in Windows walks back through every call and does not know the game's own stacks, so `src/windows_host.c` has a plain one.
- **The stack** is there in full from the start. Windows adds to it one page at a time, and a function with 64 KB on it stepped over the next page. The menus' videos crashed that way.

### Shaders

All shaders are in `src/shaders/shaders.glsl`. `tools/shaders.py` turns them into Metal's language, into SPIR-V for Vulkan, and into Direct3D's language, which Windows compiles when the game starts. The result, `built.h`, is kept in the repository, so only those who change a shader need `glslang` and `spirv-cross`.

On Windows, SDL picks Direct3D 12 first and Vulkan where that is missing. `SDL_GPU_DRIVER=vulkan` asks for Vulkan.

### How it was tested

We ran the same fights on a Mac and on a Windows 10 PC with a GeForce GTX 960, and compared the pictures: every arena, every fighter's finishing moves, character select, rematches, practice and the computer opponent. With Direct3D 12 they match, except for single dots on edges and in fine patterns such as lattices, where graphics cards round differently. On that PC, drawing a 1080p frame with 4x edge smoothing takes about 3 milliseconds.

## Apple TV

`apple-tv/build.sh` turns the same source into a tvOS app. Xcode only links, signs and packs it; the game is compiled by the ordinary `build.sh`. What differs is small:

- **Game files.** An Apple TV app cannot keep files of its own for good, and there is no way for a player to copy some onto it. So `data/` goes inside the app. That makes it an app for your own Apple TV only: never pass it on.
- **Addresses.** The system moves the program to a different place each time, but it stays in the same 4 GB region as on a Mac, and the game's memory fits there too.
- **`new` and `delete`.** The game's C++ code brings its own. Seen from outside the program, they replaced the system's as well, and Apple's shader compiler crashed on the game's memory. Now only `main` can be seen from outside, on the Mac too.
- **Leaving.** The home screen can take over at any time. The game then stops drawing, and a fight is paused when you come back.
- **Shortcuts.** The row above the home screen (Top Shelf) comes from a small extension, `apple-tv/shelf/`. Each picture opens an address such as `mkdeception://chess`, and `src/shortcut.c` takes the game there: whatever runs gives way to the main menu, which goes on at once as if the player had chosen that line. So a missing gamepad or profile is refused in the same place and words as in the menu. For Konquest with saved profiles but none loaded, the list of profiles opens and Konquest follows the choice. A shortcut to what is already running only brings it back. Leaving Konquest this way saves whenever its pause menu would.
- **The shortcuts' pictures** are drawn by the game itself from your discs while the app is built (`apple-tv/shelf/pictures.swift`), so the repository has only the recipe. The extension needs no registration of its own with Apple.
- **Turning the shortcuts off.** The extension is a separate program and cannot read the game's settings. The usual shared place, an app group, has to be registered, so the choice goes into the app's part of the keychain, which the extension may read (`src/topshelf.m`). The home screen follows within a few seconds. For tests, `MKD_TOP_SHELF=1` shows the option on a Mac; with `MKD_SAVES`, an Apple TV's home screen changes only if that is set too.
- **The remote** counts as a very small controller. It helps player 1 through the menus and never takes a player's place. See "Controls".

## iPhone and iPad

The same program as on the Apple TV, built by `ios/build.sh` for iOS 17 and later. The picture has the screen's own shape, with at most 1440 lines, as more would only cost battery. A screen with 120 pictures a second still gets 60, because the game moves 60 times a second. An iPad can be held upright; the picture is then above the buttons.

`src/touch.c` turns fingers into the original controller's buttons, and `src/touchart.c` draws the signs with the system's fonts:
- The buttons only show while no controller is connected. Touch is one more device of player one in `src/input.c`.
- The attack buttons lie as on a PlayStation controller. Pick up is above them on the left and only appears next to a weapon that can be picked up. Style is above on the right, throw below on the left and block below on the right.
- A finger may slide from one button to the next, and a button takes touches a little beside it.
- The stick gives eight directions. In fights it stays in its place; in Konquest it is where the thumb comes down.
- In Konquest a drag in the middle of the screen turns the camera, and run stays on until it is touched again.
- Konquest has its own buttons, which say what they do: interact, punch and items, and a small one beside the stick for running. A tap on the compass opens the map, and one on the calendar starts or ends meditating. Hints that name a button say this instead.
- Puzzle Kombat has three buttons beside the right board: SUPER, and two arrows that turn the pieces the way they point. Cross turns to the left and circle to the right.
- The names of the fighting styles, and the realm's name in Konquest, move up to make room.
- Koins you get are shown beside the compass in Konquest and under the style's name after a fight, as the stick covers their usual place.
- The buttons go away while somebody in Konquest speaks, and SKIP at the top right ends the talk, in place of the line that names a button. A touch before the first word counts too. They also go away during finishing moves, those of Puzzle Kombat too.
- In the menus a tap is a click of the mouse, so everything the mouse can do works by touch.

When the app goes to the background the game stops, and a fight is paused when you come back.

The simulator's graphics report too few features for SDL, so `ios/simulator.m`, which is only in simulator builds, claims the missing ones.

## Speed

- **Hidden scenery.** Parts of an arena that let nothing through are drawn by a shader that says so. Apple's graphics chips then skip whatever such a part covers. In Beetle Lair that saves about a third of the drawing. Single dots on edges come out slightly different; nothing else does.
- **Keeping step.** The game moves in ticks of a 60th of a second. The time between two pictures is rounded to whole refreshes of the screen, so that on a 60 Hz screen each picture shows exactly one tick, not sometimes none and sometimes two.

## Matching the original picture

- Scenery colours are baked into the models, with 128 as full strength. The arena's all-round light is added to them, and the sum stops at 128.
- Eight arenas have distance haze, whose colour and reach are in the arena's file. The backdrop is drawn first and gets neither haze nor the all-round light.
- Fighters use the arena's own lamps. Some states bring their own lamps, such as being frozen or being an ice clone.
- A fighter on the right side is the same model with everything mirrored.
- The strength of the ice reflection comes from the PS2 code. How it mixes and mirrors was fitted to pictures of the PS2 version.
- In the practice arena, we checked all 136 parts against the original's memory.

- During a finishing move the scenery fades to black with distance, over half a second. Fighters and blood keep their full colour. We checked this against a finishing move in the PS2 version.

"Finish him" is placed relative to the original 640-wide screen. Following the window's width had pushed it up over the health bars.

In a wide window the timer stays in the middle, and the blades, names, icons and style names stay as far from the edges as on a 4:3 screen. Only the straight part of each health bar grows to meet the timer; the blades keep their shape. On a 4:3 screen nothing moves.

The bars stand 20 of the screen's 480 lines higher than on the PS2 (`NATIVE_BARS_UP`), with the timer, names, icons, lights and round markers. The original left that space for televisions that cut off the picture's edges. The horns and blades are now about as far from the top as the blades are from the sides. A television that still cuts off 5% takes the tips of the horns and blades; the bars, names and timer stay whole.

Two small changes from the original, in both shapes. The timer lies over the ends of both bars; the original drew the left bar over its rim. The three small lights sit two lines higher, against the bar, and the shadows run on under the timer. The original left a strip of shadow between bar and lights, and the shadows stopped in square edges beside the timer.

Noob-Smoke is two fighters. The game loads and moves both, and hides the one who is away. The renderer draws up to four fighters, two players and their partners, each with a shadow. Noob or Smoke alone has no finishing moves. When the computer plays one of them and tries, the console writes to address 0 and nothing happens; here the game leaves that step out, as it used to crash.

**Colours hidden in positions.** Some of the PS2's models store only the blue and the opacity of each corner's painted colour. The red and green are the lowest bytes of the corner's x and y, too small to move it. The port took the blue for a grey, which left the billets, trays and press of Hell's Foundry without their golden light. The same goes for rails in the Dark Prison, stones on the Falling Cliff and lamps on the Krypt's graves.

## Lamps that follow the camera

In 16 of the 22 arenas, the lamps that light the fighters turn with the camera, so a fighter never shows only their dark side. The angle is the one in the arena's file plus the camera's own turn. We checked it against the original's memory.

## See-through clothing

Some capes, veils, straps and fringes are marked in the model file as see-through. They are drawn after everything solid, lowest number first, and mixed with what is behind them by the alpha in their picture. As on the PS2, this takes two passes: first the sides that face away from the camera, from the lowest number up, then the sides that face it, from the highest down.

These parts fill in the depth as well, so see-through scenery behind them must be drawn first, or it goes missing there. In Deadly Alliance's Palace Grounds, whose far background is see-through, the lights on Kabal's back left a grey cone. Each fighter's parts now wait for the scenery behind that fighter.

Some of their pictures move by themselves, at the speed in the model file. That makes the lights on Kabal's back go on and off, and Smoke's smoke drift. The place of the picture is worked out from the game's clock, so nothing is added to what online play compares.

Fighters' scripts also give some pieces a small depth bonus, so that a layer lying just behind another can still win. Mileena's skirt depends on it: its dark layer is 5 mm behind the bright one. A bonus of -0.05 is worth 0.001 of the PS2's depth range, which we measured there and convert to ours.

That bonus is a fixed step in the depth buffer, so its real length grows with the square of the distance: 4 cm at 3 units from the camera, 14 cm at 6, and 29 whole units at 100. From afar, Tanya's back hair came through the face, loincloths came through legs, and robes showed through the ground in Golden Desert's intro. This is one place where we leave the original's arithmetic, for all fighters alike (`draw_fighter`):

- From 4 units on, the bonus keeps the length it has there. Below 4 units it is the original's. We compared 2, 2.5, 3 and 4: shorter ones cut off Shujinko's front cloth and opened gaps in Tanya's hair.
- On pieces of the head it shrinks to 15% from the chin up (`find_chin`), so hair beside the face cannot cover the cheeks, while hair that hangs down still lies over the back.

## Highlights brighter than full

The PS2's graphics chip counts 128 as full strength, so a highlight can reach almost twice the lamp's colour before it is cut off. We cut it off at the same point, after the highlight has its shape. Cutting it off earlier made shiny metal about half as bright.

## The picture follows the window

A MacBook's screen is taller than 16:9, and the game used to leave black bars there. The picture now takes the window's shape, from 4:3 on.

- Its height always shows what the original shows, and a wider window adds scenery at the sides. So a MacBook sees a little less at the sides than a 16:9 television, and nothing above or below the original's view, where arenas may have gaps.
- Bars, names and menus are placed when their screen begins. If the window changes later, the scene fills it at once and these stay together in the middle until the next screen. The main menu is placed again right away.
- While somebody drags the window's edge, the old picture is shown as large as fits. The new size comes a few pictures after the window stops changing.
- Online matches stay 16:9 for both players, and the Apple TV keeps its size.
- For tests, `MKD_RESIZE=300,1.585` changes the shape in tick 300 of a run with `--shot`.

## How far one sees

An arena's table says how far its scenery and sky are drawn. The Sky Temple's death trap looks up from the ground, where the sky's top is further away than that, and its script asks for 3000 units. We ignored that, so a black circle was cut into the sky. We now draw as far as the script asks.

## Reflections on weapons

Drawn weapons reflect a small picture with two bright bands. The PS2 always computes the position for a picture 128 wide, but this one is 32 wide, so most directions get its dark edge and only a few flash. We do the same. Spreading the picture over all directions made blades almost white.

## Sound

`src/msl.c` follows the rules of Midway's sound library, and the game's own code decides what to play. The sounds stay in the disc's compressed format until they are played. Numbers in the C code are the GameCube's and are translated; numbers in the PS2 disc's scripts are its own. `tools/sounds.py` finds most translations by name; the arenas' music is in one bank on the GameCube and one for each arena on the PS2, so those are matched by their order. The GameCube also keeps the music of character select, Puzzle Kombat and the Dragon King's fight together in one bank that the PS2 does not have. There, each is in the bank of its own part of the game. Yin Yang Island's C code asks for its music that way: one tune by day, one in the dark. A number that the C code hands to a function that scripts call as well is translated at that call (`source_sound`), and the numbers of Puzzle Kombat's sound files are moved by `PUZZLE_BANKS_MOVED`.

## Weapon trails

The PS2 shows a trail's picture at full strength from its first moment to its last. The script fades the trail in and out, but the PS2's trail models take neither light nor material colour, so the fade changes nothing there. Only the GameCube's models fade, which left our trails at a third of their strength. The picture is multiplied by its own alpha and then added to the scene; without the alpha the flames of Scorpion's sword come out too red and too bright. Checked with the material in the PS2 version's memory and with its pictures of the same swings.

## Lightning on the Sky Temple

Each stroke lights up the whole place. The arena's script turns its lamps up (`bgnd_light_set_color`) and swaps the floor's second layer for one with the pillars' shadows. Our lamps are not RenderWare's, so the call has to be passed on to them (`native_lamp_color` in `src/arena.c`), and a second layer is looked up every tick like the first. The floor then reaches the PS2's brightness, about twice the usual. The bolts and the flames in the bowls already had the PS2's colours.

## Glows from hits and projectiles

There are at most two at a time, as in the original; a third puts out the oldest. Colour, reach and place come from the fighter's script. On scenery the light weakens with distance from each vertex. On a fighter it has one strength for the whole body, and the arena's own lamps are dimmed by up to half while it lasts. That rule is in the GameCube source, and pictures of an ice ball arriving on the PS2 version fit it. The ice ball itself is lit by nothing: only its painted colours count.

## Dark scenes without coloured bands

When an arena goes dark for a finishing move, only the first few brightness steps of an 8-bit picture are left. Red, green and blue round to whole steps at different places, so a brown wall broke up into red, green and purple patches. The picture is now drawn with 10 bits per colour, and the last step to 8 bits varies the rounding from dot to dot. No dot moves by more than a few steps out of 255.

The darkness itself is the original's: it pulls black fog in to 10 units around the camera. [Dark Fatalities](#options-of-our-own) in the options turns it off.

Which lamps and fog reach an object follows its `light_flags`, as in the original. An arena without its flags gets neither, which is how finishing moves once stayed lit in matches started from the menus.

## Moving scenery, blood and flat effects

The GameCube program starts several small services once, between its menus and a fight. The port starts fights its own way, so each has to be started by hand: pictures that scroll across scenery, such as clouds, water and flames, blood that stays on the floor, and the zones that set off a death trap. `prepare_arena_effects` and `start_uv_scroll_proc` do this. The Slaughterhouse's grinder is started by the game's own code, but the camera that follows it has another number in the PS2's script than in the GameCube's, so the port looks it up by name. We compared the script numbers of all arenas: only the Slaughterhouse's differ.

Flat effects such as sparks turn to face the camera. They look up where it is in RenderWare's frame, which has to be marked as changed whenever a finishing move places the camera directly.

A script can hide a fighter, as when the statue in Golden Desert lands on them. `src/stage.c` passes that on to the renderer.

Jade's boomerang and Ashrah's wooden doll are models with a single bone that the game never sets up. RenderWare then draws the model as one stiff piece, and so does `src/arena.c`; for a while it left them out.

## The PS2's lighter picture

The PS2 game draws every finished picture once more, health bars included, as `picture x 122/128 + 14`. Blacks become dark grey and contrast drops a little. We do the same, because the arenas and fighters were made to be seen this way. Deep Blacks in Game Options, Video leaves it out.

The PS2 also keeps only 5 bits per colour, and dropping the rest makes every shade about 4 out of 255 darker. We draw with full precision, so for a while our picture was that much too light everywhere, and its colours paler. `level` in `src/renderer.c` now takes it off. In the same view of the Sky Temple's lower stage, the dark shades that fill most of the picture are the PS2's.

## CRT look

João compared the port with a real PS2 on a CRT: our colours were muted, and fire and lightning hardly glowed. In the same arena the PS2 sends out the same dark picture as we draw, so it is the television that makes it vivid. CRT Look in Game Options, Video does what the television does, from Off in steps of 10% to 100%.

- **Brighter middle shades and stronger colours.** This is most of what João's recording of the CRT shows: the floor of the Beetle Lair is middle grey instead of nearly black, and its banners are a strong red. Black and white stay as they are, and hues are kept. At 100% the picture comes near the recording, judged by eye; a phone's camera changes shades too, so it cannot be measured exactly.
- **A tube's darker shadows.** We work out the light a tube would give (a power of 2.4) before that. Without HDR, a screen darkens shadows itself, so only the difference is added.
- **A little glow.** Only really bright places, such as fire and lightning, light up what is around them, worked out on a picture a quarter as large (`tube_glow` in `src/renderer.c`). The first version let everything glow, and João found that it looked greasy and blurred.
- **It starts at 20%** on a Mac and a PC. On the Apple TV it starts off, as some arenas leave little time to spare there and its cost is not measured yet.
- There are no scan lines and no softening.
- It takes about 1 ms more per picture at 4K on a MacBook Air, and 0.3 to 0.5 ms at 1920x1080 on a GTX 960.

## Texture filter

The game's textures were drawn for a television, most of them 128 or 256 dots wide. On a sharp screen their edges show as steps. The graphics chip makes each texture twice as wide and high the first time it is drawn, by a method that follows edges, and sharpens it lightly (`finer` in `src/renderer.c`). A new dot never gets a colour outside those of its four neighbours before the sharpening.

- **Everything gets it**, letters and menus included. Only videos and the highlight pictures on metal do not.
- **Only the nearest view changes.** It replaces a texture's finest level alone. From where the original's own dots are enough, those are shown, so distant scenery cannot change.
- **It costs memory rather than time.** A filtered texture takes about four times the original's memory, and the original stays beside it so that switching is instant. On a GeForce GTX 960 at 1080p, a picture takes 0.15 to 0.3 ms longer, and the first switch in a fight stops the game for about 0.1 seconds.
- **It is on from the start** on a Mac and a PC, and off on the Apple TV, where the cost is not measured yet. The settings keep "no choice yet" apart from ON and OFF, so this can change without overruling anyone.

We also tried Real-ESRGAN, an AI model, on the 3,541 textures of fighters, arenas and Konquest. The result took 388 MB, could not be checked by eye, wiped away some of the grain of sand and stone, and was barely noticeable in play. So we dropped it.

## HDR

On a screen with room above white, HDR in Game Options, Video lets fire, sparks, sword trails, magic and the brightest highlights shine brighter than white. It is off by default. Turning it on opens a setup with seven strengths and an example of each. Everything else keeps its brightness and colour.

- The original never went beyond white, so the port has to choose what shines. Nearly all its light effects are added to the picture instead of drawn over it, and what adds is light. The same rule covers all arenas and finishing moves, with no list to keep.
- The picture is still mixed exactly as without HDR, in the same steps up to white. Its fourth channel, unused before, collects how much light was added at each dot, and what is drawn in front takes that away again. Letting the colours themselves go beyond white would be simpler, but smoke in front of a fire would then come out brighter than without HDR.
- Only at the end does each dot get brighter, by that amount and by how bright it already is. So thin haze stays as it is, and the brightest dots approach the screen's limit without reaching it.
- Added light alone left fire and weapon trails too modest, so flames, embers, lava, lightning and weapon trails shine several times stronger, Scorpion's flaming sword trail most of all. They are found by the names of their pictures (`glare_of` in `src/assets.c`).
- The eyes of Scorpion, Sub-Zero, Smoke, Sindel, Tanya, Hotaru, Havik and Shao Kahn glow, in all of their costumes, Raiden's red in this game's outfits and blue-white in Deadly Alliance's, and Noob's both as a shadow and as a man. Ermac has a faint green spark on each eye from the game itself; with HDR it is drawn once more as added light, so it is a little more vibrant. A strong glow of our own was too much for João. Only the part of the head's picture that the eyes are painted on does (`give_eyes`), so nothing shows from behind or on the rest of the head. Shao Kahn's mask has no eyes, only sockets, so light fills those. The hood of Havik's other outfit hides his eyes from most angles, so they light his face too. Without HDR all are as in the original.
- Videos stay as they are. With HDR off, or on a screen without room above white, nothing here applies.
- It takes 1.2 to 1.5 ms more per picture at 1920x1080 on a GTX 960. 
- SDL does not tell an Apple TV's HDR, and tvOS gives no usable brightness for the television. The port asks tvOS whether the television has HDR, and the setup asks the player to raise a square until it no longer stands out from the brightest white. The picture itself goes out the same way as on a Mac.

## Bruises

A fighter who is hit often gets a bruised and bloody face, in four steps. The game changes the face's picture for that, and until the outfits were added we read a fighter's pictures only once, so nobody showed it.

## One fix to the original picture

In the Beetle Lair, the corridor behind the closed door runs behind the windows to its left. Up close, the PS2 shows it as a dark slab outside. We draw it only where it is seen through the doorway, so the windows show sky. This is the only place where we knowingly leave the original's scenery.

## Menus, arcade mode and profiles

These are the game's own code. The menu engine reads the disc's screen files, so layout, letters, pictures and sounds are the disc's. Character select is the exception: it has [the GameCube's layout](#goro-and-shao-kahn-beside-the-ps2s-fighters) with either disc.

- **From one screen to the next**, the console took down everything it had built and kept some of its variables. We put all of the game's memory back to how it was at the start and carry over what the console kept (`src/flow.c`, and `OUTLIVES` in the game's code). A screen therefore cannot be disturbed by the one before it. If something is forgotten between screens, look there first.
- **Shape.** Menus were made for a 4:3 screen, and most of their pictures end just past its sides. In a wide window they fill the width, and nothing is stretched out of shape. At 4:3 the layout is the original's.
  - Lists, dialogs and grids keep their size and stay in the middle. On the main menu, the banner and the list stand at the left edge and the fighter at the right one. The half-hidden pills on the select screens stay at the edges.
  - Clouds and mist repeat further out, plain shades reach the edge, and painted scenery goes on in a mirror. On the options pages the building stands at the right edge, and the mountains and the lake go on to the left.
  - `Places` in `src/screens.cpp` says which picture does what, and `native_widen` in `src/sprites.c` does it.
  - The main menu's painting and its fighter end just below the PS2's 448 lines, and our screens have 480. The painting goes on below in a mirror, and the fighter stands 28 lines lower, so neither leaves a dark strip.
  - Windows wider than 16:9 show the menus at 16:9 in the middle. The scenery would need too much mirroring to fill them.
  - Fights, the opponent tower and the champion picture fill any width. Endings, title pages and Kontent's full pages stay 4:3, because each is one finished picture. An ending watched from Kontent is played on that wide page, in the middle, where the whole width of its picture shows, as in the original's widescreen mode. Over a fight, the pause menu's dimming covers the full width.
- **Arcade mode** is the original's from the tower to the ending and the credits, with its difficulty steps, continue screen, clock and koins.
- We compared one fight with an idle player against the PS2 version at the default difficulty. The computer took health at about the same pace: a quarter to a half in 40 seconds.
- All 26 fighters and all 22 arenas are open from the start. The original unlocks some of them in other game modes, which are not ported.
- Letters are enlarged on modern screens. Each is kept to its own part of the picture, or slivers of its neighbours would show.
- Entries for parts that are not ported yet are still in the menus. Choosing one leads back to the main menu.
- The PS2's Kontent list has a demo of another game, Area 51. The GameCube's leaves it out and moves the credits up, and we do the same to the PS2's (`KontentList` in `src/screens.cpp`).
- **One press, one screen.** The console took a while to load the next screen, and by then a button was up again. Here the next screen is there at once, and one press used to lead from the logo past the opening and the title screen into the main menu. A button that is still down when a screen comes up now counts only after it was let go (`fight_new_screen` in `src/fight.c`).
- **Quit Game** is a line of our own below the main menu's last one, because a console has a power button instead. It is a copy of the Puzzle Kombat line (`QuitLine` in `src/screens.cpp`), and the original's lines stay where they were. It fades out and closes the game without asking, since nothing is unsaved in the main menu.
- **The first screen, with GameSpy's name on it, can be skipped** with the buttons that skip the films after it. The original shows it for five seconds.
- **Edges.** Cut-out pictures have a colour, mostly white or black, where nothing shows. Enlarging them for a modern screen mixed it into their edges, as thin pale lines on roofs and hills. The renderer now gives those dots the colour of the picture next to them (`clean_edges` in `src/renderer.c`).
- **Fighting style names** at the start of a fight are skipped while a loading picture is still up. Ours could end a moment after the fight began, so the fight now waits for it.

### Finishing moves in the move list

The original keeps finishing moves out of its move list. We added a page for them after the special moves, with the two fatalities, the hara-kiri and the distance for each.

- The inputs are not a list of our own. `finisher_inputs` in the game's `moves.c` reads them from the tables the game compares button presses with, and the distances from each fighter's own numbers. So the page cannot disagree with the game.
- The distances of all fatalities fall into three groups: 0 to 2, 2 to 4 and 5 to 9. The page calls them close, sweep distance and far.
- The page's sign is on the discs, unused, drawn in the lettering of the other signs.
- We checked all 78 inputs by pressing them in a fight: `MKD_FINISH=0,11` presses what the page says for the first fatality, `12` the second and `13` the hara-kiri.

- **The champion picture** has 448 lines, the height of the PS2's screen. Our screens are 480 high, so it left a gap at the top. We enlarge it to the full height, and on wider screens up to 16:9 to the full width, which cuts about 5% off its top and bottom.

### Options of our own

The original has one page, Gameplay, for everything that is not sound, picture or controller. With our own settings it had 13 lines, so it is now a page for each topic, chosen straight from Game Options:

| Page | Lines |
|---|---|
| Kombat | Kombat CPU, Rounds to Win, Round Time, Death Traps, Blood Level, Dark Fatalities, Detailed Tower, Random Tower, Minigame Every |
| Chess and Puzzle | Chess CPU, Puzzle CPU, Puzzle Rounds, Puzzle in Front |
| Konquest | Waypoints |
| General | Skip Loading, and Top Shelf on the Apple TV |

- `option_topic` in `settings.c` says which page a setting is on. A new setting needs a line there and in `extra_options` (`src/screens.cpp`).
- It is still the original's page. It shows only the topic's lines, and Reset only resets those. Where and how settings are saved has not changed.
- The list in Game Options is shared with Kombat, Kontent and Profiles, so its lines get events of their own for Game Options (`ListMenus` in `src/screens.cpp`). Each says below the list what is behind it, and coming back from a page, its line is chosen again.
- Profiles is the last line of Game Options and no longer one of the main menu. It shows the original's list with Create, View and Delete Profile, and the back button leads from there to Game Options.

These lines are not in the original:

| Line | Default | What it does |
|---|---|---|
| Dark Fatalities | On | The original darkens the arena during finishing moves. Off keeps it lit |
| Skip Loading | Off | On goes through a short black screen in place of the loading pictures, which the original keeps up for a set time |
| Detailed Tower | On | [The arcade tower with full models](#the-arcade-tower). Off is the original's |
| Random Tower | Off | [Other opponents each time](#the-arcade-tower). Off keeps the original's 14 towers |
| Minigame Every | 5 fights | [Test Your Might and Test Your Sight between fights](#minigames-test-your-might-and-test-your-sight). Only with Deadly Alliance's files |
| Waypoints | On | [Fast travel in Konquest](#konquest) |
| Puzzle in Front | On | Puzzle Kombat's boards and pieces cover the fighters. Off draws them behind the fighters, as the original does |
| Top Shelf | On | Only on the Apple TV: the home screen shows [the shortcuts](#apple-tv). Off shows the game's title picture there |

- The lines are copies of the Death Traps line, made when the screen is loaded (`ExtraOption` in `src/screens.cpp`), so they look, sound and light up like the others. A page has the original's eight places. With more lines than that, they move through them as the player goes up and down. The game's own small arrow, turned, shows where there is more. The water reflects the lowest three lines on the page, as in the original.
- They are saved in places in the profile file that the original leaves at zero, and zero means the default. Older files therefore stay valid. Minigame Every is where the console kept its colour setting for red, which is 50 in every older file and also means the default.

The Video page set up a television: contrast, brightness, widescreen, progressive scan and the picture's position. The port sets the picture's shape from the window, and the others did nothing, so they are gone. The page now holds four lines: Deep Blacks, off by default, which leaves out the PS2's lighter picture, [CRT Look](#crt-look), [Texture Filter](#texture-filter) and [HDR](#hdr).

### Options in the pause menu

The pause menus of the fights, Chess, Puzzle and Konquest have a line OPTIONS that the original does not have. It opens a page at the side of the paused picture, without the menu's dimming, so each change shows at once.

- It has the same topics as Game Options, as far as they have something to change here: Kombat, Audio, Video and Controls. Back goes from a topic to their list, Start closes it all.
- It holds what can change in the middle of a game and leaves the game itself as it is: CRT Look, Texture Filter, HDR, Deep Blacks, Blood Level, Dark Fatalities and the five volumes. Without blood there are no fatalities, so the page only goes from Low to Max; None stays in Game Options, and the line is away while it is chosen there.
- The line is a copy of the menu's last one, and each mode's lines are spread anew (`PauseLine` in `src/screens.cpp`). The page is our own (`src/pauseoptions.c`).
- The page's window is built from the pause menu's own pieces, which are in memory in every mode: roof, sides, foot, the line under the title, the textured background, the letters and the light behind the chosen line (`src/window.c`). They stand to each other as in the menu and only the straight parts are longer, so Konquest gets its red cloth and the other modes their brown leather and the dragon. The quest list uses the same window.
- Music and surroundings go on while the page is open, and sounds that are already playing follow a new volume. The original only used it for the next sound.
- The page saves its own settings when it closes, and nothing else that may have changed since the last save.
- **Online**, only the player who paused sees the page and changes only their own game. Blood Level and Dark Fatalities are the host's rules, so they are not on it. HDR turns on without its setup. The page is part of what both computers play, by the buttons alone, so they stay in step; the changes are saved after the match.
- The Krypt has no pause menu in the original, and so no such line.
- For tests, `MKD_VISIT=180` goes to each waypoint of the realm in turn and unlocks it, `MKD_ONLY=,3,7,` only to these, and `MKD_NEAR=0.5` stands on them. `MKD_WAYPOINTS=1` prints what happens, `2` has all of them unlocked and `3` turns the setting off. `MKD_SPOTS=x,z,x,z` prints open places near those.
- For tests, `MKD_TOUR_END=n` stops Konquest's automatic play after n ticks and leaves the rest to `--input`, and `MKD_STAY=1` goes on after an online match.

### The arcade tower

The original shows simplified models from Konquest on the tower, and Onaga only once you reach him. We show everyone's full model, with moving hair and clothes, and Onaga at the top from the start.

- Poses, places and camera are the original's. The poses were made for the simple models' skeleton, so `full_model_bones` in `ladder.c` says which bone is which. Hands are set apart, because the simple models have no fingers.
- Each fighter's own script says which hair and clothes move, as in a fight. It runs with a stand-in player, so it must not reach for a match (Baraka's blades and Jade's boomerang did).
- Each stands on a ledge at a different height, so cloth there stops at the wearer's own ledge and not at the arena's floor.
- Other outfits are set up on copies of joints, made for limbs that come off. Cloth hung there needs the joint that was copied worked out too, or sleeves turn into long stiff rods.
- **Random Tower** (`draw_random_ladder` in `ladder.c`) draws six different fighters for every new tower. Noob-Smoke and Onaga keep the top two places, and Onaga his arena.
  - Every other opponent, on average, wears one of their other outfits, Deadly Alliance's included.
  - The arenas are Deception's and, with that disc, Deadly Alliance's, whose own pictures go on the tower.
  - It picks from the fighters, outfits and arenas that are open, so whatever is added later takes part by itself. Goro and Shao Kahn, who are on none of the original towers, do too. They have no simple model and always stand there with the full one.
  - With Detailed Tower off, the simple models only have the usual clothes, also for an opponent who comes in others.
  - Losing and going on keeps the tower.
- It adds about 37 MB and one frame of about 80 ms while the screen is black. Drawing takes less than a fight does.

### The Krypt and Kontent

The Krypt, its prices, its prizes and the Kontent pages are the game's own code and data. We compared the stones, the wallet, the dialogs, a reward page, and Kontent's pictures and biographies with the PS2 version in an emulator.

- **Differences between the discs.** The two consoles' versions differ in lettering, brightness, buttons and the list of prizes. With the PS2's files we follow the PS2: gold and silver lettering, letters and koins on the stones at about half the GameCube's brightness, triangle to leave, and biographies in larger letters in a narrower column. With the GameCube disc alone, those details are the GameCube's.
- **Koins** come from arcade fights, only with a profile, as in the original. A whole tower pays 2,250 at the default difficulty.
- **Koffins that stay shut.** 73 of the 400 need a key from one of Konquest's gold chests, as in the original.
  - 51 of them hold something the port has open anyway: fighters, second costumes and arenas, those of Puzzle Kombat too, and Shujinko's moves. In Konquest itself he has only the moves you opened here.
  - The other 22 hold ten biographies, six pieces of music, five practice videos and a storyboard.
- **Wide windows.** The open wallet covered the labels next to it on a 4:3 screen. On a wide one they would stick out, so they are hidden while it is open.
- **Kontent's pictures** have 448 lines, like the champion picture, and are enlarged to the full height in the same way.
- **A bug of the original's:** the longest descriptions in Kontent are over twice the size of the space the game writes them to. The space is larger here (`temp_string_buf`).
- **Memory.** The Krypt's pictures fill 175 MB. Files over 64 MB are read piece by piece and not kept in memory (`src/files.c`).

### Chess Kombat

The rules, the computer's play, the spells and the camera are the game's own code. We compared the board, the menus and the way into a fight with the PS2 version.

- The PS2 shows whose turn it is with a sign at the top of the board. The GameCube has the pictures but never shows them. We show the sign with either disc.
- Seven texts are in the PS2's program and not in its text file, such as "TAKES THE SQUARE". We supply them for the PS2's files (`mk_chess_string` in `mk_chess.c`).
- Both consoles draw the results picture so low that its foot is cut off. We moved it up, and its texts with it.
- Goro and Shao Kahn can be pieces with either disc. `tools/bosses.py` adds them to the PS2's list of pieces.
- The board's music is named in the board's own table in the disc's script, so its number is the disc's own and is not translated (`CHESS_MUSIC` in `mk_chess.c`).
- The console keeps parts of the board's files in memory during a fight. Here every change of screen starts from a clean state, so those parts are loaded again, and `OUTLIVES` marks what the match has to remember.

### Puzzle Kombat

It is the game's own code, with the PS2's numbers for pictures and sounds where the two discs differ.

- **Shape.** The board is laid out for 480 lines as on the GameCube, with the PS2's pictures, so its pieces are square. The PS2 has 448 lines, which makes everything about 7% taller on a TV.
- **Wide windows.** The boards stay in the middle, and the place behind them grows evenly to fill the width, so a little of its top and bottom is cut. The Puzzle Champion picture shows its full width, a part of which the console cut, with black at the sides. Filling the width would have cut the logo.
- **NEXT.** The PS2's program puts the coming pieces two pixels further right than the GameCube's, in the middle of the PS2's frame. With the PS2's pictures we do the same.
- **Sounds.** The winner's name, the places' sounds in the fatalities and a fighter's fall need the disc's own numbers, see Sound. Some sounds of the ordinary fights, such as a fighter's own special moves, stay silent here with the PS2's files: that game asks for them too, but its list for Puzzle Kombat does not load them.
- **Order of drawing.** The original draws the boards and pieces behind the fighters, who sometimes hide the playing field. We draw them in front, and the option Puzzle in Front turns that off. The place itself always stays behind the fighters, and so do the boards during a fatality, when they are only a dark backdrop. `sprites()` in `src/scene.h` lists the layers.
- **All twelve fighters** are open from the start, like the fighters of the other modes.
- **Idle players.** When nobody presses a button for a whole round, the match ends and the title loop starts. The original does this too.
- **The GameCube's weights** in the Beetle Lair are blank. "1 TON" is written only on the PS2's.
- Two mistakes in the original's code read or wrote outside of their memory without harm on a console: counting the pieces of an empty column, and a message that outlived its match. Both are fixed.

### Minigames: Test Your Might and Test Your Sight

*Mortal Kombat: Deadly Alliance* (2002), the game before this one, has both. Its disc is optional. With it, the two are lines of Kontent, above Kredits (`tests` in `src/screens.cpp`); without it, those lines are not there. For a while they had a page of their own, Minigames, in the main menu.

- **From its disc.** Both games keep their files almost alike. `tools/deadly_alliance.py` brings the rooms, objects, crowds, movements and sounds up to Deception's format, in `data/tymight.ssf`, `data/tysight.ssf` and a bank of sounds for each. Only the USA PS2 disc is read so far.
- **What is shown over them.** Both have Deadly Alliance's own display: the bars with their skulls, the wooden boards, the clock, the signs and the large words, at the places its program has (`src/might.c`, `src/sight.c`). For a while they had Deception's bars, ring and letters, but the originals suit them better. The pause menu, the pictures of the buttons, the dust and the flames in the rooms are this game's.
- **Sounds as in a fight.** Both load what a fight loads, so the fighters' voices and the sounds of the pause menu are there. The original's announcer says nothing about a win or a loss in Test Your Might, except when both of two players fail; there it is the fighter's shout, a fanfare and the crowd's jeers. The end waits until the fanfare is over, or for a button.
- **Kenshi is blind.** In Test Your Sight, Kenshi listens with a hand to the ear while the jars change places, as in the original.
- **Written anew.** The rules follow that game's program. For Test Your Might (`src/might.c`): ten seconds, how much each press adds and how fast the bar falls, how high it has to be for each object, the five camera flights, the lamps, the dust and the koins. For Test Your Sight (`src/sight.c`): three to six jars, how many times and how fast they change places, the camera that sways from the fourth level on, five seconds to choose, and the koins. Winning leads to the next level, losing to the one before.
- **Buttons for the jars** are shown as those of the controller or keyboard in use, in the original's order: on the PS2's controller square, cross, circle and triangle, with L1 before them and R1 after them when there are more jars. Two players see one row, or one each with their names if they hold different things.
- **Not skippable there, but here:** a button ends the camera's flight and the opening words of Test Your Sight.
- **Deception's fighters** do the movements of Deadly Alliance's. In Test Your Might, those who are new move like the one there who is most like them.
- **Two players** stand side by side. The second one joins at character select, as in arcade mode.
- **Between fights** (`src/between.c`), as in that game: in Arcade and Versus one of the two comes before the next fight once enough fights are over, Test Your Might first, then in turns. A lost fight counts too. MINIGAME EVERY in Game Options, Kombat, goes from 3 to 10 fights or off; that game's 5 is the default. The players keep their fighters, and only people play, not the computer's fighter. Never online.
- **Koins only there.** Each win between fights pays silver or onyx koins, by chance, as many as that game gives. In Test Your Might each of two players has a chance of their own, in Test Your Sight both play for the same. Played on their own from the menu they pay nothing, and the boards show none.
- **The level between fights** is kept in the profile, as in that game, one for each of the two (two bytes of the profile that Deception leaves at zero). Of two players, the one who has come further decides. That game's counter starts at -1, so its first one comes a fight later than the setting says; ours does not.
- `might_begin()` or `sight_begin()` and the select screen are all it takes to start one, so that they can be opened from other places later.

### Motor Kombat

*Armageddon*'s kart racing, as a mode of its own. It appears in the main menu once `tools/armageddon.py` has read it from that disc.

- **The race** is written anew in C from what the original does (`src/motor.c`, `motorarms.c` and `motorland.c`). Whole races were compared with the original's own code, step by step, and gave the same numbers.
- **All of a race is in one block without pointers** (`Race` in `src/motor.h`), with room for eight karts and four views. So it can be copied and taken back, which playing online would need.
- **What is seen and heard** only listens to the race (`motorhud.c`, `motorfx.c`, `motorsound.c`, `motordriver.c`, `motorthings.c`), and never changes it.
- **Split screen:** two halves one above the other, as in the original. For three and four there are quarters, from tables that are on the disc though its menus never offer them. The third and the fourth join with Start where one picks a driver.
- **One change to the original:** its list at the end could put somebody else first after a close finish. Here the winner always leads it.

### Motor Kombat's screens

The window where one picks the track, and what is shown while it is read, are Armageddon's screens in this game's look:

- **The tracks' window** has the frame, the arrows and the name plate of the window with the arenas, in the same places (`motor_window` in `src/screens.cpp`). Armageddon's own pieces are used again for them, so what the window does, its sounds and the mouse stay as they were.
- **The loading screen** keeps the drivers passing by. The band is as high as the pictures before a fight, between the same two lines, with the same bar (`motor_wait`, and `meter_up` in `src/motormenu.cpp`). It gets darker towards the bottom, because the bar can't be read on snow otherwise.
- With only the GameCube's disc, the letters and the pictures of buttons go by that disc's names.

### Motor Kombat's koins

Armageddon has one kind of money, so its koins are all red, and each spot on a track always has the same one. Here they are the six kinds that the Krypt takes:

- **The koin** is Armageddon's own model. The red in its picture is turned into the colour of each kind when a race begins, and so is the cloud around whoever takes one (`dye` in `src/motorthings.c`, `motorfx_dye` in `src/motorfx.c`). Nothing new is kept on disk.
- **Where and when.** They lie only on the original's spots, six to nine on a track. Which of them have one is up to chance: a koin that is taken is gone for everybody, and another one comes 8 to 20 seconds later. One that nobody takes makes room for another after a while, but never while a player is close.
- **Which and how much.** Jade, sapphire and ruby come a quarter of the time each, gold, platinum and onyx one time in twelve each. Each is worth 5 to 100.
- **Whose.** The computer's drivers leave them alone. The first and the second player's go to their profiles at once, and are saved when the race ends or is left. The third and the fourth have no profile, so theirs only count for the display.
- They have a chance of their own in the race's state (`koin_seed`), so the race itself still goes exactly as the original's.

### Deadly Alliance's stages

The same disc adds fifteen stages to the arena choice, after Deception's own: House of Pekara, Wu Shi Academy, the Palace Grounds, Shang Tsung's Palace, the Lost Tomb, the Nethership, the Acid Bath, the Lin Kuei Temple, the Lava Shrine, the Dragonfly, the Drum Arena, the Lung Hai Temple, the Sarna Ruins, Moloch's Lair and the Portal. Those that Deception already has, such as Kuatan Palace, are left out. Deception has a Portal too, but another place, so this one is called DEADLY ALLIANCE PORTAL. Without the files they are not listed.

- **Ordinary arena files.** `tools/deadly_alliance.py` writes each as an arena of Deception, `data/da_*.ssf`, with its lamps, fog, walls and size from that game's program, and its sounds in a bank of its own. What the program did besides is in `src/stages.c`: ghosts, hail, lightning and thunder, flames, souls, a ship that rides the waves, snow, falling rocks and lava, beating wings, a crowd and its drummers, rowers, waterfalls, a tornado and blowing sand, wood and scraps that fly out of a portal, a boat that rocks, and walls that hide when the camera is behind them.
- **The statues in the Lost Tomb** rock when a fighter walks into them and break when hit. They are breakable obstacles of Deception's own kind, so the computer's fighters know them too. The six spires of ice in the Lin Kuei Temple work the same way: hit one, or throw somebody into it, and its top falls and shatters. Obstacles have to be numbered from 61 on for that; the game does not report the lower ones.
- **The columns in Moloch's Lair** break when somebody is thrown at them, and the skull on top falls off and takes the foot with it.
- **Its torchlight** needed a lamp that shines from one spot, which Deception's scenery does not have. The renderer now gives scenery one such lamp.
- **People and things with bones** in the scenery, such as the drummers, stand in the scenery's lamps. Those with their light painted on them, such as the tornado and the Dragonfly's wings, keep it.
- **The Acid Bath's statues** spit at whoever stands before them, and it costs life.
- **No lamp for some parts.** Scenery whose models say so takes no lamps and no light all round, such as the sky and hills of the Palace Grounds and the trees of Wu Shi Academy. The ground of the Sarna Ruins and the Dragonfly takes none either, as that game's program turns them off there.
- **Fog** also colours what lies behind everything, and the Dragonfly's sky fades into it.
- **The pace of moving things** is that game's, which moves most of them every other tick: the small drummers and the rowers play at half the speed their animations suggest. The big drummer's beats follow the tune.
- **A second texture layer** lies over many walls and floors, mostly shadows and reflections. It is drawn as that game does, in all of them. What the ice mirrors is drawn before the ice.
- **The weather on the Nethership** is that game's: rain three times in four, and otherwise waves that break over the side.
- **Music** is the stage's own: its tune during the rounds, one for the finishing move and one for the end.
- **Where the fighters start** is that game's: the same side in every stage. They stand as far apart as in Deception's arenas.
- **Pictures for the arena choice** are not on that disc in a form we use. `tools/stage_pictures.py` takes them with the game itself at the end of a build.
- **Only by choice.** The arcade ladder, unless [Random Tower](#the-arcade-tower) is on, and random arenas keep to Deception's, and the stages are not offered online, as the other player may not have the disc.

### Outfits

One button on the character select, square or X, changes the outfit of the fighter one is on. The large picture and a line above the name show which it is, and holding Start while choosing still gives the second outfit. With only the GameCube disc square goes back, so circle does it there; on an Xbox gamepad it is X with either. A click or touch on the large picture works too, and Play/Pause on the Apple TV's remote.

- **From Deadly Alliance** come both outfits of Raiden, Scorpion, Sub-Zero, Li Mei, Kenshi and Bo' Rai Cho. `tools/deadly_outfits.py` brings them into the shape Deception's have and writes `data/outfits.ssf`. The fighter's own file is still loaded, for the weapons, wounds and movements; the outfit goes on top of it, where things are looked for by name first (`src/sections.c`).
- **Limbs.** In Deception's models each part that can come off is a small skeleton of its own. Deadly Alliance's have one for the whole body, so the tool cuts it up in the same fifteen places, and the cut ends come from the fighter's own outfit.
- **Loose cloth** hangs as that game's program sets it up. `src/outfits.c` has those steps as tables.
- **Effects.** The fire on Scorpion's skull, the lightning about Raiden with its crackle, and the mist behind Sub-Zero's arms are that game's.
- **The dark Raiden's lightning is red.** In this game's outfits he also has the lightning that Deadly Alliance puts about him, and it, his moves and his fatalities are red; in Deadly Alliance's outfits it stays blue. The pictures are turned red as they are read (`turn_red` in `src/assets.c`) and blue tints as particles are drawn. All of it hangs on `outfit_dark_raiden` in `src/outfits.c`: when that returns 0, he is as on the disc.
- **Faces** move as that game moves them, since each head has bones of its own for it. With Deception's movements the burning skull's jaw hung open.
- **The same outfit twice:** the second player gets its other colours, as in both games.
- **The Monster** is in Deception itself: `freak.ssf`, a skin of Scorpion's that can otherwise not be chosen. It is there without the other disc. No disc has a picture of him for the character select, so `tools/stage_pictures.py` takes one with the game.
- **Not locked.** Deadly Alliance's outfits and the Monster are there from the start. Deception's second ones still come from the Krypt.
- **Where:** in every mode with that character select, also online, where both players' games have to be made from the same discs anyway. Puzzle and Chess Kombat keep their own.

### Konquest

It is the game's own code, with the scripts, people and realms of whichever disc you have.

- **What was tested.** `src/tour.c` plays the story by itself, for tests. It puts Shujinko at the green beam, talks to people, uses doors and chests, and answers every question. It has reached the ending with both discs' files. It counts lessons as passed. With `MKD_FIGHT=3` it really fights the fights with random buttons, loses most of them and tries again.
- **Not harder to unlock.** Fighters and arenas that Konquest unlocks on the consoles stay open from the start here.
- **Shujinko's special moves** are open everywhere else, but in Konquest he starts without them and gets them from the Krypt, as in the original. One of them, Liu Kang's bicycle kick, has another number in the PS2's script than in the GameCube's. We compared the numbers of every fighter's moves, and it is the only one that differs.
- **Walking.** The stick's dead zone and range are the PS2's: walking when it is tilted a little, full speed only at the edge. The GameCube's program, made for another stick, reached full speed at half tilt. Speeds, turning and the camera are the same in both programs; the camera falls behind a running Shujinko in the original too.
- **Lessons** have the trainer's voice and music. The scripts ask for sounds by the disc's own numbers (`disc_snd_req`).
- **"Press X to skip"** stands in the upper black bar in conversations as in story scenes, where the GameCube's program puts it. The PS2's height for it was meant for its 448 lines.
- **Houses.** All houses of a realm stand in the same place, each with its own chests and items. The game lists only those of the house you are in, and the port draws them only from then on; before, it drew those of every house at once.
- **People out of sight.** The game takes away whoever leaves its 4:3 view and keeps the figure for the next person who needs it. The port draws a wider picture, so it takes people away 3 units beyond the picture's edges instead, and allows 24 people at once instead of 15. It also draws only the figures that the game counts as shown; before, some stood frozen where they had been taken away. People who come into view more than 40 units away fade in, where the original shows them at once. For tests, `MKD_PEOPLE=1` reports anyone who comes or goes at a blow, and `MKD_TOUR=w` walks about.
- **Talking to someone who is not there yet.** Somebody without a figure can be spoken to for a moment. The original then waited for the end of a text that never came, and the game froze. The port lets it go, and you can speak to them once they show.
- **Shadows and camera** follow the PS2's program where the two consoles differ.
- **Painted colours.** Each corner of a realm's scenery has a colour painted on it. The PS2 counts 128 as full strength on the ground and 255 on houses, trees, water, flames and portals. The GameCube's files hold the same colours at half strength, so we double them. After that every part has the PS2's values with either disc.
- **The green beam** goes away when you stand in it, as on the PS2, which leaves out triangles that reach far outside the picture.
- **Leaves** of trees are drawn without blending, as on the PS2. We leave out their faint rim, which would show as a black outline at today's resolutions.
- **Wide windows** show more of the world at the sides. The ending is played in the same world, so it fills the window too, unlike the fighters' endings.
- **Profile.** The original forgets the profile after Konquest and after two-player modes, and asks for its kode again. The port goes on with player one's; see the next points.
- **No kodes.** A kode kept a profile on a shared memory card from others, which a computer has no need for. The original already shows a list when several profiles have the same kode, so the port treats every kode as fitting (`plyrprofile.c`) and shows that list at once. One free profile is loaded without a list. In the main menu, L1 or U opens the list also with a profile loaded, and so does a click or a tap on the profile at the bottom; leaving it keeps the profile that was there. On the screens where fighters are chosen L1 and U do the same, as in the original, which says nothing about it there. The stored kodes stay as they are, and new profiles get the first button six times, so an older version still opens them.
- **Default profile.** View Profile has a button that makes the shown profile the default, which is loaded when the game starts. The first profile made on a device becomes it. It is a setting of the device and does not sync: it is kept in four bytes after the game's settings that the console leaves unused (`src/profiles.c`).
- **First start.** The console began by showing what is on its two memory cards. That screen returns only while there are no profiles, and offers to create one or go on without. It waits, and shows profiles that arrive from the player's other devices in the meantime. Creating a profile asks for a name and an icon; the kode, its confirmation and the choice of a memory card are gone. A profile's number is random on every device, because syncing tells profiles apart by it.
- **Leaving the list.** The program is the GameCube's and the menus the PS2's. The triangle closed the list on the screen while the program went on waiting for the GameCube's button, and the next choice went wrong. It now listens to the button that the screen uses.
- **Saving.** "Save and quit" is in the pause menu. The game also saves when you go to another realm. With Konquest in it, the file of profiles grows from 12 KB to about 76 KB.
- **Waypoints and fast travel** are ours (`src/waypoints.c`). 38 teleporters stand in the realms, five to seven in each. Stand on or beside one and press the button that talks to unlock it. Each gives 100 koins once.
  - They are Chaosrealm's own teleporters at under half their size, read from the disc, with their lights in one colour for each realm. They are dark until unlocked; then they glow and sparks rise from them. The light is the green beam's model in that colour.
  - An unlocked one opens the map, and so does the usual button. Choose a waypoint with the directions and confirm, or click or touch it. The realm's clock does not move.
  - The map also shows the other realms you have been to, if you unlocked a waypoint there and could leave through the portal at that moment. The Earthrealm of Shujinko's youth is left for good, as in the story.
  - You cannot travel from inside houses, nor from Orderrealm's jail while the story keeps you there.
  - Which ones are unlocked is kept in the story's save, in five bytes that the original leaves unused, so it syncs like the rest.
  - They are on by default. Waypoints in Game Options, Konquest turns them off; what you unlocked stays saved.
- **The quest list** is ours too (`src/quests.c`). It is a page with the side quests of each realm, active ones first and finished ones below, opened by QUESTS in Konquest's pause menu or by a button on the map, which starts at the realm the map shows.
  - The game itself already keeps, for each of its "mini missions", whether it was started and whether it was completed, and has a line of text for almost all of them. The page only reads both, so it also knows what an older save has done. `src/quests.inc` says which mission belongs to which realm; three have no text on the disc and got our own words.
  - Only quests somebody has given you are shown. For the rest there is just the count, such as "4 of 9 found".
  - Quests of Shujinko's youth that he did not finish stand apart, because that Earthrealm cannot be entered again.
  - Main story steps and the parts of a longer quest are left out. The Chaosrealm cleric's quest counts as completed the moment it is given, so there the chest decides. Mavado's trade of koins is never completed and stays active.
  - For tests, `MKD_QUESTS=1` prints each page and `2` makes up a state for every quest. `MKD_STAND=x,z,angle` puts Shujinko somewhere, for instance in the way of who gives a quest.
- **The two discs' files.** The GameCube counts the bits of a word from the other end, so people's flags in its scripts are turned round (`NPC_FLAGS`).

### Saving

Profiles and options are saved when the original saves them, with one change: after every arcade fight you win and every versus match, not every fifth. The original spared a slow memory card, and closing the window could have lost the last koins. It also saves when a koffin is opened, when you quit to the menu, after an ending, and when you confirm options or a controller layout.

- The game still thinks it writes to a memory card with room for eight profiles, as on the PS2. Behind it is one file of about 12 KB, `profiles.mkd`, in the folder the system gives programs for this: `~/Library/Application Support/Mortal Kombat Deception Definitive Edition` on a Mac, `%APPDATA%` on Windows. With either disc the file is the same.
- Each save writes a new file first and keeps the one before as `profiles.mkd.old`. A damaged file is put aside and the older one is used.
- An Apple TV gives apps no lasting files, so there the same data goes into the app's settings, which may hold 500 KB. Konquest's places in the file are mostly empty, but with eight profiles they would take all of that, so anything over 32 KB is compressed there.
- We skip the screen that lists what was found on the memory cards at the start, because there is only one place to look.

### Sharing saves

A build made with `MKD_ICLOUD=1` shares profiles between a Mac and an Apple TV. It needs an app signed by a paid developer account, so it is off unless you ask for it, and everyone else's build stays as it was.

- **Where.** iCloud's key-value store: 1 MB for each app, kept by the system, there without a connection. Two apps share it if they have the same `MKD_APP_ID` and team. Apple documents it for App Store apps.
- **No device overwrites another's data.** That store keeps only the last thing written under a name, so each device writes under its own name and joins what it finds under the others' (`src/savesync.c`). Joining gives the same result in any order.
- **What is joined how.** Wins and koins are counted for each device separately and added up. Koffins and unlocked things are open if they are open on any device. Icon, buttons and other choices are taken from the latest change.
- **Konquest** is one story and cannot be added up. If one device had seen the other's story, the newer one stays. If both went on without knowing of each other, the later one stays and the other becomes a second profile, with everything that profile had then.
- **Koins spent twice.** If two devices without a connection spend the same koins, the balance stops at zero and there is no debt.
- **The first time** all devices' profiles are put together. Two with the same name are both kept, and one is shown with a number. With more than eight, the rest wait until a place is free. Each device keeps its file as it was before, as `profiles.mkd.alone`.
- **Deleting** a profile deletes it on the other devices too, unless one of them has played with it in the meantime. Only deleting in the game counts: a lost or damaged file brings the profiles back from the others.
- **When.** Other devices' changes come in at the start, in the main menu, and on the profile screens while nobody uses a profile. To the game it looks as if a memory card was put in again. Changes made here go out with every save.
- **Options** stay on each device, because a television and a computer need different ones.
- **Tested** between a Mac and an Apple TV through the real iCloud, in both directions and with koins won on both at once. `tools/savesync_test.c` plays random games on up to four made-up devices. `MKD_SYNC=folder` uses a folder in place of iCloud, together with `MKD_SAVES`. `MKD_ICLOUD_TEST=1` with `MKD_SAVES` uses the real iCloud under other names, apart from the player's profiles, and `MKD_ICLOUD_TEST=clear` removes those again.

### Videos

The logos, the opening, the trailer and the small moving pictures in the menus are the disc's own files, played by our own decoder (`src/movie_file.c`): MPEG-1 and MPEG-2 pictures with ADX sound at 48 or 32 kHz. Decoding a picture takes about a millisecond on a Mac, so nothing is converted during setup.

- From the PS2 disc we use the wide versions, whatever the window's shape. The GameCube disc has only 4:3 ones.
- The pictures follow the sound when the two come apart.
- The GameCube's full-screen videos are MPEG-1 with finer base colours than that format allows. A note inside each file says so. Decoders that do not know it show coarse, glaring blocks.

## Controls

Moves and their timing are the original's. A fatality has to be entered within 50 ticks, or 0.83 seconds. We tested all four fatalities with scripted button presses. Making the timing easier would be a change to the game, so it could only be an option.

### Controllers, keyboard and button pictures

- **Our own page.** The original's controller setup is replaced by `src/controls.c`. It is reached from the same place in the options, and from the pause menu's options, but not during an online match.
- **The game never learns of it.** `src/input.c` turns what is pressed into the buttons of the original controller. The game's own switch maps stay at their defaults, also those in a profile. So online play sends the same buttons as before, and two players can have different choices.
- **Menus ignore the choices.** They always use the usual buttons, so no choice can lock anybody out.
- **Character select goes back like every other screen.** On the PS2's disc, that one screen and its arena picker went back with L2, and triangle opened the handicap; Puzzle and Chess Kombat's select screens already used triangle. `usual_back` in `src/screens.cpp` swaps the two when the screen is read. The GameCube's disc needs no change. Online play got a new version number for it, because both computers must read the buttons alike.
- **A button that is already in use** trades places with the one it replaces, so every action always has a button.
- **Another window in front.** Controllers go on playing (SDL's `SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS`), so that a player can take notes beside the game. The keyboard and the mouse do not, also when the mouse passes over the game's window. Nothing pauses or goes silent. A window that is covered or minimized gets no pictures, and the game keeps its speed without them.
- **The choices belong to the device**, in `profiles.mkd.controls`, and are not shared through iCloud: another device has other controllers.
- **Everybody is player one** until somebody joins from another device. Two players on one keyboard are not supported: they would be cramped, and many keyboards miss keys when several are held.
- **The keyboard starts with Mortal Kombat 9's PC keys**: W A S D, T, U, G and J to attack, Space, Left Shift and Left Ctrl. Its Tag key, Tab, picks up weapons. Pressing Shift five times makes Windows ask about Sticky Keys, so that question is off while the game has the keyboard, and put back afterwards. If the game is killed in between, the next start puts it back, from a note beside the saves.
- **Which pictures.** SDL tells PlayStation, Xbox and Nintendo controllers apart. Unknown ones get Xbox pictures. On Nintendo controllers the places of the buttons count in play, and in menus A chooses and B goes back, as Nintendo's own games do it.
- **The pictures are our own**, drawn by `src/buttons.c`, so they are the same with either disc. `src/sprites.c` puts them where the discs' pictures would be: in the menus by the picture's name, in texts by the letter of the font. The Krypt's and Konquest's pictures hold a word and a button together; there the word stays and only the button is replaced.

### Mouse and remote in the menus

The original has nothing like them. Both only press the buttons a controller has, so a controller and the keyboard work as before. Neither can be used to fight.

- **Pointing.** The menus do not know what is where on the screen. Each line only knows which line is above, below and beside it. So the port notes where each line is drawn, and follows those steps from the selected line to find every line that can be reached. The one under the mouse is then entered by its last step, which gives one sound and the menu's own animation, not one for every line on the way.
- **Clicking** is the main button, and only counts on the selected line. A click beside a list does nothing. The signs at the bottom, such as Done and Cancel, press their own button. On an option, the arrows turn it back or on, and a click between them turns it on; at the last value it goes back one, so On and Off take turns. A volume goes to where you click, and can be dragged.
- **The pointer** is Scorpion's spear. When the game starts, `src/cursor.c` draws it from the model on your own disc, sharp for ordinary and fine screens, and hands it to the system. The system then moves it, so it does not lag behind the hand, and it costs nothing while playing. It disappears when the mouse rests, and in fights. `MKD_CURSOR=name` with `--shot` saves its pictures. If the model cannot be read, the system's own pointer stays.
- **On the Apple TV, fights, Chess and Konquest need a gamepad**; the remote has too few buttons for them. Without one, the main menu stays and its PROFILE REQUIRED bar says GAMEPAD REQUIRED. The Krypt and Puzzle Kombat can be played with the remote alone. With a gamepad connected, the remote keeps working everywhere. One function, `native_menu_refuses`, decides this for everything that leaves the main menu for a mode.
- **Going back** is a different button on different screens, and on the two discs. A right click, or Back on the remote, looks up which one it is.
- **The Krypt.** The middle of the picture opens the stone ahead. The sides, the top and the bottom walk that way. When it asks whether to pay, only Yes and No can be clicked.
- **Chess Kombat.** The cursor jumps straight to the piece or square under the mouse, if the rules let it go there. While traps are set, a click sets one, and Finished has to be clicked as well.
- **The remote.** The choice follows the finger as in Apple's own menus: about five lines for a stroke across the whole surface, stopping at both ends of a list. Pressing a side of the ring is one step. After a click the finger is ignored for a moment, because pressing makes it slip. Sideways, a volume moves by a tenth.
- **The remote in Puzzle Kombat.** During a match, only presses on the ring move the pieces, because a finger resting on the surface moved them by accident. A click turns them, Back is the super move and Play/Pause pauses. Menus, the pause menu too, follow the finger as everywhere. In every mode, a press that opens or closes the pause menu does nothing else until it is let go. The first Siri Remote has no ring, so there the finger still steers.

## Playing online

The GameCube version never went online. Its code has a few traces of the PS2's online mode, but the parts that talk to the network are empty, and the PS2's server is long gone. So this is our own. The GameCube disc's main menu does have the line MK ONLINE, but hides it and closes the gap; we show it, so online play needs only that disc.

- **No server.** The two computers talk directly over UDP, and nobody else is involved. The host's invite holds up to three addresses to try (the home's address on the internet, a Tailscale address if there is one, and the one on the local network) and a key.
- **Only buttons travel.** Both computers run the whole game. In a fight, the game does not wait for the other player's buttons but goes on as if they still held the last ones (rollback). If that was wrong, it goes back up to 7 ticks and plays them again before the next picture. Each press takes effect 2 ticks later on both sides, which hides most corrections. In menus and on the chess board it waits instead.
- **The same fight on every computer.** The C library's sine, cosine and powers differ between systems by a hair, and so did combined multiply-and-add instructions. The game now uses its own (`src/maths.c`), and all 22 arenas give the same numbers on a Mac and on Windows (`tools/same.sh`). During a match the two games compare theirs every 8 ticks. If they ever differ, the match ends.
- **Going back.** `src/rewind.c` notes which 4 KB pieces of the game's memory a tick changed. Noting takes 1 to 2 ms a tick and going back about 1 ms. Sounds that were already playing go on, and only pictures and models that changed are sent to the graphics chip again.
- **One picture for both.** In Chess and in Puzzle's fatalities the game's own code asks how wide the picture is, and waits until something has left it. So during a match both players get the same 16:9 picture, with bars if their window has another shape.
- **Only ticks move things.** Whatever changes the game has to happen in a tick, never while a picture is drawn, since pictures come at different times on every computer. The pieces of a broken arena used to break this rule (`arena_tick` in `src/arena.c`).
- **Clicks and taps.** In a menu, a click or a tap turns into the buttons that lead to what it is on, so the other computer sees nothing but buttons. On the chess board the number of the square travels in their place.
- **Answering from the address that was asked.** A computer can be on a network twice, such as by cable and by Wi-Fi. The system would answer from either address, and the other computer's firewall drops an answer from one it did not ask. So the game answers from the address a packet was sent to (`src/udp.c`).
- **Finding a host on an iPhone.** Apple lets an iPhone app neither send to a whole network nor always hear what is sent that way. So the game also asks each neighbour by itself every 5 seconds, and whoever has answered twice a second.
- **Whose rules.** The host's: rounds, time, damage, blood, death traps, Skip Loading and Dark Fatalities. Volume and picture options stay your own, and so does your button configuration. Every fighter, outfit and arena is open to both. Nothing is saved, and no profile is used.
- **Pausing and leaving** work as with two players on one computer. The pause menu's Main Menu ends the match for both.

### Built-in Tailscale

Many routers do not open a port, and some providers put many homes behind one address, where no setting helps. [Tailscale](https://tailscale.com) gets through both, and it is built in, so nobody has to install it.

- It is a program of its own next to the game, `mkdnet` (`tailnet/main.go`, in Go), made with Tailscale's own library. It adds no network to the computer. The other machines on the player's Tailscale network reach one UDP port of it, and what arrives there goes only to the game, still encrypted by the game as well.
- It runs only while the MK ONLINE page or a match is up, and ends with the game.
- Signing in happens in the player's browser, on Tailscale's page. The game never sees a password. The computer's key for the network is kept in the `tailscale` folder next to the saves, and TAILSCALE SIGN OUT deletes it.
- If you also have the Tailscale app, the game uses the built-in one once you are signed in there.
- `tailnet/test.sh` and `tools/pair_tailnet.sh` test it on a made-up Tailscale network, without an account.
- The Apple TV does not let an app start another program, so it is not there yet.

### Safety

The code is public, so attackers can read it too. What we did about it:

- Without the invite there is nothing to talk to: packets that were not made with its key are dropped without an answer. Only the local network is told that someone hosts. The key is new each time, and each match gets keys of its own, so recordings cannot be opened later. The cryptography is Monocypher's.
- Packets have a few fixed sizes and hold nothing but numbers, which are checked before use. No file, text or code is ever sent, except a short name of plain letters.
- `tools/attack/run.sh` throws broken, copied and made-up packets at this code with the compiler's memory checks on, and lets a cheating player with the right keys loose on it.
- On Windows the program again starts at a different address each time, which makes such holes harder to use.
- The router's port is only open while someone hosts or plays, for an hour at a time.

None of this stops somebody from cheating with their own buttons, and the other player learns your internet address. There is no anti-cheat, on purpose: play with people you trust.

If the router does not open the port, the game asks a public STUN server (Google's, else Cloudflare's) for the home's internet address, so that the invite is right for players who open the port by hand. The built-in Tailscale talks to Tailscale's servers, but only after you chose to sign in, and its reports to them (telemetry logs) are off. Nothing else ever contacts a third party.

## What is missing

- **Windows:** `setup.py` and `build.sh` run on Windows and make the same game files as on a Mac. With Vulkan, about 1 in 50 test pictures was saved empty; we have not seen this in play, but have not found the cause either.
- **Online:** played on one network, between computers and from an iPhone, and tested with a line made worse on purpose. Not tried yet over the real internet or on an Apple TV. The router's port was only opened on a made-up router, and the built-in Tailscale has only met a made-up Tailscale network. Both players need files from the same discs.
- **Konquest:** compared with the PS2 version side by side in one or two spots of each realm, by day. Nights, the insides of houses and the rest of the realms were not.
- **iPad:** tested only in Apple's simulator. On the iPhone, frame rate, heat and HDR have not been measured.
- **Options:** screen brightness can be changed but does nothing.
- **Sky Temple:** the wet floor does not reflect the fighters or their weapons yet.
- **Compared with the PS2 version:** the PS2's 24 fighters in their first outfit, eight drawn weapons, all 22 arenas from the starting view, the falling cliff's timing, and sound. Music, the announcer and the effects we could find in both recordings are within half a decibel. Not compared yet: second outfits, and arenas from other angles.

## Working on it

- On an Apple TV, `xcrun devicectl device process launch --console` starts the app with the same options. Pictures from `--shot` go to the app's `tmp` folder. `--window-test` opens a real window there and says how many pictures came late.
- After changing a file in `game/`, run `tools/save_patches.sh` to write the change back to `patches/`. New files belong in `src/`.
- `./check.sh` builds and runs a version with memory checks.
- `--screen 5` starts a chess match for two players, `6` one against the computer, `7` the game's demonstration, and `8` lets the computer play itself to the end. `MKD_WIN=0` or `1` decides every fight for that side.
- `--every 100` with `--shot` saves a picture every 100 ticks, and `--draw-from` skips drawing before that tick.
- `tools/pair.sh` and `tools/pair_menu.sh` start two muted copies that play each other, with made-up delay and loss. `MKD_ROUTER=none` keeps a test away from the router, and `MKD_CLIPBOARD=file` from the clipboard. `tools/router.py` is a made-up router.
- Tests can run without a window or sound:

  ```sh
  SDL_AUDIODRIVER=dummy ./scorpion --arena data/beetlelair.ssf --fight SCORPION SUB-ZERO --run 600 --input "20:r,60:-,70:1" --shot picture.png
  ```

  `--input` presses buttons at given ticks: `u d l r`, `1 2 3 4`, `b` block, `s` style, `t` throw, `i` pick up, `-` nothing. `any7` presses random buttons that are the same every time. Without `--shot`, a window opens.
- `--screen N` starts at one of the game's screens: 0 its own beginning, 1 the main menu, 2 and 3 character select for one or two players, 4 the credits, 9 and 10 Puzzle Kombat's character select for one or two players, 11 the Krypt, 14 and 15 Test Your Might for one or two players, 16 and 17 Test Your Sight. For those four, `MKD_WHO=9,16` says which fighters, `MKD_MIGHT` or `MKD_SIGHT=0` to `7` which level, and `MKD_MIGHT_CAMERA` or `MKD_SIGHT_CAMERA=0` to `4` which flight. `MKD_SIGHT_PICK=10` lets player one choose right and player two wrong.
- `--mode chess` starts like that shortcut of the Apple TV; also `arcade`, `versus`, `konquest`, `puzzle`, `krypt` and `might`. `MKD_MODE_AT=600:krypt` chooses one in tick 600.
- `MKD_SIMULATOR=1 apple-tv/build.sh` puts the app on the running Apple TV simulator. The shortcuts show there, but the game cannot draw: SDL's GPU interface does not support that simulator.
- `--made-mouse 170:60:404:l,300:80:200` moves a made-up mouse: tick, place on the game's 640 by 480, and `l` click, `r` right click, `h` hold, `u` and `d` the wheel. `--made-remote 200:0:-50,240:0:80,250:0:0:c` moves a finger on a made-up Apple TV remote, in hundredths; `c` clicks, `b` is Back, `s` Play/Pause, and `u` `d` `l` `r` press the ring; `MKD_NO_RING=1` is a remote without one. The game has to draw during these tests, so use `--draw-from 1`. `MKD_POINTER=1` prints what can be pointed at. `MKD_GAMEPAD_AT=300` is a television where a gamepad is connected at tick 300.
- `--made-pad 200:3,205:_` plays a made-up controller through SDL, `--made-pad2` a second one and `--made-keys` the keyboard. The letters are those of `--input`, and `p` is Start. `MKD_MADE_PADS=ps5,xbox` says what they are (also `nintendo`). `MKD_SIGNS=keys` (or `playstation`, `xbox`, `nintendo`, `remote`) only changes the pictures. `MKD_INPUT=1` prints who pressed what.
- Tests save nothing. `MKD_SAVES=folder` lets them, in a folder of their own. `MKD_WAV=file.wav` keeps the sound a test would have made.
- `MKD_PROFILE=0` to `7` makes that saved profile player one's from the start. The main menu lets go of it again, as in the original.
- `MKD_WIN=0` or `1` lets that side win every round, which is the quick way up the tower, also Puzzle Kombat's. `MKD_PUZZLE=place,super` picks one of its six places (-1 for any) and gives the first player that super move.
- `MKD_BETWEEN=5` starts as if so many fights were over, and prints when a minigame comes between two fights and what koins there are.
- `MKD_LADDER=list,beaten` starts the arcade tower with that one of its 14 lists of opponents and so many of them already beaten. List -1 is a random tower, and `MKD_TOWER="fighter,outfit,arena ..."` puts those on it from the bottom up.
- `MKD_FINISH=who,kind` ends a test fight quickly with a finishing move: fighter 0 or 1, then 1 or 2 for a fatality and 3 for a hara-kiri. 11 to 13 do the same by pressing the buttons.
- `MKD_CLOSE=1` keeps the loser of such a fight within reach, and `MKD_PICK=1` keeps the first fighter beside the arena's weapon until someone picks it up. With `--shot`, `MKD_SHOTS=60` saves a picture every 60 ticks from then on.
- `MKD_AT=x,z` keeps the second fighter at that place with the first beside them, until the arena takes over; `x,z,a,b` puts the first on the side a,b. After a space, a second place is for a lower level. `MKD_TRAP=n,obstacle` then sets off function n of the arena's script as if they had touched that obstacle. `MKD_AFTER=tick` leaves both alone until then. The piranhas of Yin Yang Island in the dark are `MKD_AT=-14,0`. The statue in Golden Desert is `MKD_AT="20.3,23 26,-4.5,0,1" MKD_TRAP=231,76`.
- `--texture-filter 0` or `1` starts without or with the filter, whatever the settings say. `MKD_TURN=60` switches it every 60 ticks.
- `--draw-from N` draws every tick from N on, as in play. Use it for anything that changes over time: a test that draws only its last picture missed a fog colour that was never sent to the shader.
- `MKD_SCRIPT=1`, `MKD_STATE=1`, `MKD_VERBOSE=1` and `MKD_SOUNDS=1` list script calls, arena parts, materials and sounds. The last one also names the sound files as they are read, and every sound that is asked for and not there.
