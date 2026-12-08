# app-mtg
#
#   make                    build the loadable app: build/mtg.app.elf
#   make install SLOT=1     write it to the Sticky (apps slot 1)
#   make APP_LANG=en        English UI (default: German)
#   make test               host-side unit tests of the game core
#   make check-freestanding compile the core for the Sticky and list any
#                           symbols it would need from the host at load time

APP     := mtg
SRCS    := src/main.c src/mtg_core.c
SDK_UI  := 1
SLOT    ?= 1
SDK_DIR ?= ../sdk
include $(SDK_DIR)/mk/app.mk

XNM  := $(TOOLCHAIN)/xtensa-esp32s3-elf-nm
CORE := src/mtg_core.c

test: build/test_mtg_core
	./build/test_mtg_core

build/test_mtg_core: test/test_mtg_core.c $(CORE) src/mtg_core.h
	@mkdir -p build
	cc -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -g -o $@ test/test_mtg_core.c $(CORE)

check-freestanding: $(CORE) src/mtg_core.h
	@mkdir -p build
	$(CC) -Os -mlongcalls -fPIC -ffreestanding -Wall -Wextra -Werror -c $(CORE) -o build/mtg_core.xtensa.o
	@undef=$$($(XNM) -u build/mtg_core.xtensa.o); \
	if [ -n "$$undef" ]; then echo "core needs host symbols:"; echo "$$undef"; exit 1; \
	else echo "mtg_core: freestanding, no external symbols"; fi

.PHONY: test check-freestanding
