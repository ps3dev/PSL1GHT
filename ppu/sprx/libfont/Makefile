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
export DEPSDIR		:= $(DEPS)/$(PLATFORM)$(DEBUG_SUFFIX)

#---------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------


LIBRARY		:= $(LIBDIR)/libfont$(DEBUG_SUFFIX)

#---------------------------------------------------------------------------------
LD			:=	$(PREFIX)ld

CFLAGS		:= -O2 -mregnames -Wall -mcpu=cell -DSPRX_INTERNAL $(MACHDEP) $(INCLUDE) -Wa,-mcell
ASFLAGS		:= $(MACHDEP) -mregnames -mcpu=cell -DSPRX_INTERNAL -D__ASSEMBLY__ -Wa,-mcell $(INCLUDE)

#---------------------------------------------------------------------------------

#---------------------------------------------------------------------------------

all: ppu

#---------------------------------------------------------------------------------
ppu:
#---------------------------------------------------------------------------------
	@[ -d $(LIBS)/ppu ] || mkdir -p $(LIBS)/ppu
	@[ -d $(DEPS)/ppu$(DEBUG_SUFFIX) ] || mkdir -p $(DEPS)/ppu$(DEBUG_SUFFIX)
	@[ -d ppu$(DEBUG_SUFFIX) ] || mkdir -p ppu$(DEBUG_SUFFIX)
	@$(MAKE) PLATFORM=ppu lib -C ppu$(DEBUG_SUFFIX) -f $(CURDIR)/Makefile

#---------------------------------------------------------------------------------
install: all
#---------------------------------------------------------------------------------
	@[ -d $(PSL1GHT)/ppu/lib ] || mkdir -p $(PSL1GHT)/ppu/lib
	@cp -frv $(CURDIR)/lib/ppu/*.a $(PSL1GHT)/ppu/lib

#---------------------------------------------------------------------------------
$(LIBRARY).a: sprx.o font_wrapper.o
#---------------------------------------------------------------------------------

.PHONY: lib ppu install

#---------------------------------------------------------------------------------
lib: $(LIBRARY).a
#---------------------------------------------------------------------------------

libexport.o: libexport.c
	@$(CC) -S -m32 $(INCLUDE) $< -o libexport.S
	@$(CC) -c libexport.S -o $@
	
sprx.o: exports.o libexport.o
		@$(LD) -r exports.o libexport.o -o $@
#---------------------------------------------------------------------------------
clean:
#---------------------------------------------------------------------------------
	@echo clean ...
	@rm -rf ppu ppu_dbg
	@rm -rf $(DEPS)
	@rm -rf $(LIBS)

-include $(DEPSDIR)/*.d
