#---------------------------------------------------------------------------------
# Clear the implicit built in rules
#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------

all:
	@$(MAKE) -C libsimdmath --no-print-directory
	@$(MAKE) -C vectormath --no-print-directory
	@$(MAKE) -C libspumars --no-print-directory
	@$(MAKE) -C librsxcgc --no-print-directory

# the PPU libraries again, for a debugger
debug-libs:
	@$(MAKE) -C libsimdmath/ppu DEBUG=1 --no-print-directory
	@$(MAKE) -C libspumars/ppu DEBUG=1 --no-print-directory
	@$(MAKE) -C librsxcgc/ppu DEBUG=1 --no-print-directory

install:
	@$(MAKE) -C libsimdmath install --no-print-directory
	@$(MAKE) -C vectormath install --no-print-directory
	@$(MAKE) -C libspumars install --no-print-directory
	@$(MAKE) -C librsxcgc install --no-print-directory

clean:
	@$(MAKE) -C libsimdmath clean --no-print-directory
	@$(MAKE) -C vectormath clean --no-print-directory
	@$(MAKE) -C libspumars clean --no-print-directory
	@$(MAKE) -C librsxcgc clean --no-print-directory

.PHONY: all debug-libs clean install
