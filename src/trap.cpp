#include "trap.h"
#include <cstdio>

void check_pending_interrupts(RV32* cpu) {
    // 只有在全局中断使能(mstatus.MIE)的情况下才检查中断
    if (!(cpu->csrs.mstatus & MSTATUS_MIE)) {
        return;
    }

    // 检查mip中挂起的中断，并与mie中使能的中断进行比较
    uint32_t pending_interrupts = cpu->csrs.mip & cpu->csrs.mie;

    // 优先级从高到低检查
    if (pending_interrupts & MIP_MEIP) {
        trigger_trap(cpu, CAUSE_EXTERNAL_IRQ_M, 0);
    } else if (pending_interrupts & MIP_MTIP) {
        trigger_trap(cpu, CAUSE_TIMER_IRQ_M, 0);
    } else if (pending_interrupts & MIP_MSIP) {
        trigger_trap(cpu, CAUSE_SOFTWARE_IRQ_M, 0);
    }
}

void trigger_trap(RV32* cpu, uint32_t cause, uint32_t tval) {
    // 1. 保存当前PC到mepc
    cpu->csrs.mepc = cpu->pc;

    // 2. 设置mcause和mtval
    cpu->csrs.mcause = cause;
    cpu->csrs.mtval = tval;

    // 3. 更新mstatus
    //    - MPIE = MIE (保存中断使能状态)
    //    - MIE  = 0 (进入Trap后关闭全局中断)
    //    - MPP  = 11 (设置为Machine模式，确保返回时处于正确模式)
    cpu->csrs.mstatus = (cpu->csrs.mstatus & ~MSTATUS_MIE) | 
                        ((cpu->csrs.mstatus & MSTATUS_MIE) << 4) | // MPIE = MIE
                        (3 << 11); // MPP = 11 (Machine Mode)

    // 4. 设置PC为mtvec指向的地址
    //    mtvec的最低两位是模式位，这里我们只支持Direct模式(0)
    cpu->pc = cpu->csrs.mtvec & ~0x3;

    // printf("[TRAP] Triggered. Cause: 0x%08X, PC: 0x%08X -> mtvec: 0x%08X\n", cause, cpu->csrs.mepc, cpu->pc);
}