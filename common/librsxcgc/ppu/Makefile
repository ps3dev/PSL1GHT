#---------------------------------------------------------------------------------
# Clear the implicit built in rules
#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------
ifeq ($(strip $(PSL1GHT)),)
$(error "Please set PSL1GHT in your environment. export PSL1GHT=<path>")
endif

include	$(PSL1GHT)/ppu_rules

BUILD		:=	build

#---------------------------------------------------------------------------------
ifeq ($(strip $(PLATFORM)),)
#---------------------------------------------------------------------------------
export BASEDIR		:= $(CURDIR)
export DEPS			:= $(BASEDIR)/deps
export LIBS			:=	$(BASEDIR)/lib

#---------------------------------------------------------------------------------
else
#---------------------------------------------------------------------------------

export LIBDIR		:= $(LIBS)/$(PLATFORM)
export DEPSDIR		:=	$(DEPS)/$(PLATFORM)$(DEBUG_SUFFIX)

#---------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------

LIBRARY		:= $(LIBDIR)/librsxcgc$(DEBUG_SUFFIX)

#---------------------------------------------------------------------------------
DEFINCS		:= -I$(BASEDIR) -I$(BASEDIR)/../common -I$(BASEDIR)/../../../ppu/include
INCLUDES	:=	$(DEFINCS)

CFLAGS		:= -O2 -mregnames -mcpu=cell $(MACHDEP) -DRSXCGC_LIBRARY $(INCLUDES) -Wa,-mcell
ASFLAGS		:=	$(MACHDEP) -mregnames -mcpu=cell -D__ASSEMBLY__ -Wa,-mcell $(INCLUDES)

#---------------------------------------------------------------------------------
VPATH :=	$(BASEDIR) \
			$(BASEDIR)/../common

#---------------------------------------------------------------------------------
# the compiler (../common, the sources of the host tool tools/rsx-cgc too) without tokenize.c,
# which generated stdlib.c from stdlib.cg; rsxcgc_ppu.c serializes rsxCgcCompile
OBJS		:= \
			atom.o binding.o cgcmain.o cgstruct.o check.o compile.o constfold.o cpp.o \
			generic_hal.o hal.o inline.o memory.o parser.o printutils.o rsx_cgbin.o \
			rsx_codegen.o rsx_fp_hal.o rsx_fp_sched.o rsx_arena.o rsx_fp_ucode.o rsx_types.o rsx_vp_hal.o \
			rsx_vp_ucode.o rsxcgc.o scanner.o semantic.o stdlib.o support.o support_iter.o \
			symbols.o tokens.o unroll.o rsxcgc_ppu.o

all: ppu

# the compiler's own rsxCgcCompile becomes rsxCgcCompileUnlocked, which the one in rsxcgc_ppu.c calls
rsxcgc.o: CFLAGS += -DrsxCgcCompile=rsxCgcCompileUnlocked

#---------------------------------------------------------------------------------
ppu:
#---------------------------------------------------------------------------------
	@[ -d $(LIBS)/ppu ] || mkdir -p $(LIBS)/ppu
	@[ -d $(DEPS)/ppu$(DEBUG_SUFFIX) ] || mkdir -p $(DEPS)/ppu$(DEBUG_SUFFIX)
	@[ -d ppu$(DEBUG_SUFFIX) ] || mkdir -p ppu$(DEBUG_SUFFIX)
	@$(MAKE) PLATFORM=ppu lib -C ppu$(DEBUG_SUFFIX) -f $(CURDIR)/Makefile

#---------------------------------------------------------------------------------
install-header:
#---------------------------------------------------------------------------------
	@[ -d $(PSL1GHT)/ppu/include/rsx ] || mkdir -p $(PSL1GHT)/ppu/include/rsx
	@cp -frv $(CURDIR)/../common/rsxcgc.h $(PSL1GHT)/ppu/include/rsx

#---------------------------------------------------------------------------------
install: all install-header
#---------------------------------------------------------------------------------
	@[ -d $(PSL1GHT)/ppu/lib ] || mkdir -p $(PSL1GHT)/ppu/lib
	@cp -frv $(CURDIR)/lib/ppu/*.a $(PSL1GHT)/ppu/lib

#---------------------------------------------------------------------------------
# the library is one object: the compiler linked together (-r), with every symbol it defines made
# local but the API in rsxcgc.h, so that its own global names (GetBase, Cg, ...) can't clash with
# a program's
#---------------------------------------------------------------------------------
librsxcgc.o: $(OBJS)
#---------------------------------------------------------------------------------
	$(VERB) echo linking ... $(notdir $@)
	$(VERB) $(PREFIX)ld -r $^ -o librsxcgc_all.o
	$(VERB) $(OBJCOPY) --keep-global-symbol=rsxCgcCompile --keep-global-symbol=rsxCgcFreeResult \
		librsxcgc_all.o $@

#---------------------------------------------------------------------------------
$(LIBRARY).a: librsxcgc.o
#---------------------------------------------------------------------------------

.PHONY: lib ppu clean install

#---------------------------------------------------------------------------------
lib: $(LIBRARY).a
#---------------------------------------------------------------------------------

#---------------------------------------------------------------------------------
clean:
#---------------------------------------------------------------------------------
	@echo clean ...
	@rm -fr ppu ppu_dbg
	@rm -fr $(DEPS)
	@rm -fr $(LIBS)

-include $(DEPSDIR)/*.d
