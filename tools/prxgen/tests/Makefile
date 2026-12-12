#---------------------------------------------------------------------------------
# Builds the prxgen test fixtures with the PPU toolchain into tests/out/fixtures.
# `make check' in tools/prxgen runs this first, so the tests always exercise the
# installed toolchain and the current PRX crt/linker script.
#
#   make -C tools/prxgen/tests fixtures      (needs PS3DEV; PSL1GHT defaults to it)
#---------------------------------------------------------------------------------
.SUFFIXES:

ifeq ($(strip $(PS3DEV)),)
$(error "Please set PS3DEV in your environment. export PS3DEV=<path>")
endif

PSL1GHT	?= $(PS3DEV)
ROOT	:= $(CURDIR)/../../..
CC	:= $(PS3DEV)/ppu/bin/ppu-gcc
INC	:= -I$(ROOT)/ppu/include -I$(PSL1GHT)/ppu/include
CFLAGS	:= -O2 -Wall -mcpu=cell -ffunction-sections -fdata-sections $(INC)
PRXLD	:= -nostartfiles -Wl,-q -Wl,--no-toc-optimize -T $(ROOT)/ppu/crt/lv2-prx.ld
OUT	:= out/fixtures
TMP	:= out/obj

fixtures: $(TMP) $(OUT)
	$(CC) $(INC) -c $(ROOT)/ppu/crt/lv2-prx-crt.S -o $(TMP)/crt-asm.o
	$(CC) $(CFLAGS) -c $(ROOT)/ppu/crt/lv2-prx-init.c -o $(TMP)/crt-init.o
	$(PS3DEV)/ppu/bin/ppu-ld -r $(TMP)/crt-asm.o $(TMP)/crt-init.o -o $(TMP)/crt.o
	$(CC) $(CFLAGS) -c $(ROOT)/ppu/crt/lv2-prx-libc.c -o $(TMP)/crt-libc.o
	$(CC) $(CFLAGS) -c src/mod.c -o $(TMP)/mod.o
	$(CC) $(INC) -c src/exports.S -o $(TMP)/exports.o
	$(CC) $(PRXLD) $(TMP)/mod.o $(TMP)/exports.o $(TMP)/crt.o -o $(OUT)/good.elf
	$(CC) -nostartfiles -T $(ROOT)/ppu/crt/lv2-prx.ld $(TMP)/mod.o $(TMP)/exports.o $(TMP)/crt.o -o $(OUT)/noq.elf
	$(CC) $(CFLAGS) -c $(ROOT)/templates/prx/source/module.c -o $(TMP)/small.o
	$(CC) $(INC) -c $(ROOT)/templates/prx/source/exports.S -o $(TMP)/small_exports.o
	$(CC) $(PRXLD) $(TMP)/small.o $(TMP)/small_exports.o $(TMP)/crt.o -o $(OUT)/small.elf
	$(CC) $(CFLAGS) -c src/tls.c -o $(TMP)/tls.o
	$(CC) $(PRXLD) $(TMP)/tls.o $(TMP)/crt.o -o $(OUT)/tls.elf
	$(CC) $(CFLAGS) -c src/libc.c -o $(TMP)/libc.o
	$(CC) $(PRXLD) $(TMP)/libc.o $(TMP)/crt.o $(TMP)/crt-libc.o -L$(PSL1GHT)/ppu/lib -lrt -llv2 -o $(OUT)/libc.elf
	$(CC) $(PRXLD) $(TMP)/libc.o $(TMP)/crt.o -L$(PSL1GHT)/ppu/lib -lrt -llv2 -o $(OUT)/libc-nolibc.elf
	$(PS3DEV)/ppu/bin/ppu-strip -g $(OUT)/good.elf $(OUT)/noq.elf $(OUT)/tls.elf $(OUT)/small.elf \
		$(OUT)/libc.elf $(OUT)/libc-nolibc.elf

$(TMP) $(OUT):
	@mkdir -p $@

.PHONY: fixtures
