#!/bin/sh
# usage: tools/mister/package.sh VERSION OUTDIR   (Git Bash)
# The MiSTer package: OUTDIR/ikaruga-mister-VERSION.tar.gz (files below /media/fat, with games/ikaruga/MANIFEST) and
# ikaruga_setup.sh beside it, which installs it. PND_EXE: the game (build_mister_own/ikaruga-pinedra.own: the build
# with the port's own library, IKA_OWN=1, stripped);
# WRAPPER: MiSTer_IKARUGA (build-hps.sh's, in build-mister-hps); MUSIC_EXE: ikaruga-music (make music TARGET=mister,
# stripped). Modelled on CvS2's package.sh.
set -e
v=${1:?usage: package.sh VERSION OUTDIR} out=${2:?usage: package.sh VERSION OUTDIR}
port=$(cd "$(dirname "$0")/../.." && pwd)
exe=${PND_EXE:-$port/build_mister_own/ikaruga-pinedra.own} wrapper=${WRAPPER:-$port/build-mister-hps/MiSTer_IKARUGA}
name=ikaruga-mister-$v
s=$out/$name
rm -rf "$s" && mkdir -p "$s/games/ikaruga/bin" "$s/games/ikaruga/licenses/MiSTer_IKARUGA/source" "$s/_Other" "$s/Scripts"
cp "$wrapper" "$s/MiSTer_IKARUGA"
cp "$exe" "$s/games/ikaruga/bin/ikaruga-pinedra"
# the music's player (Pinedra Collection's Music Player plays the game's music with it), make music TARGET=mister
cp "${MUSIC_EXE:-$port/build_mister/ikaruga-music}" "$s/games/ikaruga/bin/ikaruga-music"
# the disc's test program (the GAME TEST MENU), built with IKA_PROG=test
cp "${TEST_EXE:-$port/build_mister_own_test/ikaruga-test}" "$s/games/ikaruga/bin/ikaruga-test"
cp "$port/mister/ikaruga-pinedra.sh" "$s/games/ikaruga/ikaruga-pinedra"
# the package's README: the player's guide
cp "$port/MISTER.md" "$s/games/ikaruga/README.md"
# the licences: the project's (LICENSE, the GNU AGPL 3.0), the port's notices, libchdr's, the wrapper's AGPL and its
# source
lic=$port/LICENSE; [ -f "$lic" ] || lic=$port/../LICENSE
[ -f "$lic" ] && cp "$lic" "$s/games/ikaruga/licenses/LICENSE.txt"
cp "$port/NOTICE.md" "$s/games/ikaruga/licenses/NOTICE.md"
cp "$port/ext/libchdr/LICENSE.txt" "$s/games/ikaruga/licenses/libchdr-LICENSE.txt"
cp "$port/tools/mister/agpl/LICENSE" "$port/tools/mister/agpl/NOTICE.md" "$s/games/ikaruga/licenses/MiSTer_IKARUGA/"
cp "$port/tools/mister/agpl/wrapper/"* "$port/tools/mister/build-hps.sh" "$s/games/ikaruga/licenses/MiSTer_IKARUGA/source/"
cp "$port/tools/mister/ikaruga_setup.sh" "$s/Scripts/ikaruga_setup.sh"
# one entry: the game on Pinedra's core; setname shared with the wrapper's section (MiSTer.ini [Ikaruga Pinedra])
printf '%s\n' '<mistergamedescription>' '  <rbf>pinedra/config/Pinedra Collection</rbf>' \
    '  <setname same_dir="1">Ikaruga Pinedra</setname>' '  <file delay="0" type="f" index="0" path="arcade"/>' \
    '</mistergamedescription>' > "$s/_Other/Ikaruga (Pinedra).mgl"
echo "$v" > "$s/games/ikaruga/VERSION"
(cd "$s" && find . -type f ! -path ./games/ikaruga/MANIFEST | sed 's|^\./||' | LC_ALL=C sort |
    while IFS= read -r f; do sha256sum "$f"; done | sed 's/ \*/  /' > games/ikaruga/MANIFEST)
# every file with the commit's time (SOURCE_DATE_EPOCH), so one commit makes the same package
tar --sort=name --owner=0 --group=0 --numeric-owner --mode='u+rwX,go+rX,go-w' --mtime="@${SOURCE_DATE_EPOCH:-0}" \
    -C "$s" -cf "$out/$name.tar" .
gzip -9nf "$out/$name.tar"
cp "$port/tools/mister/ikaruga_setup.sh" "$out/ikaruga_setup.sh"
(cd "$out" && sha256sum "$name.tar.gz" ikaruga_setup.sh > "$name.sha256")
rm -rf "$s"
ls -l "$out/$name.tar.gz" "$out/ikaruga_setup.sh"
