#!/bin/sh
# usage: tools/mister/build.sh VERSION OUTDIR   (Linux, or Git Bash with Docker Desktop)
# The MiSTer release, as CI makes it: the native Ikaruga's ARM build (make -C port mister) and its music player
# (make -C port music TARGET=mister) in Dockerfile's toolchain,
# MiSTer_IKARUGA with build-hps.sh, then package.sh into OUTDIR. IKA_KUNOICHI: the SDK's kunoichi202 folder (its
# include.kn and lib), mounted for the build (the Makefile's K). The game's data is not in the build: it is read on
# the MiSTer (ikaruga-pinedra.sh).
set -eu
v=${1:?usage: build.sh VERSION OUTDIR} out=${2:?usage: build.sh VERSION OUTDIR}
port=$(cd "$(dirname "$0")/../.." && pwd)
root=$(cd "$port/.." && pwd)
kun=${IKA_KUNOICHI:-${IKA_SDK:-$HOME/Downloads/romhacks/sdk}/x_kunoichi202/kunoichi202}
# the packages' file times: the commit's
SOURCE_DATE_EPOCH=${SOURCE_DATE_EPOCH:-$(git -C "$port" log -1 --format=%ct 2> /dev/null || echo 0)}
export SOURCE_DATE_EPOCH
mkdir -p "$out"
out=$(cd "$out" && pwd)
host() { (cd "$1" && { pwd -W 2>/dev/null || pwd; }); }

docker build -q -t ikaruga-mister-gcc "$(host "$port/tools/mister")" > /dev/null
MSYS_NO_PATHCONV=1 docker run --rm -v "$(host "$root"):/ika" -v "$(host "$kun"):/sdk/kunoichi202:ro" -w /ika/port \
    ikaruga-mister-gcc sh -c \
    "git config --global --add safe.directory '*' && make mister K=/sdk/kunoichi202 > /dev/null &&
     arm-linux-gnueabihf-strip -o build_mister/ikaruga-pinedra build_mister/ikaruga &&
     make music TARGET=mister > /dev/null && arm-linux-gnueabihf-strip build_mister/ikaruga-music"
MISTER_BUILD="$port/build-mister-hps" sh "$port/tools/mister/build-hps.sh"
PND_EXE="$port/build_mister/ikaruga-pinedra" WRAPPER="$port/build-mister-hps/MiSTer_IKARUGA" \
    sh "$port/tools/mister/package.sh" "$v" "$out"
