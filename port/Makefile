# The native Ikaruga for ARM (armhf), run headless under qemu-arm: the game's C (../match/src) linked with the
# host (host/*.c) and gen_host.py's stubs; the NAOMI's RAM mapped at its own addresses (host/main.c).
#   make -C port run            build and run (IKA_FRAMES=60 by default)
#   make -C port pc             the same for the PC: i686 (gcc -m32), SDL2 window, build_pc/ikaruga
#   make -C port pcrun          build and run it (IKA_FRAMES=n IKA_SHOT=a,b IKA_FPS=0 IKA_TESTPAT=1 ...)
#   make -C port mister         the MiSTer's ARM (armhf, glibc 2.31; CROSS=arm-linux-gnueabihf-), no SDL: build_mister/ikaruga,
#                               drawn on the Pinedra GPU core (port/mister), its sound to /dev/MrAudio (port/tools/mister)
# MDEF: the front end's define, for the host's own files only (IKA_MISTER); empty for the PC and the ARM build
MDEF    :=
# the newer binutils' warning about a writable and executable segment (the program's sections are laid at fixed
# addresses): silenced on the PC; bullseye's binutils (the MiSTer's) neither warn nor know the option
LDWARN  :=
ifeq ($(TARGET),pc)
LDWARN  := -Wl,--no-warn-rwx-segments
CC      := gcc -m32
NM      := nm
OBJCOPY := objcopy
B       := $(abspath .)/build_pc
ARCHF   := -msse2 -mfpmath=sse -fno-pie -DIKA_SDL -I/usr/include/SDL2 -I/usr/include/i386-linux-gnu/SDL2
LIBS    := -lSDL2 -lpthread -lm
export IKA_ARCH := i686
export IKA_LIBC := /lib/i386-linux-gnu/libc.so.6
else ifeq ($(TARGET),mister)
CROSS   ?= arm-linux-gnueabihf-
CC      := $(CROSS)gcc
NM      := $(CROSS)nm
OBJCOPY := $(CROSS)objcopy
B       := $(abspath .)/build_mister
# CvS2's MiSTer flags (ports/cmake/mister.cmake): the DE10-Nano's Cortex-A9 with NEON, hard-float
ARCHF   := -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -funwind-tables
MDEF    := -DIKA_MISTER
# -ldl: glibc 2.31 has dlopen in libdl (the Pinedra core's libGL.so.1 is loaded at run time)
LIBS    := -lpthread -lm -ldl
export IKA_LIBDL := /usr/arm-linux-gnueabihf/lib/libdl.so.2
else
CROSS   ?= arm-linux-gnueabihf-
CC      := $(CROSS)gcc
NM      := $(CROSS)nm
OBJCOPY := $(CROSS)objcopy
B       := $(abspath .)/build
ARCHF   :=
LIBS    := -lpthread -lm
endif
ROOT    := $(abspath ..)
HERE    := $(abspath .)
# IKA_OWN=1: the port's own library files (own/*.c, OWNLIB_PLAN.md) in place of the decompiled ones own/REPLACES names;
# a build tree of its own (build_pc_own ...), so the two builds stand side by side for comparisons
ifeq ($(IKA_OWN),1)
B       := $(B)_own
# (the host's files leave out what only the decompiled libraries call: host/jvs.c's I/O board, host/bios.c's boot ROM)
MDEF    += -DIKA_OWN
endif
# IKA_PROG=test: the disc's other program, the test program (../match_test: the GAME TEST MENU), a program of its
# own in a build tree of its own (build_pc_own_test/ikaruga ...), on the port's own library (IKA_OWN=1 with it). Its
# names, its code pointers and its image are given to gen_host.py as the game's are, from a folder laid out as the
# game's ($(B)/root): names_test.tsv, pointers_test.tsv (tools/crossmatch.py makes both) and work/test.bin
ifeq ($(IKA_PROG),test)
B       := $(B)_test
MDEF    += -DIKA_PROG_TEST
MSRC    := $(ROOT)/match_test/src
MGIT    := match_test/src/*.c
MINC    := -I$(ROOT)/match_test/include
GROOT   := $(B)/root
GDEPS   := $(B)/root/.made
export IKA_PROG
else
MSRC    := $(ROOT)/match/src
MGIT    := match/src/*.c
MINC    :=
GROOT   := $(ROOT)
GDEPS   :=
endif
# IKA_PROF=1: gprof (-pg on every object and the link); gmon.out lands in the run's directory. A stamp file per setting
# makes switching it rebuild every object.
ifeq ($(IKA_PROF),1)
PGF     := -pg
else
PGF     :=
endif
# IKA_PGO=gen: every object built to count its branches (CvS2's profile-guided build), the counts written at the run's
# exit to IKA_PGO_DIR (the MiSTer's games/ikaruga/pgo by default); IKA_PGO=use: built from the counts in port/mister/pgo
# (port/mister/pgo_own with IKA_OWN=1: the own library's files are other files, counted in a recording of their own)
ifeq ($(IKA_PGO),gen)
PGF     += -fprofile-generate=$(or $(IKA_PGO_DIR),/media/fat/games/ikaruga/pgo) -fprofile-update=atomic
else ifeq ($(IKA_PGO),use)
PGF     += -fprofile-use=$(abspath .)/mister/pgo$(if $(filter 1,$(IKA_OWN)),_own) -fprofile-correction -Wno-missing-profile -Wno-coverage-mismatch
endif
PGSTAMP := $(B)/.pg$(if $(filter 1,$(IKA_PROF)),1,0)$(IKA_PGO)
# Sega's SDK headers (Kunoichi 2.02), for the game's C: K, or below IKA_SDK
K       ?= $(or $(IKA_SDK),$(HOME)/Downloads/romhacks/sdk)/x_kunoichi202/kunoichi202
QEMU    ?= qemu-arm -L /usr/arm-linux-gnueabihf
CFLAGS  := -c -std=gnu89 -O2 -fno-tree-vectorize -fno-tree-slp-vectorize -fwrapv -fno-strict-aliasing -fsigned-char -ffp-contract=off -fkeep-static-functions \
           -fno-toplevel-reorder -fno-stack-protector -fdata-sections -fno-common -fno-section-anchors -include $(HERE)/include/ika_sprintf.h -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -w $(ARCHF) \
           -I$(HERE)/include $(MINC) -I$(ROOT)/match/include -idirafter $(K)/include.kn -idirafter $(HERE)/sdkcase
# -O2 as CvS2; no vectorizing: the game's data sits at the arcade's 4-byte-aligned addresses, and SSE aligned moves fault there
# the game's C calls 8C074D0C "sscanf" (the SDK object's name; it is sprintf): include/ika_sprintf.h
# the game's C as committed (git ls-files): files still being written stay out; IKA_WIP=1 takes every file
ifeq ($(IKA_WIP),1)
SRCS    := $(wildcard $(MSRC)/*.c)
else
SRCS    := $(addprefix $(ROOT)/,$(shell git -C $(ROOT) ls-files '$(MGIT)'))
endif
ifeq ($(IKA_OWN),1)
SRCS    := $(filter-out $(addprefix $(MSRC)/,$(shell sed 's/\#.*//' own/REPLACES)),$(SRCS))
endif
OBJS    := $(patsubst $(MSRC)/%.c,$(B)/c/%.o,$(SRCS))
HOSTS   := $(patsubst host/%.c,$(B)/host/%.o,$(wildcard host/*.c))
ifeq ($(IKA_OWN),1)
HOSTS   += $(patsubst own/%.c,$(B)/own/%.o,$(wildcard own/*.c))
endif
# the MiSTer's front end (port/mister), with the host's objects for that target only
MISTERS := $(if $(filter mister,$(TARGET)),$(patsubst mister/%.c,$(B)/mister/%.o,$(wildcard mister/*.c)))
HOSTS   += $(MISTERS)
# CvS2's AICA (snd/: the chip, its ARM7 interpreter and DSP; the ARM7 translators arm7_jit*.c are for the ARM build, not on yet)
SNDS    := $(patsubst snd/%.c,$(B)/snd/%.o,$(filter-out snd/arm7_jit.c snd/arm7_jit2.c,$(wildcard snd/*.c)))
# the MiSTer: the translators too (on with IKA_ARMJIT2, host/snd_host.c), the sound's files in ARM state (the
# translated code is ARM's, and calls back into them)
SNDF    :=
ifeq ($(TARGET),mister)
SNDS    += $(B)/snd/arm7_jit.o $(B)/snd/arm7_jit2.o
SNDF    := -DARM7_JIT -marm
endif
# CvS2's renderer (render/), its software back end on pthreads
RENDS   := $(patsubst render/%.c,$(B)/render/%.o,$(filter-out render/rd_gl1%.c,$(wildcard render/*.c)))
# rd_gl1 (OpenGL 1.4's fixed function, the Pinedra core's): the MiSTer's renderer
# (and in the PC's, for host/gl_pc.c's IKA_PCGL: the MiSTer's renderer checked on the PC)
RENDS   += $(B)/render/rd_gl1.o $(B)/render/rd_gl1_tex.o

# libchdr (ext/libchdr, the Capcom vs. SNK 2 port's copy: its codecs, with dr_flac, LZMA, miniz and zstd), for the
# GD-ROM's CHD that host/unpack.c reads at the first start: only the sectors' data, so no ECC, subcode or CRC
CHDR    := ext/libchdr
CHDRS   := $(patsubst $(CHDR)/src/%.c,$(B)/chdr/%.o,$(wildcard $(CHDR)/src/*.c)) $(B)/chdr/LzmaDec.o $(B)/chdr/miniz.o $(B)/chdr/zstddeclib.o
CHDRF   := -c -O2 -w $(ARCHF) -DMINIZ_NO_ARCHIVE_APIS -DMINIZ_NO_DEFLATE_APIS -DMINIZ_NO_STDIO -DMINIZ_NO_TIME \
           -DWANT_RAW_DATA_SECTOR=0 -DWANT_SUBCODE=0 -DVERIFY_BLOCK_CRC=0 -DLOWRAM_TARGET=0
$(B)/chdr/%.o: $(CHDR)/src/%.c
	@mkdir -p $(@D)
	$(CC) $(CHDRF) $< -o $@
$(B)/chdr/LzmaDec.o: $(CHDR)/deps/lzma-26.02/src/LzmaDec.c
	@mkdir -p $(@D)
	$(CC) $(CHDRF) $< -o $@
$(B)/chdr/miniz.o: $(CHDR)/deps/miniz-3.1.2/miniz.c
	@mkdir -p $(@D)
	$(CC) $(CHDRF) $< -o $@
$(B)/chdr/zstddeclib.o: $(CHDR)/deps/zstd-1.5.7/zstddeclib.c
	@mkdir -p $(@D)
	$(CC) $(CHDRF) $< -o $@

all: $(B)/ikaruga

$(HERE)/sdkcase:
	sh tools/sdkcase.sh
# -fdata-sections: each variable in a section of its own, which place_data.py (run by gen_host.py) puts at the
# variable's arcade address when a names file gives one
# -g on the host's and the renderer's files: line numbers for the profiler's samples (addr2line); the code is the same
# -MMD -MP: each object's headers in a .d beside it (included below), so a change to a header alone rebuilds the files
# that use it (it did not: a struct's fields put right in a header left the port running the old layout)
$(B)/c/%.o: $(MSRC)/%.c include/sh4_fpu_host.h $(PGSTAMP) | $(HERE)/sdkcase
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(PGF) -MMD -MP $< -o $@
$(B)/host/%.o: host/%.c host/host.h host/ta.h include/port_sq_host.h include/port_aica_host.h include/sh4_fpu_host.h $(PGSTAMP)
	@mkdir -p $(@D)
	$(CC) -c -O2 -g -std=gnu11 -Wall -MMD -MP $(PGF) $(ARCHF) $(MDEF) -I$(HERE)/include -I$(HERE)/snd -DIKA_MAIN_BIN='"$(ROOT)/work/main.bin"' -DIKA_DISC_DIR='"$(ROOT)/work/romfs"' $< -o $@

# the port's own library files: compiled as the game's C is (its headers, its types), with line numbers
$(B)/own/%.o: own/%.c include/sh4_fpu_host.h $(PGSTAMP) | $(HERE)/sdkcase
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(MDEF) -g $(PGF) -MMD -MP $< -o $@

$(B)/mister/%.o: mister/%.c mister/*.h host/host.h $(PGSTAMP)
	@mkdir -p $(@D)
	$(CC) -c -O2 -std=gnu11 -Wall -MMD -MP $(PGF) $(ARCHF) $(MDEF) -I$(HERE)/include -I$(HERE)/render -I$(HERE)/snd -I$(HERE)/mister $< -o $@

$(B)/snd/%.o: snd/%.c snd/*.h $(PGSTAMP)
	@mkdir -p $(@D)
	$(CC) -c -O2 -g -std=gnu11 -w $(PGF) $(ARCHF) $(SNDF) -I$(HERE)/snd $< -o $@

$(B)/render/%.o: render/%.c render/rd.h render/rd_list.h $(PGSTAMP)
	@mkdir -p $(@D)
	$(CC) -c -O2 -g -std=gnu11 -w $(PGF) $(ARCHF) -DRD_PTHREADS -I$(HERE)/render $< -o $@

# the list of the game's objects in this build, rewritten only when it changes: a file leaving the build (IKA_WIP=1 or
# not, a file unstaged) leaves every other object as old as before, so without it gen_host would not run again and the
# link would keep the object that left
OBJLIST := $(B)/gen/objs.list
$(shell mkdir -p $(B)/gen; echo '$(sort $(notdir $(OBJS)))' > $(OBJLIST).new; cmp -s $(OBJLIST).new $(OBJLIST) || mv $(OBJLIST).new $(OBJLIST))

# the stubs, aliases, data addresses and code pointers (every object has to be there first)
$(B)/root/.made: $(ROOT)/names_test.tsv $(ROOT)/pointers_test.tsv tools/test_vars.tsv $(wildcard $(ROOT)/match_test/names/*.tsv)
	@mkdir -p $(B)/root/match $(B)/root/work
	cat $(ROOT)/names_test.tsv tools/test_vars.tsv > $(B)/root/names_sdk.tsv
	: > $(B)/root/names_cwrt.tsv; : > $(B)/root/names_game.tsv
	rm -rf $(B)/root/match/names; cp -r $(ROOT)/match_test/names $(B)/root/match/names
	cp $(ROOT)/pointers_test.tsv $(B)/root/pointers.tsv
	ln -sf $(ROOT)/work/test.bin $(B)/root/work/main.bin
	touch $@
$(B)/gen/host_gen.c: $(OBJS) $(OBJLIST) $(HOSTS) $(SNDS) $(GDEPS) tools/gen_host.py tools/place_data.py $(ROOT)/pointers.tsv $(wildcard $(ROOT)/names_*.tsv $(ROOT)/match/names/*.tsv)
	@mkdir -p $(B)/gen
	python3 tools/gen_host.py $(GROOT) $(B)/gen $(NM) $(OBJCOPY) $(OBJS) --host $(HOSTS) $(SNDS)
$(B)/gen/host_defs.ld $(B)/gen/place.ld: $(B)/gen/host_gen.c
$(B)/gen/host_gen.o: $(B)/gen/host_gen.c $(PGSTAMP)
	$(CC) -c -O1 $(PGF) $(ARCHF) $< -o $@

$(PGSTAMP):
	@mkdir -p $(B)
	@rm -f $(B)/.pg0* $(B)/.pg1*
	@touch $@

# non-PIE: the program sits low; the NAOMI's RAM (0x8C000000, 0xAC000000) is mapped at run time
$(B)/ikaruga: $(B)/gen/host_gen.o $(B)/gen/host_defs.ld $(HOSTS) $(SNDS) $(RENDS) $(CHDRS)
	$(CC) -no-pie $(PGF) -o $@ $(B)/gen/obj/*.o $(HOSTS) $(SNDS) $(RENDS) $(CHDRS) $(B)/gen/host_gen.o $(B)/gen/host_defs.ld -Wl,-T,$(B)/gen/place.ld $(LIBS) \
	    $(LDWARN) 2>&1 | head -60; test -x $@

-include $(OBJS:.o=.d) $(HOSTS:.o=.d)

run: $(B)/ikaruga
	IKA_FRAMES=$${IKA_FRAMES:-60} $(QEMU) $(B)/ikaruga

# ikaruga-music (music/ikaruga_music.c): the game's music for a music player, made by the sound's files alone (snd/), so
# it needs neither the SDK nor the game's program: make -C port music TARGET=mister (build_mister/ikaruga-music)
$(B)/music/%.o: music/%.c snd/*.h $(PGSTAMP)
	@mkdir -p $(@D)
	$(CC) -c -O2 -std=gnu11 -Wall $(PGF) $(ARCHF) $(SNDF) -I$(HERE)/snd $< -o $@
$(B)/ikaruga-music: $(B)/music/ikaruga_music.o $(SNDS)
	$(CC) $(PGF) -o $@ $^ -lm
music: $(B)/ikaruga-music

pc:
	$(MAKE) TARGET=pc all
mister:
	$(MAKE) TARGET=mister all
pcrun:
	$(MAKE) TARGET=pc all
	mkdir -p $(HERE)/build_pc/shots
	IKA_SHOTDIR=$(HERE)/build_pc/shots IKA_TIMEOUT=$${IKA_TIMEOUT:-0} IKA_FRAMES=$${IKA_FRAMES:-0} $(HERE)/build_pc/ikaruga

# the host's FPU (sh4_fpu_host.h) against the model: nj_matrix.c's host branch and lib.c's njSin, njCos, njSqrt (i686, SSE)
fpucheck: | $(HERE)/sdkcase
	mkdir -p $(HERE)/build_pc
	gcc -m32 -std=gnu99 -O1 -fwrapv -fno-strict-aliasing -fsigned-char -ffp-contract=off -fno-stack-protector -w -msse2 -mfpmath=sse \
	    -I$(HERE)/include -I$(ROOT)/match/include -idirafter $(K)/include.kn -idirafter $(HERE)/sdkcase \
	    tools/fpu_check.c host/lib.c -o $(HERE)/build_pc/fpu_check -lm
	$(HERE)/build_pc/fpu_check

.PHONY: all run pc pcrun mister music fpucheck

# the names of addresses from a crash's "the calls:" line: make -C port names ADDRS="080ad984 0809c1a2 ..."
names:
	@for a in $(ADDRS); do nm -n $(HERE)/build_pc/ikaruga | awk -v a=$$a 'BEGIN{t=strtonum("0x" a)} {v=strtonum("0x" $$1); if (v <= t) {n=$$3; o=t-v} else exit} END{printf "%s  %s+0x%x\n", a, n, o}'; done
