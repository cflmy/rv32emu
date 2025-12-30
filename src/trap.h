#ifndef TRAP_H
#define TRAP_H

#include "rv32.h"

// 定义Trap原因 (mcause寄存器的值)
// 同步异常 (Interrupt bit = 0)
#define CAUSE_MISALIGNED_FETCH    0
#define CAUSE_FETCH_ACCESS        1
#define CAUSE_ILLEGAL_INSTRUCTION 2
#define CAUSE_BREAKPOINT          3
#define CAUSE_MISALIGNED_LOAD     4
#define CAUSE_LOAD_ACCESS         5
#define CAUSE_MISALIGNED_STORE    6
#define CAUSE_STORE_ACCESS        7
#define CAUSE_ECALL_U_MODE        8
#define CAUSE_ECALL_S_MODE        9
#define CAUSE_ECALL_M_MODE        11

// 异步中断 (Interrupt bit = 1)
#define CAUSE_SOFTWARE_IRQ_M      (1 << 31 | 3)
#define CAUSE_TIMER_IRQ_M         (1 << 31 | 7)
#define CAUSE_EXTERNAL_IRQ_M      (1 << 31 | 11)

/**
 * @brief 检查并处理挂起的中断
 * @param cpu CPU结构体指针
 */
void check_pending_interrupts(RV32* cpu);

/**
 * @brief 触发一个Trap
 * @param cpu CPU结构体指针
 * @param cause Trap的原因 (mcause寄存器的值)
 * @param tval 与Trap相关的附加信息 (mtval寄存器的值)
 */
void trigger_trap(RV32* cpu, uint32_t cause, uint32_t tval);

#endif // TRAP_H