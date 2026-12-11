#---------------------------------------------------------------------------------
# Clear the implicit built in rules
#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------

UNAME	:=	$(shell uname -s)

ifeq ($(strip $(PS3DEV)),)
  ifeq ($(strip $(DEVKITPS3)),)
    export PS3DEV := /usr/local/ps3dev
  else
    export PS3DEV := $(DEVKITPS3)
  endif
endif

CFLAGS		:= $(DEBUGFLAGS) -O2 -Wall --std=gnu99
LDFLAGS		:= $(DEBUGFLAGS)

ifneq (,$(findstring MINGW,$(UNAME)))
	POSTFIX	:= .exe
	LDFLAGS += -s
endif

ifneq (,$(findstring CYGWIN,$(UNAME)))
	POSTFIX	:= .exe
	LDFLAGS += -s
endif

TARGET		:= prxgen$(POSTFIX)
CFILES		:= main.c util.c elf.c module.c reloc.c build.c check.c exports.c nid.c
HFILES		:= prxgen.h

CC			?= gcc

all: $(TARGET)

install: all
	@echo Installing $(TARGET)
	@[ -d $(PS3DEV)/bin ] || mkdir -p $(PS3DEV)/bin
	@install -m 755 $(TARGET) $(PS3DEV)/bin

# Builds the test fixtures with the PPU toolchain (tests/Makefile, needs PS3DEV),
# then runs prxgen on them and checks each expected outcome.
check: $(TARGET)
	@echo building test fixtures ...
	@$(MAKE) -s -C tests fixtures
	@sh tests/run.sh ./$(TARGET)

clean:
	@echo clean ...
	@rm -rf $(TARGET) tests/out

$(TARGET): $(CFILES) $(HFILES)
			@echo building ... $(notdir $@)
			@$(CC) $(CFLAGS) $(CFILES) -o $@ $(LDFLAGS)

.PHONY: all install check clean
