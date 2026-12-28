#---------------------------------------------------------------------------------
# Clear the implicit built in rules
#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------

ifeq ($(strip $(PSL1GHT)),)
$(error "Please set PSL1GHT in your environment. export PSL1GHT=<path>")
endif

# one startup code for all programs, so not a debug build that replaces it
override DEBUG	:=

include	$(PSL1GHT)/ppu_rules

BUILD		:=	build

ifeq ($(strip $(PS3DEV)),)
$(error "Please set PS3DEV in your environment. export PS3DEV=<path>")
endif

#---------------------------------------------------------------------------------
ifeq ($(strip $(PLATFORM)),)
#---------------------------------------------------------------------------------
export BASEDIR		:= $(CURDIR)
export DEPS			:= $(BASEDIR)/deps

#---------------------------------------------------------------------------------
else
#---------------------------------------------------------------------------------

export DEPSDIR		:=	$(DEPS)/$(PLATFORM)

#---------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------

#---------------------------------------------------------------------------------
LD			:=	$(PREFIX)ld

DEFINCS		:=	-I$(BASEDIR) -I$(BASEDIR)/../include
INCLUDES	:=	$(DEFINCS)

CFLAGS		:= -O2 -mcpu=cell -mregnames -Wall $(MACHDEP) $(INCLUDES) -Wa,-mcell
ASFLAGS		:=	$(MACHDEP) -mcpu=cell -mregnames -D__ASSEMBLY__ -Wa,-mcell $(INCLUDES)

#---------------------------------------------------------------------------------
VPATH :=	$(BASEDIR)

#---------------------------------------------------------------------------------
OBJS		:= \
			crt0.o crt1.o lv2-crti.o lv2-crtn.o lv2-sprx.o \
			lv2-prx-crt.o lv2-prx-libc.o

all: ppu

#---------------------------------------------------------------------------------
ppu:
#---------------------------------------------------------------------------------
	@[ -d $(DEPS)/ppu ] || mkdir -p $(DEPS)/ppu
	@[ -d ppu ] || mkdir -p ppu
	@$(MAKE) PLATFORM=ppu crts -C ppu -f $(CURDIR)/Makefile

#---------------------------------------------------------------------------------
install: all
#---------------------------------------------------------------------------------
	@cp -frv $(CURDIR)/ppu/lv2-*.o $(PS3DEV)/ppu/ppu/lib
	@cp -frv $(CURDIR)/lv2.ld $(PS3DEV)/ppu/ppu/lib
	@cp -frv $(CURDIR)/lv2-prx.ld $(PS3DEV)/ppu/ppu/lib

.PHONY: crts ppu install

#---------------------------------------------------------------------------------
crts: $(OBJS)
	  @$(LD) -r crt0.o crt1.o -o lv2-crt0.o

# The PRX crt is one object: the entry points and export/import record
# framing (lv2-prx-crt.S) plus the C module runtime (lv2-prx-init.c).
prx-crt-asm.o: lv2-prx-crt.S
	@echo $(notdir $<)
	@$(CC) $(ASFLAGS) -c $< -o $@

prx-crt-init.o: lv2-prx-init.c
	@echo $(notdir $<)
	@$(CC) $(CFLAGS) -c $< -o $@

lv2-prx-crt.o: prx-crt-asm.o prx-crt-init.o
	@$(LD) -r $^ -o $@
#---------------------------------------------------------------------------------

#---------------------------------------------------------------------------------
clean:
#---------------------------------------------------------------------------------
	@echo clean ...
	@rm -fr ppu
	@rm -fr $(DEPS)

-include $(DEPSDIR)/*.d
