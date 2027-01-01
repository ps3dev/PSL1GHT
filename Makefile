#---------------------------------------------------------------------------------
# Clear the implicit built in rules
#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------

ifeq ($(strip $(PSL1GHT)),)
$(error "Please set PSL1GHT in your environment. export PSL1GHT=<path>")
endif

.PHONY: samples

# make builds the libraries twice, for release and for a debugger (libfoo_dbg.a), and make
# install installs both; make DEBUG_LIBS=0 leaves the debug libraries out
DEBUG_LIBS	?=	1

all:
	@$(MAKE) -C ppu --no-print-directory
	@$(MAKE) -C spu --no-print-directory
	@$(MAKE) -C common --no-print-directory
	@$(MAKE) -C tools --no-print-directory
ifneq ($(strip $(DEBUG_LIBS)),0)
	@$(MAKE) debug-libs --no-print-directory
endif

# after the rest: libaudiomix and libspumars embed SPU programs
debug-libs:
	@$(MAKE) -C ppu debug-libs --no-print-directory
	@$(MAKE) -C common debug-libs --no-print-directory

samples:
	@$(MAKE) -C samples --no-print-directory

doc:
	@rm -rf docs
	@doxygen doxygen.conf
	@touch docs/.nojekyll

install-ctrl:
	@[ -d $(PSL1GHT) ] || mkdir -p $(PSL1GHT)
	@cp -frv base_rules $(PSL1GHT)
	@cp -frv ppu_rules  $(PSL1GHT)
	@cp -frv spu_rules  $(PSL1GHT)
	@cp -frv data_rules $(PSL1GHT)

install-socat:
	@$(MAKE) -C tools install-socat --no-print-directory

install: all
	@$(MAKE) -C ppu install --no-print-directory
	@$(MAKE) -C spu install --no-print-directory
	@$(MAKE) -C common install --no-print-directory
	@$(MAKE) -C tools install --no-print-directory

clean:
	@$(MAKE) -C ppu clean --no-print-directory
	@$(MAKE) -C spu clean --no-print-directory
	@$(MAKE) -C common clean --no-print-directory
	@$(MAKE) -C tools clean --no-print-directory

.PHONY: all debug-libs clean install doc
