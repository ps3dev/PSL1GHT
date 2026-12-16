TARGETS := marsbench marsjq spuchain spudma spumars spuparallel spurs sputest sputhread

.PHONY: all clean $(TARGETS)

all: $(TARGETS)

$(TARGETS):
	@$(MAKE) --no-print-directory -C $@

clean:
	@for TARGET in $(TARGETS); do $(MAKE) --no-print-directory -C $$TARGET clean || exit 1; done
