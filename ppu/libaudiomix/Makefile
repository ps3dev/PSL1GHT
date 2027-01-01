#---------------------------------------------------------------------------------
# libaudiomix: lib/libaudiomix.a with the mix job built in; its sample is samples/audio/audiomixtest
#
#   make            the mix job in spu/, then the library
#   make install    the libraries in lib/ into $(PSL1GHT)/ppu/lib; its header,
#                   ppu/include/audiomix/audiomix.h, is installed with the other
#                   ppu/include headers by ppu/Makefile
#   make clean
#
# It builds from the headers of this PSL1GHT tree (libspumars' from common/), before PSL1GHT is
# installed, and embeds its SPU program as C with bin2c (base_rules), as bin2s is built only
# after ppu/.
#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------
ifeq ($(strip $(PSL1GHT)),)
$(error "Please set PSL1GHT in your environment. export PSL1GHT=<path>")
endif

include $(PSL1GHT)/ppu_rules

TARGET		:=	libaudiomix$(DEBUG_SUFFIX)
LIBDIR		:=	lib
BUILD		:=	build$(DEBUG_SUFFIX)

CFLAGS		=	-O2 -Wall -mcpu=cell $(MACHDEP) $(INCLUDE)

#---------------------------------------------------------------------------------
ifneq ($(BUILD),$(notdir $(CURDIR)))
#---------------------------------------------------------------------------------

export BASEDIR	:=	$(CURDIR)
export OUTPUT	:=	$(CURDIR)/$(LIBDIR)/$(TARGET)
export VPATH	:=	$(CURDIR)/source
export DEPSDIR	:=	$(CURDIR)/$(BUILD)

# the mix job first: audiomix.c finds it by symbol
export OFILES	:=	audiomix_job.o audiomix.o vag.o

export INCLUDE	:=	-I$(CURDIR)/source \
					-I$(CURDIR)/../../common/libspumars/include/common \
					-I$(CURDIR)/../../common/libspumars/include/ppu \
					-I$(CURDIR)/../include

.PHONY: all job $(BUILD) install clean

#---------------------------------------------------------------------------------
all: $(BUILD)

job:
	@$(MAKE) --no-print-directory -C spu

$(BUILD): job
	@[ -d $@ ] || mkdir -p $@
	@[ -d $(LIBDIR) ] || mkdir -p $(LIBDIR)
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

install: all
	@[ -d $(PSL1GHT)/ppu/lib ] || mkdir -p $(PSL1GHT)/ppu/lib
	@cp -frv $(CURDIR)/$(LIBDIR)/*.a $(PSL1GHT)/ppu/lib

clean:
	@echo clean ...
	@$(MAKE) --no-print-directory -C spu clean
	@rm -fr build build_dbg $(LIBDIR)

#---------------------------------------------------------------------------------
else

DEPENDS	:=	$(OFILES:.o=.d)

$(OUTPUT).a: $(OFILES)

# the mix job's ELF as a C array, with its size
audiomix_job.c: $(BASEDIR)/spu/audiomix_job.bin
	$(call bin2c,audiomix_job_elf)

-include $(DEPENDS)

#---------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------
