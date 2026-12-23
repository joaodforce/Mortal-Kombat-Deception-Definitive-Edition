# Where things come from

*Mortal Kombat: Deception*, its code, art, sound, characters and names belong to their owners. This project is unofficial. The repository holds none of the game's files. Setup reads them from your own discs into folders that Git ignores; do not publish those folders or a built game, because both contain parts of the original.

Setup fetches these projects, at fixed versions. They are not copied here:

- [mk-deception](https://github.com/ShulkMaster/mk-deception), the decompilation of the GameCube version by ShulkMaster and contributors. Its contributors released their own work under CC0 1.0, which does not cover the original game.
- [gameware](https://github.com/ShulkMaster/gameware), a reconstruction of the RenderWare 3.6 library. It has no licence file.
- [PrimeDecomp/sdk](https://github.com/PrimeDecomp/sdk), headers for the GameCube's system library.
- [decomp-toolkit](https://github.com/encounter/decomp-toolkit), which reads the GameCube program.

[SDL 3](https://www.libsdl.org) (zlib licence) is installed separately.

What this repository does contain from others:

- `patches/` holds our changes to mk-deception and gameware, so it quotes the lines around or replaced by each change.
- Two of the shaders in `src/shaders/shaders.glsl` (`enlarge_fragment` and `crisp_fragment`) follow EASU and RCAS from [FidelityFX Super Resolution 1](https://github.com/GPUOpen-Effects/FidelityFX-FSR). Copyright (c) 2021 Advanced Micro Devices, Inc., under the MIT licence, whose text is the same as in [LICENSE](LICENSE).
- `third_party/monocypher/` is [Monocypher](https://monocypher.org), cryptography by Loup Vaillant, under BSD-2-Clause or CC0 1.0.
- `third_party/miniupnpc/` is the library part of [miniupnpc](https://miniupnp.tuxfamily.org) 2.3.3 by Thomas Bernard, which talks to routers, under BSD-3-Clause.
- `tailnet/` uses [Tailscale](https://github.com/tailscale/tailscale)'s tsnet, under BSD-3-Clause, and the Go modules it needs, listed in `tailnet/go.mod` with their own licences. None of their code is here: the build fetches it.
- `src/borrowed.c`, and a few short functions elsewhere in `src/`, follow functions in mk-deception.

[ps2-native-recomp](docs/DECISIONS.md#why-not-a-recompilation) (GPL-3.0) served as a reference for how the PS2 version looks. None of its code is here.

The code written for this project is under the [MIT licence](LICENSE). That covers only our own work: not the original game, not the projects above, and not the parts of theirs that `patches/` and `src/borrowed.c` quote or follow.
