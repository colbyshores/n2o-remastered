# The subdivision probe: geometry shader against load-time mesh, timed on a console (main.c). Needs the converted 256 pack.
#
#   make                          ../../../build-3ds/tess_probe/n2o_tess_probe.3dsx: check, then arms by button, SELECT times all
#   make AUTORUN=1                .../tess_probe_auto/...: for the hardware loop. Checks, times and leaves by itself, both
#                                 eyes drawn even with the 3D slider down; no buttons, no settings file
#   make [AUTORUN=1] cia          ... .cia
#   make check                    the shaders run on this PC only (host_check.c); every build does that first
#   make clean                    both
#
# Options: BUDGET_S=170 seconds of measuring (a run takes that and about ten more); FORCE_STEREO=1 or 0 (with AUTORUN: 1).
# Results: sdmc:/3ds/n2o/tess_probe.txt, its last line is RESULT COMPLETE and the build id printed by make; n2o.log says the
# same and names the arm if the GPU stops; tess_frames.log is a picture (a PPM: rename it).
DEVKITPRO ?= /opt/devkitpro
DEVKITARM ?= $(DEVKITPRO)/devkitARM
export DEVKITPRO DEVKITARM
export PATH := $(DEVKITPRO)/tools/bin:$(DEVKITARM)/bin:$(PATH)

AUTORUN      ?= 0
BUDGET_S     ?= 170
FORCE_STEREO ?= $(AUTORUN)

HERE    := $(patsubst %/,%,$(dir $(abspath $(lastword $(MAKEFILE_LIST)))))
ROOT    := $(HERE)/../../..
CORE    := $(ROOT)/n2o_core
BASE    ?= $(ROOT)/build-3ds/tess_probe
OUT     := $(BASE)$(if $(filter 1,$(AUTORUN)),_auto)
PACK    ?= $(ROOT)/build-assets/3ds-256/n2o.pak
MAKEROM ?= $(ROOT)/../forsaken/tools/makerom
HOSTCC  ?= cc
NAME    := $(OUT)/n2o_tess_probe

SHADERS := game patch2 patch4 wave wave2
CORE_SRC := $(addprefix $(CORE)/src/,math.c pack.c tube.c) $(addprefix $(CORE)/src/game/,level.c path.c lane.c tables.c)
SRC     := $(HERE)/main.c $(HERE)/draw.c $(HERE)/scene.c $(ROOT)/n2o_3ds/src/hw_loop.c $(CORE_SRC)
HEADERS := $(wildcard $(HERE)/*.h $(CORE)/include/n2o/*.h $(CORE)/include/n2o/game/*.h $(ROOT)/n2o_3ds/src/hw_loop.h)
WARN    := -std=gnu11 -Wall -Wextra -Werror -Wdouble-promotion -Wfloat-conversion -Wshadow -Wstrict-prototypes \
           -ffp-contract=off -fno-math-errno -ffunction-sections -fdata-sections
ARCH    := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
CFLAGS  := $(ARCH) -O2 -g $(WARN) -mword-relocations -D__3DS__ -DAUTORUN=$(AUTORUN) -DFORCE_STEREO=$(FORCE_STEREO) \
           -DBUDGET_S=$(BUDGET_S) -I$(CORE)/include -I$(OUT) -isystem $(DEVKITPRO)/libctru/include
LDFLAGS := -specs=3dsx.specs -Wl,--gc-sections -L$(DEVKITPRO)/libctru/lib
SHBIN   := $(SHADERS:%=$(OUT)/%.shbin)
SHOBJ   := $(SHADERS:%=$(OUT)/%_shbin.o)

all: $(NAME).3dsx
.PHONY: all cia check clean FORCE
.DELETE_ON_ERROR:
.SUFFIXES:

$(OUT)/romfs/tess.pak: $(PACK) $(HERE)/make_pack.py
	@mkdir -p $(@D)
	python3 $(HERE)/make_pack.py $(PACK) $@ 12 0 3        # the levels of scene.c, k_scene

# The arms that draw a finished mesh use the game's own shader, whatever it is now.
$(OUT)/game.shbin: $(ROOT)/n2o_3ds/shaders/n2o.v.pica
	@mkdir -p $(@D)
	picasso -o $@ $<
$(OUT)/wave.shbin: $(HERE)/shaders/wave.v.pica
	@mkdir -p $(@D)
	picasso -o $@ $<
$(OUT)/patch2.shbin $(OUT)/wave2.shbin: $(OUT)/%.shbin: $(HERE)/shaders/%.v.pica $(HERE)/shaders/%.g.pica
	@mkdir -p $(@D)
	picasso -o $@ $^
$(OUT)/patch4.g.pica: $(HERE)/make_patch4.py
	@mkdir -p $(@D)
	python3 $< > $@
$(OUT)/patch4.shbin: $(HERE)/shaders/patch4.v.pica $(OUT)/patch4.g.pica
	picasso -o $@ $^
$(OUT)/%_shbin.o: $(OUT)/%.shbin
	cd $(OUT) && bin2s -a 4 -H $*_shbin.h $*.shbin > $*_shbin.s
	arm-none-eabi-gcc $(ARCH) -x assembler-with-cpp -c $(OUT)/$*_shbin.s -o $@

$(OUT)/host_check: $(HERE)/host_check.c $(HERE)/scene.c $(CORE_SRC) $(HEADERS)
	@mkdir -p $(@D)
	$(HOSTCC) -O2 $(filter-out -Wdouble-promotion,$(WARN)) -Wl,--gc-sections -I$(CORE)/include $(filter %.c,$^) -o $@ -lm
$(OUT)/paper.h: $(OUT)/host_check $(OUT)/romfs/tess.pak $(SHBIN)
	$(OUT)/host_check $(OUT)/romfs/tess.pak $(OUT) $@ > $(OUT)/host_check.txt || { cat $(OUT)/host_check.txt; exit 1; }
	@tail -n 1 $(OUT)/host_check.txt
check: $(OUT)/paper.h
	cat $(OUT)/host_check.txt

# New in every build, so that a result file says which build wrote it.
$(OUT)/build_id.h: FORCE
	@mkdir -p $(@D)
	@echo "#define BUILD_ID \"$$(date +%Y%m%d-%H%M%S)-$$(od -An -N3 -tx1 /dev/urandom | tr -d ' ')\"" > $@

$(NAME).elf: $(SRC) $(HEADERS) $(SHOBJ) $(OUT)/paper.h $(OUT)/build_id.h $(HERE)/Makefile
	arm-none-eabi-gcc $(CFLAGS) $(LDFLAGS) $(SRC) $(SHOBJ) -lcitro3d -lctru -lm -o $@
	@sed 's/.*"\(.*\)"/build id \1/' $(OUT)/build_id.h

$(NAME).smdh: $(HERE)/Makefile
	@mkdir -p $(OUT)
	smdhtool --create "N2O tessellation probe" "Geometry shader against load-time mesh" "n2o_remix" $(DEVKITPRO)/libctru/default_icon.png $@

$(NAME).3dsx: $(NAME).elf $(NAME).smdh $(OUT)/romfs/tess.pak
	3dsxtool $< $@ --smdh=$(NAME).smdh --romfs=$(OUT)/romfs

cia: $(NAME).cia
$(NAME).cia: $(NAME).elf $(NAME).smdh $(OUT)/romfs/tess.pak $(HERE)/probe.rsf
	$(MAKEROM) -f cia -target t -exefslogo -o $@ -rsf $(HERE)/probe.rsf -elf $< -icon $(NAME).smdh -DAPP_ROMFS=$(OUT)/romfs

clean:
	rm -rf $(BASE) $(BASE)_auto
