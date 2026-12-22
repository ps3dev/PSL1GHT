TARGETS := blitting cairo rsxtest rsxtest_cgc rsxtest_dl rsxtest_flip rsxtest_spu rsxtest_tile rsxtimestamp rsxtest_bump rsxtest_vpconst rsxtest_userbuf videoTest

.PHONY: all clean $(TARGETS)

all: $(TARGETS)

$(TARGETS):
	@$(MAKE) --no-print-directory -C $@

clean:
	@for TARGET in $(TARGETS); do $(MAKE) --no-print-directory -C $$TARGET clean || exit 1; done
