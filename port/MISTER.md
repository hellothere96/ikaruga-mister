# Ikaruga on the MiSTer

The arcade game (Sega NAOMI, 2001), run on the DE10-Nano's ARM and drawn by the Pinedra GPU core. Pinedra GPU must
be installed first (release 20261126 or later); it is not part of this package, and no other core is needed.

- Pinedra GPU: [download and install it](https://www.patreon.com/pinedragpu) as its author describes.

## Installing

Copy `ikaruga-mister-VERSION.tar.gz` and `ikaruga_setup.sh` into `/media/fat/Scripts`, then run `ikaruga_setup`
from the MiSTer's Scripts menu. It says which Pinedra it found, puts the game's files in place, adds an
`[Ikaruga Pinedra]` section to MiSTer.ini (after keeping a dated copy of it, `MiSTer.ini.ikaruga-DATE`) and says
which game data it found. Run it again to update; `ikaruga_setup.sh --uninstall` removes it all except the game's
data, saves and settings.

Besides that section and the copy, it writes only these:

    /media/fat/MiSTer_IKARUGA                    the MiSTer main that starts the game on Pinedra's core
    /media/fat/_Other/Ikaruga (Pinedra).mgl      the menu entry
    /media/fat/Scripts/ikaruga_setup.sh
    /media/fat/games/ikaruga/                    the game (ikaruga-pinedra, bin/), this README, licenses/, logs/

## The game's data

No game data comes with it. Put MAME's `ikaruga` set in `games/ikaruga/roms/ikaruga`:

    gdl-0010.chd      the GD-ROM
    ikaruga.zip       the set's zip, for the DIMM board's PIC in it (or the PIC alone, 317-5081-jpn.pic)

The first start unpacks the GD-ROM into `games/ikaruga/data` beside it (about 20 MB, under a minute, with a bar on
the OSD); the game reads plain files from then on, and the CHD and the zip are no longer needed.

They can be on a USB drive or a network share instead, in `games/ikaruga/roms/ikaruga` there: the USB drives are
looked at first, then the network shares, then the SD card, as MiSTer's cores look for their games. The game
itself, its settings and its saves stay on the SD card. `IKA_ROM_DIR=` and `IKA_DATA=` in `games/ikaruga/env.txt`
name other folders.

In the menu, under _Other, "Ikaruga (Pinedra)" starts the game. If what it needs is missing, it says so on the
screen and goes back to the menu (`games/ikaruga/logs/last-run.log` has the details).

## Controls

Set the buttons once in the OSD (System, Define joystick buttons), as for any core. It asks for the game's own
buttons: Shot, Polarity, Release, Coin, Start, Test and Service.

A pad not set up yet plays like this:

| Button  |                                  |
|---------|----------------------------------|
| D-pad   | move                             |
| Y       | shot                             |
| X       | change polarity                  |
| L       | release the homing lasers        |
| Select  | coin                             |
| Start   | start                            |

Test and Service are on no button until they are set. The first pad is player 1's, the second player 2's. The maps
are kept in `config/inputs` as `Ikaruga Controls_input_*.map`.

## The OSD

F12 (or the pad's OSD button) opens it. Pinedra's own options come first, as for its games: the analog output
(31 kHz or 15 kHz), interlaced or progressive at 15 kHz, 60 or 50 Hz (the game is made for 60), and which output
the frame rate follows; for a CRT, the picture's position, the flicker filter (for interlaced output: at 640x240
it has nothing to do) and the CRT visible area, which draws the picture smaller in the middle of the screen with a
black border, at either Resolution (Pinedra's driver does it at 640x480, the game at 640x240), from the game's next
start (Reset game). Below them are the game's:

| Option             |                                                                                         |
|--------------------|-----------------------------------------------------------------------------------------|
| Resolution         | what the game is drawn at: 640x240 (lighter on the core; a 15 kHz screen shows it without interlace) or 640x480; with Rotate, as they are turned: 360x480 or 480x640 (HDMI) |
| 3D textures        | Sharp or Soft, in a picture of fewer lines (Soft is the lighter)                         |
| Chain box          | Large (readable in 240 lines) or Original                                                |
| Mipmaps            | On (the heavy stages keep their speed) or Off (as the arcade draws)                      |
| Rotate             | Off or On: the picture turned a quarter, for a screen that lies flat                    |
| Flip               | Off or On: the picture turned upside down (with Rotate, turned the other way)            |
| HDMI integer scale | On: the HDMI picture a whole multiple of the game's lines                                |
| Reset game         | ends the game and starts it again                                                        |
| Test menu          | the arcade's GAME TEST MENU (below)                                                      |
| Game menu          | the game's own menu (practice), while the title screen shows (below)                     |

The first six are read when the game starts: change them, close the OSD, then choose Reset game (or start the
game again). HDMI integer scale is in force as the OSD closes. All of them are kept in
`games/ikaruga/options.txt`; the OSD's "Save settings" is not needed for them.

The game is made for a monitor on its side, as the cabinet's is. On a screen that lies flat, Rotate turns the picture
upright; if it comes out upside down, turn Flip on as well. It turns the analog output as well as HDMI, so leave it
Off for a CRT that is itself on its side. With Rotate the OSD names the two Resolutions as they are turned. 360x480
is the picture every screen shows upright and in its shape: Pinedra's driver (0.5.77 or later, from Pinedra release
20261207d) puts it in the middle of a 640x480 picture with black at the sides, 480p at 31 kHz and 480i at 15 kHz
(240p with Pinedra Collection's 15 kHz lines set to Progressive); an older driver stretches it on an analog screen.
480x640 is the sharper picture, but only HDMI can show its 640 lines.

Flip on its own turns the picture upside down and keeps its size: for a monitor on its side the other way round
(or any screen mounted upside down). It works at 15 kHz too, and costs nothing.

A TV with only S-Video or composite: `vga_mode=svideo` or `vga_mode=cvbs` in MiSTer.ini (with `vga_scaler=0`), and
15 kHz in the OSD. Pinedra's core makes the colour.

## The ARM's clock

While the game runs, the Pinedra driver holds the DE10-Nano's ARM at 1000 MHz and puts back the clock it found when
the game ends. A board that doesn't take 1000 MHz (the game hangs or the MiSTer stops answering):
`PND_CPU_MHZ=800` in `games/ikaruga/env.txt`; the heavy stages will lose frames at that speed.

## The test menu, and the game's settings

The Test button (once it is set in the OSD), or "Test menu" in the OSD, leaves the game for the arcade's own GAME
TEST MENU, as the board does: INPUT TEST (every switch shown ON or OFF), GAME ASSIGNMENTS (the difficulty, the
extends, the player's stock), BOOKKEEPING (the games played, the play times and their histogram), BACKUP DATA
CLEAR, and EXIT, which goes back to the game. It is worked as on the cabinet, with two switches: Service moves the
cursor down (there is no up; it comes round again), Test chooses, or changes the value on GAME ASSIGNMENTS. A pad
with no Service and Test buttons set works it too: on the menu's pages Down is Service as well and Shot is Test as
well. INPUT TEST shows every switch as it is, so there only the two held together count: Down and Shot together
leave that page, as Test and Service together do. What it sets and what it counts are kept with the saves.

"Game menu (at the title)" in the OSD, while the title screen shows, opens a menu the game's program has of its own:
ARCADE, PRACTICE (a stage chosen with left and right), RANKING and its own settings and tests.

## Saves

The high scores, the game's settings and its book-keeping are kept in `games/ikaruga/saves/backup.bin`. They are
written when the game moves from one scene to another (the title, a stage, the ranking) and when it ends (the quit
below, the OSD's Reset game, another core loaded): a score is on the card once the ranking has been left. Nothing
is written while a stage plays. In `games/ikaruga/env.txt`, `IKA_SAVE_MODE=exit` writes them only as the game ends,
`osd` when the OSD is opened (as MiSTer's arcade cores do), `auto` every couple of seconds, and `off` never.

## The music on its own

`bin/ikaruga-music` plays the game's music without the game: the disc's own sound driver on the emulated sound chip,
as the game plays it, written out as 16-bit stereo samples at 44100 Hz. Pinedra Collection's Music Player lists and
plays Ikaruga's music with it. It needs the game's data, which the game's first start unpacks. By hand, from
`games/ikaruga`:

    bin/ikaruga-music data/romfs -l                   the pieces: number, length and fade (ms), name
    bin/ikaruga-music data/romfs 4 > chapter2.raw     chapter 2's music: to its loop's end, the loop once more,
                                                      then 8 seconds fading out

## Quitting

Hold Start and Coin for two seconds: the game ends and the MiSTer's menu comes back. Or choose Core in the OSD's
System page and load another.

## Known limits of this version

- The NAOMI's own system menu (coins and credits, free play) is not there yet: one coin is one credit.
- Stages 2 and 4 can still lose a few frames at 640x480; 640x240 with Mipmaps on is the smoothest.

## Licences

The game's port is under the GNU AGPL 3.0 (`licenses/LICENSE.txt`; `licenses/NOTICE.md` lists what it takes from
elsewhere). MiSTer_IKARUGA is built from Main_MiSTer and is under the GNU AGPL 3.0; its source is in
`licenses/MiSTer_IKARUGA`. Pinedra GPU is © its author and is not included. Ikaruga is © Treasure; this project is
not affiliated with or endorsed by Treasure or Sega.
