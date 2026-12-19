#---------------------------------------------------------------------------------
# libvsh: import stubs for libraries the XMB (VSH) has loaded, for VSH plugins.
#
# One import record per VSH library, all in libvsh.a; a plugin pulls in only
# the libraries it calls.  Each library is a directory with:
#   <lib>.nids   the functions, one per line (format: `prxgen nids', see
#                tools/prxgen/nid.c): a name whose NID is computed from it, or
#                `name 0xNID' with a comment citing where an explicit NID
#                comes from (exports whose real names are unknown)
#   exports.h    generated from <lib>.nids by `make regen' (needs prxgen);
#                committed, since prxgen is built after the libraries
#   config.h     the library name and import-record header
#   *.c          optional wrappers (for example stdc/callbacks.c, which passes
#                callbacks in the XMB's 32-bit descriptor form)
#---------------------------------------------------------------------------------
.SUFFIXES:

ifeq ($(strip $(PSL1GHT)),)
$(error "Please set PSL1GHT in your environment. export PSL1GHT=<path>")
endif

include	$(PSL1GHT)/ppu_rules

VSHLIBS		:=	stdc allocator paf vshmain vshtask vshcommon
BUILD		:=	build
COMMON		:=	$(CURDIR)/../common
INC			:=	-I$(CURDIR)/../../include $(LIBPSL1GHT_INC)
PRXGEN		?=	prxgen

ASFLAGS		:=	$(MACHDEP) -mregnames -mcpu=cell -D__ASSEMBLY__ -Wa,-mcell $(INC)

WRAPPERS	:=	$(foreach l,$(VSHLIBS),$(patsubst %.c,$(BUILD)/$(l)-%.o,$(notdir $(wildcard $(l)/*.c))))
CFLAGS		:=	-O2 -Wall -mcpu=cell $(MACHDEP) $(INC)

all: $(BUILD)/libvsh.a

$(BUILD)/libvsh.a: $(foreach l,$(VSHLIBS),$(BUILD)/$(l).o) $(WRAPPERS)
	@echo $(notdir $@)
	@rm -f $@
	@$(AR) rcs $@ $^

# One relocatable object per library: the stubs (exports.S) and the import
# record (libexport.c, built 32-bit and without optimisation, like the other
# stub libraries).
$(BUILD)/%.o: %/exports.h %/config.h $(COMMON)/exports.S $(COMMON)/libexport.c
	@echo $*
	@mkdir -p $(BUILD)
	@$(CC) $(ASFLAGS) -iquote $(CURDIR)/$* -c $(COMMON)/exports.S -o $(BUILD)/$*-exports.o
	@$(CC) -iquote $(CURDIR)/$* $(INC) -S -m32 $(COMMON)/libexport.c -o $(BUILD)/$*-libexport.s
	@$(CC) -c $(BUILD)/$*-libexport.s -o $(BUILD)/$*-libexport.o
	@$(PREFIX)ld -r $(BUILD)/$*-exports.o $(BUILD)/$*-libexport.o -o $@

# Wrappers: <lib>/<name>.c -> build/<lib>-<name>.o
$(BUILD)/stdc-%.o: stdc/%.c
	@echo stdc/$*.c
	@mkdir -p $(BUILD)
	@$(CC) $(CFLAGS) -c $< -o $@

install: all
	@[ -d $(PSL1GHT)/ppu/lib ] || mkdir -p $(PSL1GHT)/ppu/lib
	@cp -fv $(BUILD)/libvsh.a $(PSL1GHT)/ppu/lib

# Regenerate exports.h from the .nids lists.
regen:
	@for l in $(VSHLIBS); do $(PRXGEN) nids $$l/$$l.nids -o $$l/exports.h || exit 1; done

# Fails if a committed exports.h differs from its .nids list.
check:
	@for l in $(VSHLIBS); do \
		$(PRXGEN) nids $$l/$$l.nids | cmp -s - $$l/exports.h || \
			{ echo "libvsh: $$l/exports.h is out of date; run make -C ppu/sprx/libvsh regen"; exit 1; }; \
	done; echo "libvsh: exports.h up to date"

clean:
	@echo clean ...
	@rm -rf $(BUILD)

.PHONY: all install regen check clean
