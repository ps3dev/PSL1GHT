#---------------------------------------------------------------------------------
# Clear the implicit built in rules
#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------

all:
	@$(MAKE) -C libsimdmath --no-print-directory
	@$(MAKE) -C vectormath --no-print-directory
	@$(MAKE) -C libspumars --no-print-directory
	@$(MAKE) -C libspumix --no-print-directory
	@$(MAKE) -C librsxcgc --no-print-directory

install:
	@$(MAKE) -C libsimdmath install --no-print-directory
	@$(MAKE) -C vectormath install --no-print-directory
	@$(MAKE) -C libspumars install --no-print-directory
	@$(MAKE) -C libspumix install --no-print-directory
	@$(MAKE) -C librsxcgc install --no-print-directory

clean:
	@$(MAKE) -C libsimdmath clean --no-print-directory
	@$(MAKE) -C vectormath clean --no-print-directory
	@$(MAKE) -C libspumars clean --no-print-directory
	@$(MAKE) -C libspumix clean --no-print-directory
	@$(MAKE) -C librsxcgc clean --no-print-directory

.PHONY: all clean install
