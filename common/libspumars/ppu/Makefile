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
export LIBS			:= $(BASEDIR)/lib

#---------------------------------------------------------------------------------
else
#---------------------------------------------------------------------------------

export LIBDIR		:= $(LIBS)/$(PLATFORM)
export DEPSDIR		:= $(DEPS)/$(PLATFORM)$(DEBUG_SUFFIX)

#---------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------

ifndef bin2c
$(error "bin2c is not defined: the installed base_rules is older than this tree, run make install-ctrl first")
endif

LD					:= $(CC)
LIBRARYBASE			:= $(LIBDIR)/libspumars$(DEBUG_SUFFIX)
LIBRARYTASK			:= $(LIBDIR)/libspumarstask$(DEBUG_SUFFIX)
LIBRARYJQ			:= $(LIBDIR)/libspumarsjq$(DEBUG_SUFFIX)

KERNELMODULE		:= $(BASEDIR)/../spu/lib/mars_kernel.elf
TASKMODULE			:= $(BASEDIR)/../spu/lib/mars_task_module.elf
JQMODULE			:= $(BASEDIR)/../spu/lib/mars_jq_module.elf

#---------------------------------------------------------------------------------
INCLUDES	:= -I$(BASEDIR) \
			   -I$(BASEDIR)/../include/common \
			   -I$(BASEDIR)/../include/ppu \
			   -I$(BASEDIR)/../base/common \
			   -I$(BASEDIR)/../task/common \
			   -I$(BASEDIR)/../jq/common \
			   -I$(BASEDIR)/../../../ppu/include

CFLAGS		:= -O2 -mregnames -Wall -mcpu=cell $(MACHDEP) -DLIBSPUMARS_INTERNAL $(INCLUDES) -Wa,-mcell
ASFLAGS		:=	$(MACHDEP) -mregnames -mcpu=cell -D__ASSEMBLY__ -Wa,-mcell $(INCLUDES)

#---------------------------------------------------------------------------------
VPATH :=	$(BASEDIR) \
			$(BASEDIR)/base/lib \
			$(BASEDIR)/task/lib \
			$(BASEDIR)/jq/lib

#---------------------------------------------------------------------------------
OBJSBASE	:= alloc.o ea_cell.o workload_queue.o context.o \
			   mpu_cell.o mutex_cell.o cond_cell.o callback_cell.o \
			   host_mutex_psl1ght.o mars_kernel.o

OBJSTASK	:= task.o task_signal.o task_semaphore.o task_queue.o \
			   task_event_flag.o task_barrier.o mars_task_module.o

OBJSJQ		:= jobqueue.o fence.o job_program.o mars_jq_module.o

all: ppu

#---------------------------------------------------------------------------------
ppu:
#---------------------------------------------------------------------------------
	@[ -d $(LIBS)/ppu ] || mkdir -p $(LIBS)/ppu
	@[ -d $(DEPS)/ppu$(DEBUG_SUFFIX) ] || mkdir -p $(DEPS)/ppu$(DEBUG_SUFFIX)
	@[ -d ppu$(DEBUG_SUFFIX) ] || mkdir -p ppu$(DEBUG_SUFFIX)
	@$(MAKE) PLATFORM=ppu libs -C ppu$(DEBUG_SUFFIX) -f $(CURDIR)/Makefile

#---------------------------------------------------------------------------------
install-header:
#---------------------------------------------------------------------------------
	@[ -d $(PSL1GHT)/ppu/include ] || mkdir -p $(PSL1GHT)/ppu/include
	@cp -frv $(CURDIR)/../include/common/mars $(PSL1GHT)/ppu/include
	@cp -frv $(CURDIR)/../include/ppu/mars $(PSL1GHT)/ppu/include

#---------------------------------------------------------------------------------
install: all install-header
#---------------------------------------------------------------------------------
	@[ -d $(PSL1GHT)/ppu/lib ] || mkdir -p $(PSL1GHT)/ppu/lib
	@cp -frv $(CURDIR)/lib/ppu/*.a $(PSL1GHT)/ppu/lib

#---------------------------------------------------------------------------------
DEPENDS	:=	$(OBJSBASE:.o=.d) \
			$(OBJSTASK:.o=.d) \
			$(OBJSJQ:.o=.d)

$(LIBRARYBASE).a: $(OBJSBASE)
$(LIBRARYTASK).a: $(OBJSTASK)
$(LIBRARYJQ).a: $(OBJSJQ)

# the SPU programs, as C: bin2s is built only after common/
mars_kernel.c: $(KERNELMODULE)
	$(call bin2c,mars_kernel_entry)

mars_task_module.c: $(TASKMODULE)
	$(call bin2c,mars_task_module_entry)

mars_jq_module.c: $(JQMODULE)
	$(call bin2c,mars_jq_module_entry)

#---------------------------------------------------------------------------------

.PHONY: lib ppu install

#---------------------------------------------------------------------------------
libs: libbase libtask libjq
#---------------------------------------------------------------------------------
libbase: mars_kernel.c $(LIBRARYBASE).a 
libtask: mars_task_module.c $(LIBRARYTASK).a
libjq: mars_jq_module.c $(LIBRARYJQ).a
#---------------------------------------------------------------------------------

#---------------------------------------------------------------------------------
clean:
#---------------------------------------------------------------------------------
	@echo clean ...
	@rm -rf ppu ppu_dbg
	@rm -rf $(DEPS)
	@rm -rf $(LIBS)

-include $(DEPSDIR)/*.d
