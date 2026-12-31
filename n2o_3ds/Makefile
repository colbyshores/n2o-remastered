# N2O for the Nintendo 3DS (Citro3D).
#
#   make -C n2o_3ds            ../build-3ds/n2o.3dsx
#   make -C n2o_3ds cia        ../build-3ds/n2o.cia
#   make -C n2o_3ds probe      ../build-3ds/probe/n2o.3dsx: the renderer's test scene, no game data
#   make -C n2o_3ds clean
#
# ASSETS holds the converted packs (tools/assets/n2o_convert.py): 3ds-256/, 3ds-512/ and music/.
# Whichever tiers exist go into the romfs. OUT and ASSETS can be overridden to build elsewhere.

DEVKITPRO ?= /opt/devkitpro
DEVKITARM ?= $(DEVKITPRO)/devkitARM
export DEVKITPRO DEVKITARM
export PATH := $(DEVKITPRO)/tools/bin:$(DEVKITARM)/bin:$(PATH)

HERE    := $(patsubst %/,%,$(dir $(abspath $(lastword $(MAKEFILE_LIST)))))
OUT     ?= $(HERE)/../build-3ds
ASSETS  ?= $(HERE)/../build-assets
PYTHON  ?= python3
ART     := $(HERE)/../art
ARTTOOL := $(HERE)/../tools/assets/n2o_logo.py
# Which texture sets go in: 256 is for the Old 3DS, 512 for the New.
TIERS   ?= 256 512
TRACKS  := 10
VERSION := $(HERE)/tools/version.py
UPDATER := $(HERE)/../third_party/3ds-updater
PORTLIBS := $(DEVKITPRO)/portlibs/3ds
# tools/build_port.sh cia downloads both into build-assets/tools/cia and sets these.
MAKEROM    ?= $(ASSETS)/tools/cia/makerom
BANNERTOOL ?= $(ASSETS)/tools/cia/bannertool

all: $(OUT)/n2o.3dsx
.PHONY: all cia probe clean romfs FORCE
.DELETE_ON_ERROR:
.SUFFIXES:

include $(HERE)/../n2o_core/core.mk

CC      := arm-none-eabi-gcc
ARCH    := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
CFLAGS  := $(ARCH) -O2 -g -ffunction-sections -fdata-sections -mword-relocations -D__3DS__ \
           $(CORE_CFLAGS) -I$(HERE)/src -I$(OUT)/shaders -isystem $(DEVKITPRO)/libctru/include
# HW=1: a build for the hardware appliance, settings baked in (src/main_3ds.c, "hardware runs").
ifeq ($(HW),1)
HW_SECONDS ?= 60
HW_LEVEL   ?= -1
# Nobody can move the appliance's slider from here: HW_STEREO=1 forces it up (stereo), 2 forces it down (mono, or
# wide with HW_WIDE=1), 0 reads the console's slider as a person's build does.
HW_STEREO  ?= 0
# HW_WIDE=1 forces the 800x240 top screen whenever the slider is down, whatever the saved option says: the appliance
# can carry no settings file, so pair it with HW_STEREO=2. It changes nothing in a normal build.
HW_WIDE    ?= 0
# HW_AA=1 forces 2x AA — the oversized targets and the display transfer's 2x1 downscale — whatever the saved option
# says. It goes with any stereo or wide setting; a target that does not fit in video memory falls back to the plain size.
HW_AA      ?= 0
# HW_BENCH=1 runs the experiment of n2o/bench.h instead of the game, under four minutes; HW_LOD is a chain of detailed
# insects as n2o/look.h reads it, for example HW_LOD=600/300/0:48/20x8,1200/600/300.
HW_BENCH   ?= 0
HW_LOD     ?=
# HW_TOUR=360 flies through all stages from HW_LEVEL on and shows that many steps of each, about six minutes for all.
HW_TOUR    ?= 0
# HW_NET=1 hosts a network game, 2 joins the one at HW_NET_ADDRESS (four numbers with dots). The computer flies.
HW_NET     ?= 0
HW_NET_ADDRESS ?=
# PROFILE=1 also logs where the CPU's time goes (n2o/prof.h).
PROFILE    ?= 0
ifeq ($(PROFILE),1)
CFLAGS += -DN2O_PROFILE
endif
HW_BUILD   ?= $(shell date +%Y%m%d-%H%M%S)
CFLAGS += -DN2O_HW_SECONDS=$(HW_SECONDS) -DN2O_HW_LEVEL=$(HW_LEVEL) -DN2O_HW_STEREO=$(HW_STEREO) \
          -DN2O_HW_WIDE=$(HW_WIDE) -DN2O_HW_AA=$(HW_AA) \
          -DN2O_HW_BENCH=$(HW_BENCH) -DN2O_HW_TOUR=$(HW_TOUR) -DN2O_HW_LOD='"$(HW_LOD)"' \
          -DN2O_HW_NET=$(HW_NET) -DN2O_HW_NET_ADDRESS='"$(HW_NET_ADDRESS)"' -DN2O_HW_BUILD='"$(HW_BUILD)"'
else
CFLAGS += -DN2O_HW_STEREO=0 -DN2O_HW_WIDE=0 -DN2O_HW_AA=0
endif
# SD_BAIT=1: the old per-second log line back in a person's build, so `tools/build_port.sh sdcheck` can show it fails.
ifeq ($(SD_BAIT),1)
CFLAGS += -DN2O_SD_BAIT
endif
LDFLAGS := -specs=3dsx.specs $(ARCH) -g -Wl,--gc-sections -Wl,-Map,$(OUT)/n2o.map
LIBS    := -L$(DEVKITPRO)/libctru/lib -lcitro3d -lctru -lm

PORT_SRC := $(HERE)/src/main_3ds.c $(HERE)/src/render_c3d.c $(HERE)/src/hw_loop.c
ifeq ($(PROBE),1)                       # the test scene stands in for the game
PORT_SRC += $(HERE)/tools/probe.c
CORE_SRC := $(CORE_DIR)src/math.c
ENET_SRC :=
else ifneq ($(wildcard $(HERE)/src/audio_3ds.c),)
PORT_SRC += $(HERE)/src/audio_3ds.c
else                                    # silent: the core's mixer has nothing to drive
PORT_SRC += $(HERE)/src/audio_null.c
CORE_SRC := $(filter-out $(CORE_DIR)src/audio/%,$(CORE_SRC))
endif
LINK     := $(CC)
ifneq ($(PROBE),1)
PORT_SRC += $(HERE)/src/net_3ds.c
# Updates (src/update_3ds.cpp). The library is not ours and keeps its own warnings to itself.
LIBS     := -L$(PORTLIBS)/lib -lcurl -lmbedtls -lmbedx509 -lmbedcrypto $(LIBS) -lz
LINK     := arm-none-eabi-g++
# The library's own poll() for curl: without the wrap curl waits inside the socket service and a download crawls.
LDFLAGS  += -Wl,--wrap=poll
UPD_OBJ  := $(OUT)/update/update_3ds.o $(OUT)/update/updater_3ds.o
CXXFLAGS := $(ARCH) -O2 -g -ffunction-sections -fdata-sections -mword-relocations -D__3DS__ -DTHREEDS_UPDATER -std=gnu++17 -fno-exceptions -fno-rtti \
            -fno-math-errno -ffp-contract=off -I$(CORE_DIR)include -I$(HERE)/src -I$(OUT)/update -isystem $(UPDATER)/include \
            -isystem $(DEVKITPRO)/libctru/include -isystem $(PORTLIBS)/include
endif
ENET_OBJ := $(patsubst $(ENET_DIR)%.c,$(OUT)/enet/%.o,$(ENET_SRC))
CORE_OBJ := $(patsubst $(CORE_DIR)src/%.c,$(OUT)/core/%.o,$(CORE_SRC))
PORT_OBJ := $(patsubst %.c,$(OUT)/port/%.o,$(notdir $(PORT_SRC)))
OBJ      := $(CORE_OBJ) $(ENET_OBJ) $(PORT_OBJ) $(UPD_OBJ) $(OUT)/shaders/n2o_shbin.o

vpath %.c $(HERE)/src $(HERE)/tools

$(OUT)/core/%.o: $(CORE_DIR)src/%.c $(OUT)/flags
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/enet/%.o: $(ENET_DIR)%.c $(OUT)/flags
	@mkdir -p $(@D)
	$(CC) $(ARCH) -O2 -g -ffunction-sections -fdata-sections -mword-relocations -D__3DS__ $(ENET_CFLAGS) -isystem $(DEVKITPRO)/libctru/include -MMD -MP -c $< -o $@

$(OUT)/port/%.o: %.c $(OUT)/flags $(OUT)/shaders/n2o_shbin.o
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/update/n2o_version.h: $(HERE)/VERSION $(VERSION)
	@mkdir -p $(@D)
	$(PYTHON) $(VERSION) --header $@

$(OUT)/update/update_3ds.o: $(HERE)/src/update_3ds.cpp $(OUT)/update/n2o_version.h $(OUT)/flags $(HERE)/Makefile
	arm-none-eabi-g++ $(CXXFLAGS) -Wall -Wextra -Werror -Wdouble-promotion -MMD -MP -c $< -o $@

$(OUT)/update/updater_3ds.o: $(UPDATER)/src/updater_3ds.cpp $(OUT)/flags $(HERE)/Makefile
	@mkdir -p $(@D)
	arm-none-eabi-g++ $(CXXFLAGS) -w -MMD -MP -c $< -o $@

$(OUT)/shaders/n2o_shbin.o: $(HERE)/shaders/n2o.v.pica
	@mkdir -p $(@D)
	picasso -o $(@D)/n2o.shbin $<
	cd $(@D) && bin2s -a 4 -H n2o_shbin.h n2o.shbin > n2o_shbin.s
	$(CC) $(ARCH) -x assembler-with-cpp -c $(@D)/n2o_shbin.s -o $@

# Rewritten only when the text changes, so new flags or a new source list rebuild what they touch.
$(OUT)/flags: export FLAGS_TEXT = $(CFLAGS)      # through the environment: the flags contain quotes
$(OUT)/flags: FORCE
	@mkdir -p $(@D)
	@printf '%s\n' "$$FLAGS_TEXT" | cmp -s - $@ || printf '%s\n' "$$FLAGS_TEXT" > $@
$(OUT)/objects: FORCE
	@mkdir -p $(@D)
	@echo '$(OBJ)' | cmp -s - $@ || echo '$(OBJ)' > $@

$(OUT)/n2o.elf: $(OBJ) $(OUT)/objects
	$(LINK) $(LDFLAGS) $(OBJ) $(LIBS) -o $@

# Copies what is new. Nothing is removed: after taking a tier or a track away, `make clean` first.
# The converter also links the music into each tier's directory; one copy is enough here.
stage = mkdir -p $(OUT)/romfs/$(2) && for f in $(1); do t=$(OUT)/romfs/$(2)/$${f\#\#*/}; \
          [ $$f -ef $$t ] || cp -u $$f $$t || exit 1; done && echo "romfs: $(2)"
romfs: FORCE
	@mkdir -p $(OUT)/romfs
	@$(if $(and $(filter 256,$(TIERS)),$(wildcard $(ASSETS)/3ds-256/n2o.pak)),$(call stage,$(ASSETS)/3ds-256/n2o.pak,256))
	@$(if $(and $(filter 512,$(TIERS)),$(wildcard $(ASSETS)/3ds-512/n2o.pak)),$(call stage,$(ASSETS)/3ds-512/n2o.pak,512))
	@[ "$(HW)" = 1 ] || [ ! -d $(ASSETS)/music ] || [ $(words $(wildcard $(ASSETS)/music/*.dsp)) -eq $(TRACKS) ] || \
	  { echo "romfs: $(words $(wildcard $(ASSETS)/music/*.dsp)) of $(TRACKS) music tracks in $(ASSETS)/music"; exit 1; }
	@$(if $(wildcard $(ASSETS)/music/*.dsp),$(call stage,$(wildcard $(ASSETS)/music/*.dsp),music))
	@[ -n "$$(ls $(OUT)/romfs)" ] || { echo "romfs: no packs in $(ASSETS); the program will say so on screen"; \
	  echo "no packs were staged" > $(OUT)/romfs/empty.txt; }

$(OUT)/icon.png: $(ART)/icon.png $(ARTTOOL)
	@mkdir -p $(@D)
	PYTHONDONTWRITEBYTECODE=1 $(PYTHON) $(ARTTOOL) 48 $@

$(OUT)/n2o.smdh: $(OUT)/icon.png $(HERE)/Makefile
	smdhtool --create "N2O" "Nitrous Oxide" "killprocess" $< $@

$(OUT)/n2o.3dsx: $(OUT)/n2o.elf $(OUT)/n2o.smdh romfs
	3dsxtool $< $@ --smdh=$(OUT)/n2o.smdh --romfs=$(OUT)/romfs

probe:
	@mkdir -p $(OUT)/probe/assets/3ds-256
	tex3ds -f etc1a4 -m gaussian -z none -o $(OUT)/probe/assets/3ds-256/n2o.pak $(HERE)/tools/probe.png
	$(MAKE) -f $(HERE)/Makefile PROBE=1 OUT=$(OUT)/probe ASSETS=$(OUT)/probe/assets all

cia: $(OUT)/n2o.cia

# The banner, committed in banner/ (owner, 2026-12-25): the beetle model and the sound "I want you to trip like I do"
# in one file. `tools/build_port.sh banner` remakes it.
BANNER ?= $(HERE)/../banner/banner.bnr

# The HOME Menu shows such a banner only if the flag "extended banner" is set, which smdhtool does not know.
$(OUT)/n2o_cia.smdh: $(OUT)/n2o.smdh
	$(PYTHON) -c "import sys; d = bytearray(open(sys.argv[1], 'rb').read()); d[0x2028] |= 0x20; open(sys.argv[2], 'wb').write(d)" $< $@

$(OUT)/n2o.cia: $(HERE)/VERSION $(OUT)/n2o.elf $(OUT)/n2o_cia.smdh $(BANNER) $(HERE)/assets/n2o.rsf romfs
	$(MAKEROM) -f cia -o $@ -rsf $(HERE)/assets/n2o.rsf -target t -exefslogo -elf $(OUT)/n2o.elf \
	  -icon $(OUT)/n2o_cia.smdh -banner $(BANNER) -DAPP_ROMFS=$(OUT)/romfs -ver $(shell $(PYTHON) $(VERSION) --packed)
	$(PYTHON) $(VERSION) --check $@

clean:
	rm -rf $(OUT)

-include $(OBJ:.o=.d)
