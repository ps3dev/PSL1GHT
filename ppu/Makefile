#---------------------------------------------------------------------------------
# Clear the implicit built in rules
#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------

all:
	@$(MAKE) -C crt --no-print-directory
	@$(MAKE) -C sprx --no-print-directory
	@$(MAKE) -C librt --no-print-directory
	@$(MAKE) -C librsx --no-print-directory
	@$(MAKE) -C libaudiomix --no-print-directory

# the libraries again, for a debugger; the startup code has no debug version
debug-libs:
	@$(MAKE) -C sprx DEBUG=1 --no-print-directory
	@$(MAKE) -C librt DEBUG=1 --no-print-directory
	@$(MAKE) -C librsx DEBUG=1 --no-print-directory
	@$(MAKE) -C libaudiomix DEBUG=1 --no-print-directory

install-headers:
	@[ -d $(PSL1GHT)/ppu ] || mkdir -p $(PSL1GHT)/ppu
	@cp -frv include $(PSL1GHT)/ppu
	@cp -fv ../common/librsxcgc/common/rsx_shader_program.h $(PSL1GHT)/ppu/include/rsx

install: install-headers
	@$(MAKE) -C crt install --no-print-directory
	@$(MAKE) -C sprx install --no-print-directory
	@$(MAKE) -C librt install --no-print-directory
	@$(MAKE) -C librsx install --no-print-directory
	@$(MAKE) -C libaudiomix install --no-print-directory

clean:
	@$(MAKE) -C crt clean --no-print-directory
	@$(MAKE) -C sprx clean --no-print-directory
	@$(MAKE) -C librt clean --no-print-directory
	@$(MAKE) -C librsx clean --no-print-directory
	@$(MAKE) -C libaudiomix clean --no-print-directory

.PHONY: all debug-libs clean install
