#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------

ifeq ($(strip $(PSL1GHT)),)
$(error "Please set PSL1GHT in your environment. export PSL1GHT=<path>")
endif

include	$(PSL1GHT)/ppu_rules

BUILD		:=	build
SOURCES		:=	../common .
INCLUDES	:=	.

#---------------------------------------------------------------------------------
ifeq ($(strip $(PLATFORM)),)
#---------------------------------------------------------------------------------
export BASEDIR		:= $(CURDIR)
export DEPS			:= $(BASEDIR)/deps
export LIBS			:= $(BASEDIR)/lib

#---------------------------------------------------------------------------------
# automatically build a list of object files for our project
#---------------------------------------------------------------------------------
export CFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
export CPPFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))
export sFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.s)))
export SFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.S)))

export OFILES		:=	$(CPPFILES:.cpp=.o) $(CFILES:.c=.o) \
						$(sFILES:.s=.o) $(SFILES:.S=.o)

export VPATH		:=	$(foreach dir,$(SOURCES),$(CURDIR)/$(dir))

export INCLUDE		:=	$(foreach dir,$(INCLUDES), -iquote $(CURDIR)/$(dir)) \
						-I$(BASEDIR)/../../include


#---------------------------------------------------------------------------------
else
#---------------------------------------------------------------------------------

export LIBDIR		:= $(LIBS)/$(PLATFORM)
export DEPSDIR		:= $(DEPS)/$(PLATFORM)

#---------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------


LIBRARY		:= $(LIBDIR)/libsysutil

#---------------------------------------------------------------------------------
LD			:=	$(PREFIX)ld

CFLAGS		:= -O2 -mregnames -Wall -mcpu=cell $(MACHDEP) $(INCLUDE) -Wa,-mcell
ASFLAGS		:= $(MACHDEP) -mregnames -mcpu=cell -D__ASSEMBLY__ -Wa,-mcell $(INCLUDE)

#---------------------------------------------------------------------------------

#---------------------------------------------------------------------------------

all: ppu

#---------------------------------------------------------------------------------
ppu:
#---------------------------------------------------------------------------------
	@[ -d $(LIBS)/ppu ] || mkdir -p $(LIBS)/ppu
	@[ -d $(DEPS)/ppu ] || mkdir -p $(DEPS)/ppu
	@[ -d ppu ] || mkdir -p ppu
	@$(MAKE) PLATFORM=ppu lib -C ppu -f $(CURDIR)/Makefile

#---------------------------------------------------------------------------------
install: all
#---------------------------------------------------------------------------------
	@[ -d $(PSL1GHT)/ppu/lib ] || mkdir -p $(PSL1GHT)/ppu/lib
	@cp -frv $(CURDIR)/lib/ppu/*.a $(PSL1GHT)/ppu/lib

#---------------------------------------------------------------------------------
$(LIBRARY).a: sprx.o cellGame.o sceNpTrophy.o sysutil_wrapper.o
#---------------------------------------------------------------------------------

.PHONY: lib ppu install

#---------------------------------------------------------------------------------
lib: $(LIBRARY).a
#---------------------------------------------------------------------------------

libexport.o: libexport.c
	@$(CC) $(DEPSOPT) -S -m32 $(INCLUDE) $< -o libexport.S
	@$(CC) $(DEPSOPT) -c libexport.S -o $@

sprx.o: exports.o libexport.o
		@$(LD) -r exports.o libexport.o -o $@

# Functions of other PRX libraries: an import record each, in the same
# archive (<lib>/config.h and <lib>/exports.h).  cellGame: the game utility
# (sysutil/game.h); sceNpTrophy: trophies (sysutil/trophy.h).
SUBLIBS		:=	cellGame sceNpTrophy

$(addsuffix .o,$(SUBLIBS)): %.o: $(BASEDIR)/%/exports.h $(BASEDIR)/%/config.h $(BASEDIR)/../common/exports.S $(BASEDIR)/../common/libexport.c
	@echo $*
	@$(CC) $(MACHDEP) -mregnames -mcpu=cell -D__ASSEMBLY__ -Wa,-mcell -iquote $(BASEDIR)/$* -I$(BASEDIR)/../../include \
		-c $(BASEDIR)/../common/exports.S -o $*-exports.o
	@$(CC) -iquote $(BASEDIR)/$* -I$(BASEDIR)/../../include -S -m32 $(BASEDIR)/../common/libexport.c -o $*-libexport.S
	@$(CC) -c $*-libexport.S -o $*-libexport.o
	@$(LD) -r $*-exports.o $*-libexport.o -o $@
#---------------------------------------------------------------------------------
clean:
#---------------------------------------------------------------------------------
	@echo clean ...
	@rm -rf ppu
	@rm -rf $(DEPS)
	@rm -rf $(LIBS)

-include $(DEPSDIR)/*.d
