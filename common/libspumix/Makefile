#---------------------------------------------------------------------------------
# libspumix: lib/libspumix.a with the mix job built in; its sample is samples/audio/spumixtest
#
#   make            the mix job in spu/, then the library
#   make install    libspumix.a and spumix/spumix.h into $(PSL1GHT)/ppu
#   make clean
#
# Like libspumars it builds from the headers of this PSL1GHT tree, before PSL1GHT is installed,
# and embeds its SPU program as C made with od, as bin2s is built only after common/.
#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------
ifeq ($(strip $(PSL1GHT)),)
$(error "Please set PSL1GHT in your environment. export PSL1GHT=<path>")
endif

include $(PSL1GHT)/ppu_rules

TARGET		:=	libspumix
LIBDIR		:=	lib
BUILD		:=	build

CFLAGS		=	-O2 -Wall -mcpu=cell $(MACHDEP) $(INCLUDE)

#---------------------------------------------------------------------------------
ifneq ($(BUILD),$(notdir $(CURDIR)))
#---------------------------------------------------------------------------------

export BASEDIR	:=	$(CURDIR)
export OUTPUT	:=	$(CURDIR)/$(LIBDIR)/$(TARGET)
export VPATH	:=	$(CURDIR)/source
export DEPSDIR	:=	$(CURDIR)/$(BUILD)

# the mix job first: spumix.c finds it by symbol
export OFILES	:=	spumix_job.o spumix.o

export INCLUDE	:=	-I$(CURDIR)/include \
					-I$(CURDIR)/source \
					-I$(CURDIR)/../libspumars/include/common \
					-I$(CURDIR)/../libspumars/include/ppu \
					-I$(CURDIR)/../../ppu/include

.PHONY: all job $(BUILD) install install-header clean

#---------------------------------------------------------------------------------
all: $(BUILD)

job:
	@$(MAKE) --no-print-directory -C spu

$(BUILD): job
	@[ -d $@ ] || mkdir -p $@
	@[ -d $(LIBDIR) ] || mkdir -p $(LIBDIR)
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

install-header:
	@[ -d $(PSL1GHT)/ppu/include ] || mkdir -p $(PSL1GHT)/ppu/include
	@cp -frv $(CURDIR)/include/spumix $(PSL1GHT)/ppu/include

install: all install-header
	@[ -d $(PSL1GHT)/ppu/lib ] || mkdir -p $(PSL1GHT)/ppu/lib
	@cp -frv $(OUTPUT).a $(PSL1GHT)/ppu/lib

clean:
	@echo clean ...
	@$(MAKE) --no-print-directory -C spu clean
	@rm -fr $(BUILD) $(LIBDIR)

#---------------------------------------------------------------------------------
else

DEPENDS	:=	$(OFILES:.o=.d)

$(OUTPUT).a: $(OFILES)

# the mix job's ELF as a C array, with its size
spumix_job.c: $(BASEDIR)/spu/spumix_job.bin
	@echo generating ... $(notdir $@)
	@echo '__attribute__((aligned(128))) const unsigned char spumix_job_elf[] = {' > $@.tmp
	@od -v -A n -t x1 $< | \
		sed -e '/^$$/d' -e 's/  */,0x/g' -e 's/^,//' -e 's/ *$$/,/' -e 's/,0x,$$//' >> $@.tmp
	@echo '};' >> $@.tmp
	@echo 'const unsigned int spumix_job_elf_size = sizeof(spumix_job_elf);' >> $@.tmp
	@mv -f $@.tmp $@

-include $(DEPENDS)

#---------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------
