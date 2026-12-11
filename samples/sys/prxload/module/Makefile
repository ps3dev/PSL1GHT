#---------------------------------------------------------------------------------
# hellomod: the module half of the prxload sample.  `make' builds:
#   $(TARGET).prx                 the module (raw ELF; loads next to a raw .elf in RPCS3)
#   $(TARGET).sprx                the signed container, for consoles (`make sprx')
#   lib$(TARGET).a                stub library an application links to call the module
#
# Identity (name, version) comes from SYS_MODULE_INFO in source/module.c, exports
# from source/exports.S.  Static constructors run before module_start; newlib
# (malloc, stdio, errno) works, with a module heap set by SYS_MODULE_HEAP_SIZE.
# No thread-local storage (__thread).
#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------
ifeq ($(strip $(PSL1GHT)),)
$(error "Please set PSL1GHT in your environment. export PSL1GHT=<path>")
endif

include $(PSL1GHT)/ppu_rules

#---------------------------------------------------------------------------------
# TARGET is the name of the output
# BUILD is the directory where object files & intermediate files will be placed
# SOURCES is a list of directories containing source code
# INCLUDES is a list of directories containing extra header files
#---------------------------------------------------------------------------------
TARGET		:=	hellomod
BUILD		:=	build
SOURCES		:=	source
INCLUDES	:=

# Optional overrides of SYS_MODULE_INFO:
#MODULE_NAME	:=	mymodule
#MODULE_VERSION	:=	1.0
#MODULE_ATTRIBUTES	:=	0

#---------------------------------------------------------------------------------
# options for code generation
#---------------------------------------------------------------------------------
CFLAGS		=	-O2 -Wall -mcpu=cell $(MACHDEP) $(INCLUDE)
CXXFLAGS	=	$(CFLAGS)
ASFLAGS		=	$(MACHDEP) $(INCLUDE)

LDFLAGS		=	$(MACHDEP) -Wl,-Map,$(notdir $@).map

#---------------------------------------------------------------------------------
# any extra libraries the module uses (stub libraries of system modules work)
#---------------------------------------------------------------------------------
LIBS		:=	-llv2

LIBDIRS		:=

#---------------------------------------------------------------------------------
# no real need to edit anything past this point
#---------------------------------------------------------------------------------
ifneq ($(BUILD),$(notdir $(CURDIR)))
#---------------------------------------------------------------------------------

export OUTPUT	:=	$(CURDIR)/$(TARGET)
export VPATH	:=	$(foreach dir,$(SOURCES),$(CURDIR)/$(dir))
export DEPSDIR	:=	$(CURDIR)/$(BUILD)
export BUILDDIR	:=	$(CURDIR)/$(BUILD)

CFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
CPPFILES	:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))
sFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.s)))
SFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.S)))

ifeq ($(strip $(CPPFILES)),)
	export LD	:=	$(CC)
else
	export LD	:=	$(CXX)
endif

export OFILES	:=	$(CPPFILES:.cpp=.o) $(CFILES:.c=.o) $(sFILES:.s=.o) $(SFILES:.S=.o)

export INCLUDE	:=	$(foreach dir,$(INCLUDES), -I$(CURDIR)/$(dir)) \
					$(foreach dir,$(LIBDIRS),-I$(dir)/include) \
					$(LIBPSL1GHT_INC) \
					-I$(CURDIR)/$(BUILD)

export LIBPATHS	:=	$(foreach dir,$(LIBDIRS),-L$(dir)/lib) \
					$(LIBPSL1GHT_LIB)

.PHONY: $(BUILD) sprx clean

#---------------------------------------------------------------------------------
$(BUILD):
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

sprx: $(BUILD)
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile $(OUTPUT).sprx

#---------------------------------------------------------------------------------
clean:
	@echo clean ...
	@rm -fr $(BUILD) $(OUTPUT).prx $(OUTPUT).prx.elf $(OUTPUT).sprx \
		$(dir $(OUTPUT))lib$(TARGET).a

#---------------------------------------------------------------------------------
else

DEPENDS	:=	$(OFILES:.o=.d)

#---------------------------------------------------------------------------------
# main targets
#---------------------------------------------------------------------------------
STUBLIB	:=	$(dir $(OUTPUT))lib$(notdir $(OUTPUT)).a

# The sample builds the signed container too, so the program can load it on a console.
all: $(OUTPUT).prx $(OUTPUT).sprx $(STUBLIB)

$(OUTPUT).prx: $(OFILES)

$(STUBLIB): $(OUTPUT).prx
	$(prx_stub)

-include $(DEPENDS)

#---------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------
