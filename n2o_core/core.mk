# The shared core's sources and flags, included by n2o_linux/Makefile and n2o_3ds/Makefile.
CORE_DIR := $(dir $(lastword $(MAKEFILE_LIST)))
CORE_SRC := $(sort $(wildcard $(CORE_DIR)src/*.c) $(wildcard $(CORE_DIR)src/*/*.c))
# ENet, unmodified (third_party/enet/PINNED.txt), with its own flags. unix.c is Linux's; the 3DS has its own socket layer.
ENET_DIR := $(CORE_DIR)../third_party/enet/
ENET_SRC := $(addprefix $(ENET_DIR),callbacks.c compress.c host.c list.c packet.c peer.c protocol.c)
ENET_CFLAGS := -std=gnu11 -w -I$(ENET_DIR)include
CORE_CFLAGS := -std=gnu11 -Wall -Wextra -Werror -Wdouble-promotion -Wfloat-conversion -Wshadow \
               -Wstrict-prototypes -ffp-contract=off -fno-math-errno -I$(CORE_DIR)include -isystem $(ENET_DIR)include
