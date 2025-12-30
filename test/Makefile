SECTIONS = \
	01-helloRVOS \
	02-memanagement \
	03-contextswitch \
	04-multitask \
	05-traps \
	06-interrupts \
	07-hwtimer \
	08-preemptive \
	09-lock \
	10-swtimer \
	11-syscall \

.DEFAULT_GOAL := all
all :
	@echo "begin compile ALL exercises for assembly samples ...................."
	for dir in $(SECTIONS); do $(MAKE) -C $$dir || exit "$$?"; done
	@echo "compile ALL exercises finished successfully! ......"

run: all
	@echo "Running ALL exercises with rv32emu ...................."
	for dir in $(SECTIONS); do \
		@echo "Running $$dir..."; \
		$(MAKE) -C $$dir run || exit "$$?"; \
		sleep 1; \
	done
	@echo "All exercises ran successfully! ......"

run-one:
	@if [ -z "$(SECTION)" ]; then \
		echo "Usage: make run-one SECTION=xxx (e.g., make run-one SECTION=00-bootstrap)"; \
		exit 1; \
	fi
	@if echo "$(SECTIONS)" | grep -q "\b$(SECTION)\b"; then \
		$(MAKE) -C $(SECTION) run; \
	else \
		echo "Error: Invalid section $(SECTION)"; \
		exit 1; \
	fi

.PHONY : clean
clean:
	for dir in $(SECTIONS); do $(MAKE) -C $$dir clean || exit "$$?"; done
