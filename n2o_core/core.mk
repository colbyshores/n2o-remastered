# The shared core's sources and flags, included by n2o_linux/Makefile and n2o_3ds/Makefile.
CORE_DIR := $(dir $(lastword $(MAKEFILE_LIST)))
CORE_SRC := $(sort $(wildcard $(CORE_DIR)src/*.c) $(wildcard $(CORE_DIR)src/*/*.c))
CORE_CFLAGS := -std=gnu11 -Wall -Wextra -Werror -Wdouble-promotion -Wfloat-conversion -Wshadow \
               -Wstrict-prototypes -ffp-contract=off -fno-math-errno -I$(CORE_DIR)include
