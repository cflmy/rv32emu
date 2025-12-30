#include "os.h"

extern void trap_vector(void);

void trap_init()
{
	/*
	 * set the trap-vector base-address for machine-mode
	 */
	w_mtvec((reg_t)trap_vector);
}

reg_t trap_handler(reg_t epc, reg_t cause)
{
	reg_t return_pc = epc;
	reg_t cause_code = cause & MCAUSE_MASK_ECODE;
	//打印cause16进制完整值
	//cause是一个32位寄存器，为了输出，需要分开输出，先输出前面一半在输出后面一半
	// printf("cause = 0x%08lX 0x%08lX\n", cause >> 16, cause & 0xFFFF);
	//打印if，使用整数格式打印，方便判断
	//printf("cause & MCAUSE_MASK_INTERRUPT = %ld\n", cause & MCAUSE_MASK_INTERRUPT);
	if (cause & MCAUSE_MASK_INTERRUPT) {
		/* Asynchronous trap - interrupt */
		switch (cause_code) {
		case 3:
			uart_puts("software interruption!\n");
			break;
		case 7:
			uart_puts("timer interruption!\n");
			//return_pc += 4;
			break;
		case 11:
			uart_puts("external interruption!\n");
			break;
		default:
			printf("Unknown async exception! Code = %ld\n", cause_code);
			break;
		}
	} else {
		/* Synchronous trap - exception */
		uart_puts("timer interruption!\n");
		printf("Sync exceptions! Code = %ld\n", cause_code);
		// 允许程序继续执行，跳过引发异常的指令
		return_pc += 4;
	}

		// switch (cause_code) {
		// case 3:
		// 	uart_puts("software interruption!\n");
		// 	break;
		// case 7:
		// 	uart_puts("timer interruption!\n");
		// 	break;
		// case 11:
		// 	uart_puts("external interruption!\n");
		// 	break;
		// default:
		// 	printf("Unknown async exception! Code = %ld\n", cause_code);
		// 	break;
		// }

	return return_pc;
}

void trap_test()
{
	/*
	 * Synchronous exception code = 7
	 * Store/AMO access fault
	 */
	*(int *)0x00000000 = 100;

	/*
	 * Synchronous exception code = 5
	 * Load access fault
	 */
	//int a = *(int *)0x00000000;

	//uart_puts("Yeah! I'm return back from trap!\n");
}

