#---------------------------------------------------------------------------------
# MARS benchmarks: each folder is a sample of its own, see README.md
#---------------------------------------------------------------------------------
TARGETS := schedule yield event_flag host_queue semaphore host_wait

.PHONY: all clean $(TARGETS)

all: $(TARGETS)

$(TARGETS):
	@$(MAKE) --no-print-directory -C $@

clean:
	@for TARGET in $(TARGETS); do $(MAKE) --no-print-directory -C $$TARGET clean || exit 1; done
