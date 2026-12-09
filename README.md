# Ikaruga for MiSTer

*Ikaruga* (Treasure, 2001), the Sega NAOMI arcade version, turned back from its machine code into C and built to run
natively, without emulating the arcade board. On a MiSTer it runs on the DE10-Nano's ARM processor and draws through
the [Pinedra GPU](https://www.patreon.com/pinedragpu) core, at the arcade's 60 frames a second, to a 15 kHz or
31 kHz CRT or over HDMI.

No game data is in this repository or in its releases: you bring your own dump of the arcade disc.

This project is not affiliated with or endorsed by Treasure or Sega.

## Playing it on a MiSTer

**You need**

- a MiSTer (DE10-Nano) with **Pinedra GPU** installed, release 20261126 or later (it is its author's, and is not
  part of this project: get it from [his Patreon](https://www.patreon.com/pinedragpu));
- your own dump of the arcade disc as MAME's `ikaruga` set has it: `gdl-0010.chd` and `ikaruga.zip`.

**Install**

1. From the [latest release](../../releases), copy `ikaruga-mister-VERSION.tar.gz` and `ikaruga_setup.sh` into
   `/media/fat/Scripts` on the MiSTer's SD card.
2. On the MiSTer, open the Scripts menu and run `ikaruga_setup`. It checks for Pinedra, puts the game's files in
   place and adds one section to MiSTer.ini (keeping a dated copy of the file first).
3. Put `gdl-0010.chd` and `ikaruga.zip` in `/media/fat/games/ikaruga/roms/ikaruga` (a USB drive or a network share
   works too, in `games/ikaruga/roms/ikaruga` there).
4. In the MiSTer's menu, under `_Other`, start **Ikaruga (Pinedra)**. The first start unpacks the disc (under a
   minute, with a bar on the screen); after that it starts at once.

Running `ikaruga_setup` again updates it; `ikaruga_setup.sh --uninstall` removes it and leaves your data and saves.

**Using it**

- **Buttons**: set them once in the OSD (System, Define joystick buttons): Shot, Polarity, Release, Coin, Start, and
  Test and Service if you have them. A pad that is not set up plays with Y, X, L, Select and Start.
- **The OSD** (F12 or the pad's OSD button) has the game's options under Pinedra's own: Resolution (640x240 or
  640x480, with Rotate 360x480 or 480x640), 3D textures, Chain box, Mipmaps, Rotate (for a screen that lies flat), Flip (upside down), HDMI integer
  scale, Reset game, Test menu and Game menu. They are kept between sessions.
- **The test menu** is the arcade's own GAME TEST MENU: input test, game assignments (difficulty, extends, player
  stock), book-keeping and backup data clear. The Test button or the OSD's "Test menu" opens it.
- **Saves**: high scores, settings, credits and book-keeping are kept in `games/ikaruga/saves`.
- **Quit**: hold Start and Coin for two seconds.

The full guide, with every option explained, is [port/MISTER.md](port/MISTER.md) (the package installs it as
`games/ikaruga/README.md`).

**Known limits of this version**

- One coin is one credit, and there is no free play yet: those are settings of the NAOMI's own system menu, which is
  not part of the game disc.
- Rotate turns the analog output as well as HDMI.
- Stages 2 and 4 can lose a few frames at 640x480; 640x240 with Mipmaps on is the smoothest.

## What this project is

The arcade program is about a megabyte of SH-4 machine code. Here it is rewritten as C, routine by routine, and each
routine is **run against the original** on the same inputs (`tools/difftest.py`: the original's bytes in an SH-4
interpreter, ours compiled for the SH-4 beside it), so a routine counts as done when it does what the arcade's does,
not when it merely looks right. `match/PROGRESS.md` has every routine's state.

- **The game**: 2,297 routines are C in `match/src`. 391 compile to the arcade's exact bytes; of the other 1,906,
  1,905 are shown by their tests to behave as the arcade's.
- **The test program** (the disc's second program, the GAME TEST MENU): its 33 own routines are C in `match_test/`,
  all shown the same way.
- **The port** (`port/`) builds that C natively for a PC (for development) and for the MiSTer. It does not use Sega's
  libraries: what the game asks of them (drawing, models, motion, textures, sound calls, the board's switches, coins
  and backup memory) is the port's own code in `port/own`, checked against the decompiled originals. The renderer,
  the sound chip and the MiSTer front end began from the Capcom vs. SNK 2 port named below.

It follows gibletto's [Capcom vs. SNK 2 decompilation](https://github.com/gibletto/cvs2-naomi-dc), for the same
arcade board, in its method and its tools.

## Where things are

    match/        the game's C (src, include), each file's names and tests, PROGRESS.md, and GUIDE.md: how a routine
                  is decompiled and proven
    match_test/   the same for the test program
    port/         the native builds: host/ (the board's memory, video, input, files, saves), own/ (the port's own
                  library), render/ and snd/ (the PowerVR and the AICA), mister/ (the MiSTer front end), tools/
    tools/        the disassembly listing, the proving tools, the disc's unpacking
    names_*.tsv   the routines' and variables' names by address
    NOTES.md      the project's working notes: what is known about the program and how it was found

## Building

Building from source needs your own disc dump in `rom/`, and for the game's C Sega's SDK headers (set `IKA_SDK` to
the folder that holds them, or pass `K=` to `port/Makefile`). The byte-matching checks also need CodeWarrior for
Dreamcast under Wine (`tools/cw.sh`). `NOTES.md` and `match/GUIDE.md` say how the pieces fit.

    make -C port pc IKA_OWN=1                 # the PC build: port/build_pc_own/ikaruga
    make -C port mister IKA_OWN=1             # the MiSTer's (an ARM cross-compiler; port/tools/mister has a Dockerfile)
    make -C port mister IKA_OWN=1 IKA_PROG=test   # the test program
    sh port/tools/mister/build-hps.sh         # MiSTer_IKARUGA, the menu program
    sh port/tools/mister/package.sh 0.1 out/  # the release package

`port/build_pc_own/ikaruga --unpack ROMDIR DATADIR` makes the game's data from the disc dump on a PC.

## Credits and thanks

**Treasure** for making *Ikaruga*. Thank you for making such a beloved game.

**Sega** for the NAOMI arcade system. 

This project stands on other people's work:

- **gibletto**, for the [Capcom vs. SNK 2 decompilation and its ports](https://github.com/gibletto/cvs2-naomi-dc):
  the method, the tools' design, and the port code this one began from (the renderer, the sound chip, the MiSTer
  front end, the disc reading, the packaging).
- **catallo of [Pinedra GPU](https://www.patreon.com/pinedragpu)**, whose GPU core and driver make a native 3D
  game on the MiSTer possible, and who answered questions along the way.
- **The [MiSTer project](https://github.com/MiSTer-devel)** and its contributors: `MiSTer_IKARUGA` is built from
  Main_MiSTer.
- **3s-mister-arm by kimchiman52**, whose wrapper around Main_MiSTer for a native ARM game is where this one's comes from.
- **[libchdr](https://github.com/rtissera/libchdr)** (Romain Tisserand and contributors), with the LZMA SDK (Igor
  Pavlov), miniz, Zstandard and dr_flac (David Reid), for reading the disc's CHD.
- **[MAME](https://www.mamedev.org)**, for the documentation of the NAOMI and its GD-ROM system that every project
  like this leans on, and for the disc set's format.
- **[Flycast](https://github.com/flyinghead/flycast)** (flyinghead and contributors), the reference the port was
  compared against when its behaviour and the arcade's had to be told apart.
- **Stefanos Kornilios Mitsis Poiitidis (skmp)**, for the [bit-exact models of the SH-4's FIPR, FTRV, FSCA and FSRRA
  instructions](https://skmp.dev/blog/sh4-fpu/) (`third_party/sh4_fpu`), which the proving tools and the port compute
  with, so that their floating point is the arcade processor's.
- **[Ghidra](https://ghidra-sre.org)**, [Capstone](https://www.capstone-engine.org) and
  [pyelftools](https://github.com/eliben/pyelftools), which the disassembly and the proving tools are built on.
## License

GNU AGPL 3.0 (`LICENSE`). `NOTICE.md` says what the license does not cover, and `port/NOTICE.md` what the port takes
from elsewhere. *Ikaruga* and all of its code, graphics, sound, names and trademarks belong to their owners; no
rights to them are granted here.
