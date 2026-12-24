# The Linux build of the N2O port. Targets: all, test, clean. SAN=1: address and undefined sanitizers.
.DELETE_ON_ERROR:
MAKEFLAGS += --no-builtin-rules
all:

include ../n2o_core/core.mk

BUILD := ../build-linux
CC := gcc
GLSLANG := glslangValidator
OPT := -O2 -g
SUFFIX :=
ifeq ($(SAN),1)
OPT := -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=undefined
SUFFIX := -san
SAN_OBJ = $(OBJ)/tests/keep_libraries.o
endif
OBJ := $(BUILD)/obj$(SUFFIX)

# As system headers: the core's warning set is not theirs.
PKG_CFLAGS := $(patsubst -I%,-isystem %,$(shell pkg-config --cflags sdl3 vulkan))
LIBS := $(shell pkg-config --libs sdl3 vulkan) -lm
CFLAGS := $(CORE_CFLAGS) $(OPT) $(PKG_CFLAGS) -Isrc -I$(OBJ) -MMD -MP

AUDIO := $(or $(wildcard src/audio_sdl.c),src/audio_null.c)
RENDER_SRC := src/platform.c src/render_vk.c src/vk_device.c src/vk_resources.c
enet_objects := $(patsubst $(ENET_DIR)%.c,$(OBJ)/enet/%.o,$(ENET_SRC) $(ENET_DIR)unix.c)
core_objects := $(patsubst $(CORE_DIR)src/%.c,$(OBJ)/core/%.o,$(CORE_SRC)) $(enet_objects) $(OBJ)/net_linux.o
render_objects := $(RENDER_SRC:src/%.c=$(OBJ)/%.o)
app_objects := $(core_objects) $(render_objects) $(OBJ)/main.o $(AUDIO:src/%.c=$(OBJ)/%.o)
shaders := $(OBJ)/mesh_vert.h $(OBJ)/moving_vert.h $(OBJ)/walls_vert.h $(OBJ)/mesh_frag.h

all: $(BUILD)/n2o$(SUFFIX)

$(BUILD)/n2o$(SUFFIX): $(app_objects) $(SAN_OBJ)
	$(CC) $(OPT) -o $@ $^ $(LIBS)

# Draws known scenes offscreen and checks pixels, then runs the program on a made-up pack.
test: $(foreach t,test_render make_pack shoot_models shoot_walls make_look n2o,$(BUILD)/$(t)$(SUFFIX))
	tests/run.sh $(abspath $(BUILD)) "$(SUFFIX)"

$(BUILD)/test_render$(SUFFIX): $(OBJ)/tests/test_render.o $(OBJ)/core/math.o $(render_objects) $(SAN_OBJ)
	$(CC) $(OPT) -o $@ $^ $(LIBS)

# Pictures of the moving models, types and play from a converted pack, to compare two builds.
$(BUILD)/shoot_models$(SUFFIX): $(OBJ)/tests/shoot_models.o $(core_objects) $(render_objects) $(AUDIO:src/%.c=$(OBJ)/%.o) $(SAN_OBJ)
	$(CC) $(OPT) -o $@ $^ $(LIBS)

# The tunnels that move, by the vertex shader and by the CPU.
$(BUILD)/shoot_walls$(SUFFIX): $(OBJ)/tests/shoot_walls.o $(core_objects) $(render_objects) $(AUDIO:src/%.c=$(OBJ)/%.o) $(SAN_OBJ)
	$(CC) $(OPT) -o $@ $^ $(LIBS)

# Made-up detailed models and old textures for a converted pack.
$(BUILD)/make_look$(SUFFIX): $(OBJ)/tests/make_look.o $(core_objects) $(render_objects) $(AUDIO:src/%.c=$(OBJ)/%.o) $(SAN_OBJ)
	$(CC) $(OPT) -o $@ $^ $(LIBS)

$(BUILD)/make_pack$(SUFFIX): $(OBJ)/tests/make_pack.o
	$(CC) $(OPT) -o $@ $^ -lm

$(OBJ)/enet/%.o: $(ENET_DIR)%.c
	@mkdir -p $(@D)
	$(CC) $(ENET_CFLAGS) -DHAS_POLL -DHAS_SOCKLEN_T -DHAS_FCNTL $(OPT) -MMD -MP -c -o $@ $<

$(OBJ)/core/%.o: $(CORE_DIR)src/%.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c -o $@ $<

$(OBJ)/%.o: src/%.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c -o $@ $<

$(OBJ)/tests/%.o: tests/%.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c -o $@ $<

$(OBJ)/render_vk.o: $(shaders)

$(OBJ)/mesh_%.h: shaders/mesh.%
	@mkdir -p $(@D)
	$(GLSLANG) -V --target-env vulkan1.3 --quiet --vn mesh_$* -o $@ $<

$(OBJ)/moving_vert.h: shaders/mesh.vert
	@mkdir -p $(@D)
	$(GLSLANG) -V --target-env vulkan1.3 --quiet -DMOVING --vn moving_vert -o $@ $<

$(OBJ)/walls_vert.h: shaders/mesh.vert
	@mkdir -p $(@D)
	$(GLSLANG) -V --target-env vulkan1.3 --quiet -DWALLS --vn walls_vert -o $@ $<

# Only what this Makefile makes: other tools may keep files in the same folder.
clean:
	rm -rf $(BUILD)/obj $(BUILD)/obj-san
	rm -f $(foreach s,n2o test_render make_pack shoot_models shoot_walls make_look,$(BUILD)/$(s) $(BUILD)/$(s)-san)

.PHONY: all test clean
-include $(app_objects:.o=.d) $(foreach t,test_render make_pack shoot_models shoot_walls make_look,$(OBJ)/tests/$(t).d)
