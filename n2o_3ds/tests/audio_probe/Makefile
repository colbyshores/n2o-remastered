# The audio probe: n2o_3ds/src/audio_3ds.c with synthetic sounds, no game data.
#   make            ../../../build-3ds/audio_probe/n2o_audio_probe.3dsx
#   make cia        ... .cia, installable (core 1 rules can differ from a .3dsx)
#   make clean
DEVKITPRO ?= /opt/devkitpro
DEVKITARM ?= $(DEVKITPRO)/devkitARM
export PATH := $(DEVKITPRO)/tools/bin:$(DEVKITARM)/bin:$(PATH)

HERE    := $(patsubst %/,%,$(dir $(abspath $(lastword $(MAKEFILE_LIST)))))
ROOT    := $(HERE)/../../..
OUT     ?= $(ROOT)/build-3ds/audio_probe
MAKEROM ?= $(ROOT)/../forsaken/tools/makerom
HOSTCC  ?= cc
NAME    := $(OUT)/n2o_audio_probe

SRC     := $(HERE)/main.c $(ROOT)/n2o_3ds/src/audio_3ds.c $(ROOT)/n2o_core/src/pack.c \
           $(addprefix $(ROOT)/n2o_core/src/audio/,dsp_adpcm.c engine.c stream.c)
HEADERS := $(wildcard $(ROOT)/n2o_core/include/n2o/*.h $(ROOT)/n2o_core/src/audio/*.h $(ROOT)/n2o_3ds/src/audio_*.h)
TESTS   := $(ROOT)/n2o_core/tests/audio
ARCH    := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
CFLAGS  := $(ARCH) -O2 -g -std=gnu11 -Wall -Wextra -Werror -Wdouble-promotion -Wfloat-conversion -Wshadow \
           -Wstrict-prototypes -ffp-contract=off -fno-math-errno -mword-relocations -ffunction-sections \
           -D__3DS__ -I$(ROOT)/n2o_core/include -isystem $(DEVKITPRO)/libctru/include
LDFLAGS := -specs=3dsx.specs -Wl,--gc-sections -Wl,--wrap=fread,--wrap=aptHook -L$(DEVKITPRO)/libctru/lib

all: $(NAME).3dsx
.PHONY: all cia clean
.DELETE_ON_ERROR:

$(OUT)/romfs/n2o.pak: $(HERE)/make_assets.c $(TESTS)/dsp_encode.h $(TESTS)/test_pack.h $(ROOT)/n2o_core/src/audio/dsp_adpcm.c
	@mkdir -p $(OUT)/romfs/music
	$(HOSTCC) -std=gnu11 -O2 -Wall -Wextra -Werror -I$(ROOT)/n2o_core/include -I$(TESTS) $(HERE)/make_assets.c \
	  $(ROOT)/n2o_core/src/audio/dsp_adpcm.c -o $(OUT)/make_assets -lm
	$(OUT)/make_assets $(OUT)/romfs

$(NAME).elf: $(SRC) $(HEADERS) $(HERE)/Makefile
	@mkdir -p $(OUT)
	arm-none-eabi-gcc $(CFLAGS) $(LDFLAGS) $(SRC) -lctru -lm -o $@

$(NAME).smdh: $(HERE)/Makefile
	@mkdir -p $(OUT)
	smdhtool --create "N2O audio probe" "Core 1, streaming and voices" "n2o_remix" $(DEVKITPRO)/libctru/default_icon.png $@

$(NAME).3dsx: $(NAME).elf $(NAME).smdh $(OUT)/romfs/n2o.pak
	3dsxtool $< $@ --smdh=$(NAME).smdh --romfs=$(OUT)/romfs

cia: $(NAME).cia
$(NAME).cia: $(NAME).elf $(NAME).smdh $(OUT)/romfs/n2o.pak $(HERE)/probe.rsf
	$(MAKEROM) -f cia -target t -exefslogo -o $@ -rsf $(HERE)/probe.rsf -elf $< -icon $(NAME).smdh \
	  -DAPP_ROMFS=$(OUT)/romfs

clean:
	rm -rf $(OUT)
