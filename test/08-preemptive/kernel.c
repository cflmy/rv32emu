#include "os.h"

/*
 * Following functions SHOULD be called ONLY ONE time here,
 * so just declared here ONCE and NOT included in file os.h.
 */
extern void uart_init(void);
extern void page_init(void);
extern void sched_init(void);
extern void schedule(void);
extern void os_main(void);
extern void trap_init(void);
extern void plic_init(void);
extern void timer_init(void);

void start_kernel(void)
{
	uart_init();
	uart_puts("Hello, RVOS!\n");

	uart_puts("Initializing page table...\n");
	page_init();

	uart_puts("Initializing trap handler...\n");
	trap_init();

	uart_puts("Initializing PLIC...\n");
	plic_init();

	uart_puts("Initializing timer...\n");
	timer_init();

	uart_puts("Initializing scheduler...\n");
	sched_init();

	uart_puts("Initializing OS main...\n");
	os_main();

	uart_puts("Initializing scheduler...\n");
	schedule();
	
	uart_puts("Would not go here!\n");
	while (1) {}; // stop here!
}

