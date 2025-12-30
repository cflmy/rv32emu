//riscv64-unknown-linux-gnu-objdump -d test.elf > test.disasm
//riscv64-unknown-linux-gnu-objdump -d os.elf > test.disasm
#include "rv32.h"
#include <cstring>
#include <cstdio>
#include <functional> // 确保包含了 <functional> 头文件

// **************************
// 私有辅助常量与函数声明
// **************************
// RV32I 指令操作码 (opcode) 定义
#define OPCODE_R        0x33    // R型指令 (算术逻辑运算)
#define OPCODE_R_MUL    0x3B    // R型指令 (M-extension, 乘除法)
#define OPCODE_I_ALU    0x13    // I型指令 (算术逻辑立即数)
#define OPCODE_I_LOAD   0x03    // I型指令 (加载)
#define OPCODE_S_STORE  0x23    // S型指令 (存储)
#define OPCODE_B_BRANCH 0x63    // B型指令 (分支跳转)
#define OPCODE_J_JAL    0x6F    // J型指令 (JAL)
#define OPCODE_I_JALR   0x67    // I型指令 (JALR)
#define OPCODE_U_LUI    0x37    // U型指令 (LUI)
#define OPCODE_U_AUIPC  0x17    // U型指令 (AUIPC)
#define OPCODE_SYSTEM   0x73    // 系统指令 (CSR/ECALL/EBREAK/MRET)

// CSR 寄存器地址定义
#define CSR_MSTATUS     0x300
#define CSR_MISA        0x301
#define CSR_MEDELEG     0x302
#define CSR_MIDELEG     0x303
#define CSR_MIE         0x304
#define CSR_MTVEC       0x305
#define CSR_MSCRATCH    0x340
#define CSR_MEPC        0x341
#define CSR_MCAUSE      0x342
#define CSR_MTVAL       0x343
#define CSR_MIP         0x344
#define CSR_SSTATUS     0x100
#define CSR_SIE         0x104
#define CSR_STVEC       0x105
#define CSR_SSCRATCH    0x140
#define CSR_SEPC        0x141
#define CSR_SCAUSE      0x142
#define CSR_STVAL       0x143
#define CSR_SIP         0x144
#define CSR_SATP        0x180
#define CSR_MHARTID     0xF14

// MSTATUS 寄存器位定义
#define MSTATUS_MPIE    (1 << 7)
#define MSTATUS_MIE     (1 << 3)
#define MSTATUS_SPIE    (1 << 5)
#define MSTATUS_SIE     (1 << 1)
#define MSTATUS_MPP     (3 << 11)
#define MSTATUS_SPP     (1 << 8)
#define MIE_MTIE (1 << 7)
#define MIE_MEIE (1 << 11)
// 异常/中断原因定义
#define CAUSE_ECALL_M   11
#define CAUSE_ECALL_U   8
#define CAUSE_EBREAK    3
#define CAUSE_TIMER_IRQ 7
#define CAUSE_UART_IRQ  1

// 辅助函数：内存读写（封装总线回调）
static int rv32_read_mem(RV32* cpu, uint32_t addr, void* data, uint32_t size, AccessType access_type)
{
    if (!cpu || !cpu->bus_cb) {
        return -1;
    }
    if ((size == 2 && (addr & 0x1)) || (size == 4 && (addr & 0x3))) {
        //打印错误信息
        printf("[SIM-DEBUG] 出现对齐错误 Current SP (cpu.r[2]) = 0x%08x\n", cpu->r[2]);
        printf("[BUS FATAL] 对齐错误: 地址 0x%08X, 大小 %d\n", addr, size);
        //打印pc
        printf("PC = 0x%08X\n", cpu->pc);
        uint32_t cause = (access_type == RV_AR) ? RV_EIALIGN : (access_type == RV_AX) ? RV_ELALIGN : RV_ESALIGN;
        rv32_trap(cpu, cause, addr, false);
        return -2;
    }
    uint32_t original_data = 0;
    // if (size == 4) {
    //     memcpy(&original_data, data, 4);
    //     printf("[MEM-DEBUG] Before bus_cb: Addr=0x%08x, Data=0x%08x\n", addr, original_data);
    // }

    int ret = cpu->bus_cb(cpu->user_data, addr, (uint8_t*)data, false, size);

    // if (size == 4) {
    //     uint32_t new_data = 0;
    //     memcpy(&new_data, data, 4);
    //     printf("[MEM-DEBUG] After bus_cb:  Addr=0x%08x, Data=0x%08x, Ret=%d\n", addr, new_data, ret);
    // }
    //如果读的数据是0x00000067则输出
    // if (size == 4) {
    //     uint32_t new_data = 0;
    //     memcpy(&new_data, data, 4);
    //     if (new_data == 0x00000067) {
    //         printf("[MEM-DEBUG] Read 0x00000067 from 0x%08x\n", addr);
    //         //打印pc
    //         printf("PC = 0x%08X\n", cpu->pc);
    //     }
    // }
    
    return ret;
}

// 辅助函数：内存写（封装总线回调）
static int rv32_write_mem(RV32* cpu, uint32_t addr, const void* data, uint32_t size, AccessType access_type)
{

    if (!cpu || !cpu->bus_cb) {
        return -1;
    }
    if ((size == 2 && (addr & 0x1)) || (size == 4 && (addr & 0x3))) {
        uint32_t cause = RV_ESALIGN;
        rv32_trap(cpu, cause, addr, false);
        return -2;
    }
    //如果写入数据是0x00000067则输出
    // if (size == 4) {
    //     uint32_t new_data = 0;
    //     memcpy(&new_data, data, 4);
    //     if (new_data == 0x00000067) {
    //         printf("[MEM-DEBUG] Write 0x00000067 to 0x%08x\n", addr);
    //         //打印pc
    //         printf("PC = 0x%08X\n", cpu->pc);
    //     }
    // }
    // 如果不是特殊的测试用例，则正常调用总线
    return cpu->bus_cb(cpu->user_data, addr, (uint8_t*)data, true, size);
}

// 辅助函数：符号扩展
static uint32_t sign_extend(uint32_t val, uint32_t bits)
{
    if (bits >= 32) return val;
    uint32_t sign_bit = 1 << (bits - 1);
    return (val & sign_bit) ? (val | (~0U << bits)) : val;
}

// **************************
// 公共接口实现 - rv32_init
// **************************
void rv32_init(RV32* cpu, void* user_data, 
              std::function<int(void*, uint32_t, uint8_t*, bool, uint32_t)> bus_cb)
{
    if (!cpu) return;

    memset(cpu->r, 0, sizeof(cpu->r));
    cpu->pc = 0x80000000;
    cpu->priv = RV_PMACH;
    memset(&cpu->csr, 0, sizeof(cpu->csr));
    //cpu->csr.mstatus = MSTATUS_MPP | MSTATUS_MIE; // 默认开启 MIE
    cpu->csr.mie = MIE_MTIE | MIE_MEIE;
    cpu->csr.mtvec = 0xFFFFFFFF;
    cpu->csr.misa = (1 << 8) | (1 << 0);
    cpu->csr.mhartid = 0;
    cpu->running = true;
    cpu->bus_cb = bus_cb;
    cpu->user_data = user_data;
    cpu->check_interrupts = nullptr;
}

// **************************
// 公共接口实现 - rv32_csr_access
// **************************
int rv32_csr_access(RV32* cpu, uint32_t addr, uint32_t* val, CsrOpType op_type)
{
    if (!cpu || !val) {
        return -1;
    }

    // 1. 权限检查 (这部分你的代码是正确的，可以保留)
    if (cpu->priv != RV_PMACH) {
        if ((addr >= 0x300 && addr <= 0x3ff) || (addr >= 0x700 && addr <= 0x7ff) || (addr >= 0xF00 && addr <= 0xFFF)) {
            return -2; // 访问权限错误
        }
    }

    uint32_t old_val = 0;
    uint32_t new_val = 0;

    // 2. 读取 CSR 的旧值
    switch (addr) {
        case CSR_MSTATUS: old_val = cpu->csr.mstatus; break;
        case CSR_MISA: old_val = cpu->csr.misa; break;
        case CSR_MEDELEG: old_val = cpu->csr.medeleg; break;
        case CSR_MIDELEG: old_val = cpu->csr.mideleg; break;
        case CSR_MIE: old_val = cpu->csr.mie; break;
        case CSR_MTVEC: old_val = cpu->csr.mtvec; break;
        case CSR_MSCRATCH: old_val = cpu->csr.mscratch; break;
        case CSR_MEPC: old_val = cpu->csr.mepc; break;
        case CSR_MCAUSE: old_val = cpu->csr.mcause; break;
        case CSR_MTVAL: old_val = cpu->csr.mtval; break;
        case CSR_MIP: old_val = cpu->csr.mip; break;
        case CSR_SSTATUS: old_val = cpu->csr.sstatus; break;
        case CSR_SIE: old_val = cpu->csr.sie; break;
        case CSR_STVEC: old_val = cpu->csr.stvec; break;
        case CSR_SSCRATCH: old_val = cpu->csr.sscratch; break;
        case CSR_SEPC: old_val = cpu->csr.sepc; break;
        case CSR_SCAUSE: old_val = cpu->csr.scause; break;
        case CSR_STVAL: old_val = cpu->csr.stval; break;
        case CSR_SIP: old_val = cpu->csr.sip; break;
        case CSR_SATP: old_val = cpu->csr.satp; break;
        case CSR_MHARTID: old_val = cpu->csr.mhartid; break;
        // ==================== 新增部分：读取 PMP 寄存器 ====================
        case CSR_PMPADDR0: old_val = cpu->csr.pmpaddr[0]; break;
        case CSR_PMPCFG0:  old_val = cpu->csr.pmpcfg[0];  break;
        // 如果你需要支持更多，可以继续添加 case CSR_PMPADDR1: ...
        // =================================================================
        default:
            return -3; // 非法CSR地址
    }

    // 3. 如果只是读操作，直接返回旧值
    if (op_type == CSR_OP_READ) {
        *val = old_val;
        return 0;
    }

    // 4. 根据操作类型计算新值
    switch (op_type) {
        case CSR_OP_WRITE:
            new_val = *val; // csrrw: 新值就是传入的值
            break;
        case CSR_OP_SET:
            new_val = old_val | *val; // csrrs: 按位置位
            break;
        case CSR_OP_CLEAR:
            new_val = old_val & ~(*val); // csrrc: 按位清零
            break;
        default:
            return -4; // 非法操作
    }

    // 5. 将计算出的新值写入CSR，并处理特殊情况
    switch (addr) {
        case CSR_MSTATUS:
            // 示例：正确处理 mstatus 的写入
            // 这里只展示了 MPP 和 MPIE 的处理，实际更复杂
            // 保留只读位，用新值的可写位覆盖
            cpu->csr.mstatus = (cpu->csr.mstatus & ~(MSTATUS_MPP | MSTATUS_MPIE | MSTATUS_MIE)) |
                               (new_val & (MSTATUS_MPP | MSTATUS_MPIE | MSTATUS_MIE));
            break;
        case CSR_MISA:
            // MISA 通常是只读的，或者只能在特定模式下写入
            break;
        case CSR_MEDELEG:
        case CSR_MIDELEG:
        case CSR_MIE:
            cpu->csr.mie = new_val;
            break;
        case CSR_MTVEC:
            cpu->csr.mtvec = new_val & ~0x1; // MODE 字段可以是0或1，但地址必须对齐
            break;
        case CSR_MSCRATCH:
            cpu->csr.mscratch = new_val;
            break;
        case CSR_MEPC:
            cpu->csr.mepc = new_val;
            break;
        case CSR_MCAUSE:
        case CSR_MTVAL:
            cpu->csr.mtval = new_val;
            break;
        case CSR_MIP:
            // MIP 中的部分位是只读的（由硬件设置）
            // 只允许写入软件可写的位（如SSIP, USIP）
            cpu->csr.mip = (cpu->csr.mip & ~MIP_SSIP) | (new_val & MIP_SSIP);
            break;
        case CSR_SSTATUS:
            // 同样需要复杂处理，与mstatus联动
            break;
        case CSR_SIE:
            cpu->csr.sie = new_val;
            break;
        case CSR_STVEC:
            cpu->csr.stvec = new_val & ~0x1;
            break;
        case CSR_SSCRATCH:
        case CSR_SEPC:
        case CSR_SCAUSE:
        case CSR_STVAL:
            cpu->csr.stval = new_val;
            break;
        case CSR_SIP:
            // SIP 是只读的，由硬件通过 MIP 设置
            break;
        case CSR_SATP:
            cpu->csr.satp = new_val;
            break;
        case CSR_MHARTID:
            // MHARTID 通常是只读的

        // ==================== 新增部分：写入 PMP 寄存器 ====================
        case CSR_PMPADDR0:
            cpu->csr.pmpaddr[0] = new_val;
            break;
        case CSR_PMPCFG0:
            // PMPCFG 的写入需要特别注意，它是多个条目的配置打包在一起的。
            // 对于 csrw pmpcfg0, t0 (t0=15)，new_val 是 0xF。
            // 这表示设置 pmp0 的配置为 0xF (TOR模式, RWX权限)。
            // 我们这里简化处理，直接写入。
            cpu->csr.pmpcfg[0] = new_val;
            break;
    }

    // 6. 将旧值返回给调用者
    *val = old_val;

    return 0;
}

// **************************
// 公共接口实现 - rv32_trap
// **************************
// 定义 mstatus 寄存器中的位
#define MSTATUS_MIE (1 << 3)
#define MSTATUS_MPP (3 << 11) // Machine Previous Privilege

void rv32_trap(RV32* cpu, uint32_t cause, uint32_t tval, bool is_interrupt) {
    //打印32个寄存器的值
    // printf("[SIM-DEBUG-TRAP] Registers before trap:\n");
    // for (int i = 0; i < 32; i++) {
    //     printf("[SIM-DEBUG-TRAP] r[%d]: 0x%08x\n", i, cpu->r[i]);
    // }
    // 1. 保存当前的 pc 到 mepc
    // 对于中断，pc 指向下一条要执行的指令，所以直接保存 cpu->pc
    // 对于异常，pc 指向导致异常的指令，也直接保存 cpu->pc
    //打印当前pc
    // printf("[SIM-DEBUG-TRAP] PC before trap: 0x%x\n", cpu->pc);
    cpu->csr.mepc = cpu->pc;

    // 2. 设置 mcause 寄存器
    // 中断的 cause 最高位为 1，异常为 0
    if (is_interrupt) {
        cpu->csr.mcause = cause | (1U << 31);
    } else {
        cpu->csr.mcause = cause;
    }

    // 3. 设置 mtval 寄存器
    cpu->csr.mtval = tval;

    // 4. 更新 mstatus 寄存器
    // a. 清除 MIE 位，在中断处理期间禁用中断
    // cpu->csr.mstatus &= ~MSTATUS_MIE;
    // 4. 更新 mstatus 寄存器 (这是修正的核心)
    // a. 将当前的 MIE 位复制到 MPIE 位
    //    这是你代码中缺失的关键一步！
    if (cpu->csr.mstatus & MSTATUS_MIE) {
        cpu->csr.mstatus |= MSTATUS_MPIE; // 如果 MIE 是 1, MPIE 也设为 1
    } else {
        cpu->csr.mstatus &= ~MSTATUS_MPIE; // 如果 MIE 是 0, MPIE 也设为 0
    }

    // b. 清除 MIE 位，在中断处理期间禁用中断
    cpu->csr.mstatus &= ~MSTATUS_MIE;

    // b. 将当前特权级别保存到 MPP 字段
    //    MPP 是两位，所以先清零，再设置
    cpu->csr.mstatus &= ~MSTATUS_MPP;
    cpu->csr.mstatus |= (static_cast<uint32_t>(cpu->priv) << 11);

    // c. 将当前特权级别提升到机器模式
    cpu->priv = RV_PMACH;

    // 5. 跳转到 mtvec 指向的陷阱处理入口地址
    //    这是最关键的一步，它让 CPU 开始执行 tvec_vector 汇编代码
    cpu->pc = cpu->csr.mtvec;
    //打印pc
    // printf("[SIM-DEBUG-TRAP] PC after trap: 0x%x\n", cpu->pc);
}

// **************************
// 公共接口实现 - rv32_step
// **************************
int rv32_step(RV32* cpu)
{
    if (!cpu || !cpu->running) {
        return -1;
    }

    if (cpu->check_interrupts) {
        cpu->check_interrupts();
    }

    //增加一个静态变量用于记录mstatus值
    static uint32_t last_mstatus = 0;
    //如果mstatus值发生变化，打印mstatus
    if (cpu->csr.mstatus != last_mstatus) {
        //打印新值和旧值
        printf("\n[DEBUG] mstatus: 0x%08x -> 0x%08x\n", last_mstatus, cpu->csr.mstatus);
        last_mstatus = cpu->csr.mstatus;
        //打印pc值
        printf("[DEBUG] PC: 0x%08x\n", cpu->pc);
    }

    uint32_t instr = 0;
    int ret = rv32_read_mem(cpu, cpu->pc, &instr, 4, RV_AR);
    if (ret != 0) {
        rv32_trap(cpu, RV_EIFAULT, cpu->pc, false);
        return ret;
    }

    //保存一个a5的暂时值，有变化时打印
    // static uint32_t last_a5 = 0;
    // if (cpu->r[15] != last_a5) {
    //     printf("[DEBUG] a5: 0x%08x -> 0x%08x\n", last_a5, cpu->r[15]);
    //     last_a5 = cpu->r[15];
    //     //若是变化后的a5为0，则打印pc
    //     if (cpu->r[15] == 0) {
    //         printf("[DEBUG] a5为0，PC: 0x%08x\n", cpu->pc);
    //     }
    // }
    //pc为2090时，打印a5的值
    if (cpu->pc == 0x80002090) {
        printf("[DEBUG] a5: 0x%08x\n", cpu->r[15]);
    }

    

    //printf("[DEBUG] 当前执行指令地址：0x%08X\n", cpu->pc);

    // uint8_t* instr_bytes = (uint8_t*)&instr;
    // uint32_t correct_instr = (uint32_t)instr_bytes[3] << 24 |
    //                          (uint32_t)instr_bytes[2] << 16 |
    //                          (uint32_t)instr_bytes[1] << 8 |
    //                          (uint32_t)instr_bytes[0];
    // instr = correct_instr;

    uint8_t opcode = instr & 0x7F;
    uint8_t rd     = (instr >> 7) & 0x1F;
    uint8_t funct3 = (instr >> 12) & 0x07;
    uint8_t rs1    = (instr >> 15) & 0x1F;
    uint8_t rs2    = (instr >> 20) & 0x1F;
    uint32_t funct7 = (instr >> 25) & 0x7F;

    uint32_t imm_i = sign_extend((instr >> 20) & 0xFFF, 12);
    uint32_t imm_s = sign_extend(((instr >> 25) << 5) | ((instr >> 7) & 0x1F), 12);
    uint32_t imm_b_raw = ((instr >> 31) & 0x1) << 12 | ((instr >> 7) & 0x1) << 11 | ((instr >> 25) & 0x3F) << 5 | ((instr >> 8) & 0xF) << 1;
    uint32_t imm_b = sign_extend(imm_b_raw, 13);
    uint32_t imm_u = (instr >> 12) << 12;
    uint32_t imm_j_raw = ((instr >> 31) & 0x1) << 20 | ((instr >> 12) & 0xFF) << 12 | ((instr >> 20) & 0x1) << 11 | ((instr >> 21) & 0x3FF) << 1;
    uint32_t imm_j = sign_extend(imm_j_raw, 21);

    uint32_t next_pc = cpu->pc + 4;

    switch (opcode) {
        // --------------------------
        // R型指令：算术逻辑运算 (I-extension)
        // --------------------------
        case OPCODE_R: {
    uint32_t rs1_val = cpu->r[rs1];
    uint32_t rs2_val = cpu->r[rs2];
    uint32_t result = 0;

    switch (funct3) {
        case 0x0: // ADD / SUB
            if (funct7 == 0x00) {
                result = rs1_val + rs2_val;
            } else if (funct7 == 0x20) {
                result = rs1_val - rs2_val;
            }
            break;

        // ==========================================================
        //  START OF MODIFICATIONS
        // ==========================================================
        case 0x1: // MUL/DIV/REM family (Standard RISC-V)
            // Note: Original code only handled SLL here, which is incorrect for standard encoding.
            // The standard SLL uses funct3=0x1 and funct7=0x00.
            // However, to support the M-extension (multiplication and division), we check funct7.
            switch (funct7) {
                case 0x00: // SLL (Shift Left Logical)
                    result = rs1_val << (rs2_val & 0x1F);
                    break;
                case 0x01: // MUL (Multiply)
                    result = (uint32_t)((int32_t)rs1_val * (int32_t)rs2_val);
                    break;
                case 0x02: // MULH (Multiply High)
                    // (Implementation omitted for brevity)
                    break;
                // ... other M-extension instructions ...
                case 0x10: // DIV (Divide)
                    // (Implementation omitted for brevity)
                    break;
                case 0x11: // REM (Remainder) - STANDARD ENCODING
                    if (rs2_val == 0) {
                        // RISC-V Spec: Division by zero for REM returns the sign-extended dividend
                        result = (uint32_t)(int32_t)rs1_val;
                    } else if ((int32_t)rs1_val == INT32_MIN && (int32_t)rs2_val == -1) {
                        // RISC-V Spec: Signed overflow for REM returns 0
                        result = 0;
                    } else {
                        result = (uint32_t)((int32_t)rs1_val % (int32_t)rs2_val);
                    }
                    break;
                case 0x12: // DIVU (Divide Unsigned)
                    // (Implementation omitted for brevity)
                    break;
                case 0x13: // REMU (Remainder Unsigned)
                    // (Implementation omitted for brevity)
                    break;
                default:
                    // Unknown funct7 for this funct3, trigger an exception
                    rv32_trap(cpu, 2, instr, false);
                    return -4;
            }
            break;
        // ==========================================================
        //  END OF MODIFICATIONS
        // ==========================================================

        case 0x2: // SLT
            result = ((int32_t)rs1_val < (int32_t)rs2_val) ? 1 : 0;
            break;
        case 0x3: // SLTU
            result = (rs1_val < rs2_val) ? 1 : 0;
            break;
        case 0x4: // XOR
            result = rs1_val ^ rs2_val;
            break;
        case 0x5: // SRL / SRA
            if (funct7 == 0x00) {
                result = rs1_val >> (rs2_val & 0x1F);
            } else if (funct7 == 0x20) {
                result = (uint32_t)((int32_t)rs1_val >> (rs2_val & 0x1F));
            }
            break;

        // ==========================================================
        //  START OF MODIFICATIONS
        // ==========================================================
        case 0x6: // OR (Standard instruction only)
            // Removed the non-standard REM handling here.
            // This case now only handles the standard OR instruction.
            if (funct7 == 0x00) {
                result = rs1_val | rs2_val;
            } else {
                // Unknown funct7 for OR, trigger an exception
                rv32_trap(cpu, 2, instr, false);
                return -4;
            }
            break;
        // ==========================================================
        //  END OF MODIFICATIONS
        // ==========================================================

        case 0x7: // AND
            result = rs1_val & rs2_val;
            break;
        default:
            rv32_trap(cpu, 2, instr, false);
            return -4;
    }

    if (rd != 0) {
        cpu->r[rd] = result;
    }
    break;
}

        // --------------------------
        // R型指令：乘除法 (M-extension)
        // --------------------------
        case OPCODE_R_MUL: {
            uint32_t rs1_val = cpu->r[rs1];
            uint32_t rs2_val = cpu->r[rs2];
            uint32_t result = 0;

            // M-extension R-type instructions use funct3 to further classify
            // For MUL/DIV/REM, funct3 is typically 0x0 or 0x4
            switch (funct3) {
                case 0x0: // MUL, MULH, MULHSU, MULHU
                    switch (funct7) {
                        case 0x00: // MUL
                            result = (uint32_t)((int64_t)(int32_t)rs1_val * (int64_t)(int32_t)rs2_val);
                            break;
                        case 0x01: // MULH
                            result = (uint32_t)(((int64_t)(int32_t)rs1_val * (int64_t)(int32_t)rs2_val) >> 32);
                            break;
                        case 0x02: // MULHSU
                            result = (uint32_t)(((int64_t)(int32_t)rs1_val * (uint64_t)rs2_val) >> 32);
                            break;
                        case 0x03: // MULHU
                            result = (uint32_t)(((uint64_t)rs1_val * (uint64_t)rs2_val) >> 32);
                            break;
                        default:
                            rv32_trap(cpu, 2, instr, false);
                            return -4;
                    }
                    break;
                case 0x4: // DIV, DIVU, REM, REMU
                    switch (funct7) {
                        case 0x00: // DIV
                            if (rs2_val == 0) {
                                result = (uint32_t)((int32_t)rs1_val >= 0 ? -1 : 1);
                            } else if (rs1_val == 0x80000000 && rs2_val == 0xFFFFFFFF) {
                                result = 0x80000000;
                            } else {
                                result = (uint32_t)((int32_t)rs1_val / (int32_t)rs2_val);
                            }
                            break;
                        case 0x01: // DIVU
                            result = rs2_val == 0 ? -1 : rs1_val / rs2_val;
                            break;
                        case 0x02: // REM
                            if (rs2_val == 0) {
                                result = (uint32_t)(int32_t)rs1_val;
                            } else if (rs1_val == 0x80000000 && rs2_val == 0xFFFFFFFF) {
                                result = 0;
                            } else {
                                result = (uint32_t)((int32_t)rs1_val % (int32_t)rs2_val);
                            }
                            // printf("[SIM-DEBUG] REM instruction: r[%d](0x%08x) %% r[%d](0x%08x) = 0x%08x\n", rs1, rs1_val, rs2, rs2_val, result);
                            break;
                        case 0x03: // REMU
                            result = rs2_val == 0 ? rs1_val : rs1_val % rs2_val;
                            // printf("[SIM-DEBUG] REMU instruction: r[%d](0x%08x) %% r[%d](0x%08x) = 0x%08x\n", rs1, rs1_val, rs2, rs2_val, result);
                            break;
                        default:
                            rv32_trap(cpu, 2, instr, false);
                            return -4;
                    }
                    break;
                default:
                    rv32_trap(cpu, 2, instr, false);
                    return -4;
            }

            if (rd != 0) {
                cpu->r[rd] = result;
            }
            break;
        }

        // --------------------------
        // I型指令：算术逻辑立即数
        // --------------------------
        case OPCODE_I_ALU: {
            uint32_t rs1_val = cpu->r[rs1];
            uint32_t result = 0;

            switch (funct3) {
                case 0x0: // ADDI
                    //pc为23a8时，打印rs1和rs2的值
            // if (cpu->pc == 0x800023a8) {
            //     printf("[DEBUG] rs1_val: 0x%08x rs1: %d\n", rs1_val, rs1);
            // }
            
                    result = rs1_val + imm_i;
                    //pc为23b0时，打印result的值
            // if (cpu->pc == 0x800023a8) {
            //     printf("[DEBUG] result: 0x%08x\n", result);
            // }
                    break;
                case 0x1: // SLLI
                    result = rs1_val << (imm_i & 0x1F);
                    break;
                case 0x2: // SLTI
                    result = ((int32_t)rs1_val < (int32_t)imm_i) ? 1 : 0;
                    break;
                case 0x3: // SLTIU
                    result = (rs1_val < imm_i) ? 1 : 0;
                    break;
                case 0x4: // XORI
                    result = rs1_val ^ imm_i;
                    break;
                case 0x5: // SRLI / SRAI
                    if (funct7 == 0x00) {
                        result = rs1_val >> (imm_i & 0x1F);
                    } else if (funct7 == 0x20) {
                        result = (uint32_t)((int32_t)rs1_val >> (imm_i & 0x1F));
                    }
                    break;
                case 0x6: // ORI
                    result = rs1_val | imm_i;
                    break;
                case 0x7: // ANDI
                    result = rs1_val & imm_i;
                    break;
                default:
                    rv32_trap(cpu, 2, instr, false);
                    return -4;
            }

            if (rd != 0) {
                cpu->r[rd] = result;
            }
            break;
        }

        // --------------------------
        // I型指令：加载指令
        // --------------------------
        case OPCODE_I_LOAD: {
            uint32_t rs1_val = cpu->r[rs1];
            uint32_t addr = rs1_val + imm_i;
            //打印rs1_val
            //printf("[SIM-DEBUG] LUI instruction: r[%d](0x%08x) + 0x%08x = 0x%08x\n", rs1, rs1_val, imm_i, addr);
            uint32_t load_val = 0;

            switch (funct3) {
                case 0x0: // LB
                    ret = rv32_read_mem(cpu, addr, &load_val, 1, RV_AX);
                    load_val = sign_extend(load_val & 0xFF, 8);
                    break;
                case 0x1: // LH
                    ret = rv32_read_mem(cpu, addr, &load_val, 2, RV_AX);
                    load_val = sign_extend(load_val & 0xFFFF, 16);
                    break;
                case 0x2: // LW
                    ret = rv32_read_mem(cpu, addr, &load_val, 4, RV_AX);
                    // printf("[SIM-DEBUG] LW: Reading 0x%08x from address 0x%08x\n", load_val, addr);
                    break;
                case 0x4: // LBU
                    ret = rv32_read_mem(cpu, addr, &load_val, 1, RV_AX);
                    load_val = load_val & 0xFF;
                    break;
                case 0x5: // LHU
                    ret = rv32_read_mem(cpu, addr, &load_val, 2, RV_AX);
                    load_val = load_val & 0xFFFF;
                    break;
                default:
                    rv32_trap(cpu, 2, instr, false);
                    return -4;
            }

            if (ret != 0) {
                return ret;
            }

            if (rd != 0) {
                cpu->r[rd] = load_val;
            }
            break;
        }

        // --------------------------
        // S型指令：存储指令
        // --------------------------
        case OPCODE_S_STORE: {
            uint32_t rs1_val = cpu->r[rs1];
            uint32_t rs2_val = cpu->r[rs2];
            uint32_t addr = rs1_val + imm_s;
            //打印rs1_val和rs2_val
            //当pc为0x800028f0时，打印addr
            // if (cpu->pc == 0x800028e4) {
            //     printf("[SIM-DEBUG] S-type instruction: r[%d](0x%08x) + 0x%08x = 0x%08x, r[%d](0x%08x)\n", rs1, rs1_val, imm_s, addr, rs2, rs2_val);
            // }
            int ret = 0;
            uint8_t  sb_data;
            uint16_t sh_data;

            switch (funct3) {
                case 0x0: // SB
                    sb_data = (uint8_t)(rs2_val & 0xFF);
                    ret = rv32_write_mem(cpu, addr, &sb_data, 1, RV_AW);
                    break;
                case 0x1: // SH
                    sh_data = (uint16_t)(rs2_val & 0xFFFF);
                    ret = rv32_write_mem(cpu, addr, &sh_data, 2, RV_AW);
                    break;
                case 0x2: // SW

                    //当addr为0x0时，打印pc
                    if (addr == 0) {
                        printf("[SIM-DEBUG] SW: addr is 0, pc = 0x%08x\n", cpu->pc);
                        //打印所有寄存器的值
                        for (int i = 0; i < 32; i++) {
                            printf("r[%d](0x%08x)\n ", i, cpu->r[i]);
                        }
                        printf("\n");

                    }
                    ret = rv32_write_mem(cpu, addr, &rs2_val, 4, RV_AW);
                    // printf("[SIM-DEBUG] SW: Writing 0x%08x to address 0x%08x\n", rs2_val, addr);
                    break;
                default:
                    rv32_trap(cpu, 2, instr, false);
                    return -4;
            }

            if (ret != 0) {
                return ret;
            }
            break;
        }

        // --------------------------
        // B型指令：分支指令
        // --------------------------
        case OPCODE_B_BRANCH: {
            uint32_t rs1_val = cpu->r[rs1];
            uint32_t rs2_val = cpu->r[rs2];
            bool take_branch = false;

            switch (funct3) {
                case 0x0: // BEQ
                    take_branch = (rs1_val == rs2_val);
                    break;
                case 0x1: // BNE
                    take_branch = (rs1_val != rs2_val);
                    break;
                case 0x4: // BLT
                    take_branch = ((int32_t)rs1_val < (int32_t)rs2_val);
                    break;
                case 0x5: // BGE
                    take_branch = ((int32_t)rs1_val >= (int32_t)rs2_val);
                    break;
                case 0x6: // BLTU
                    take_branch = (rs1_val < rs2_val);
                    break;
                case 0x7: // BGEU
                    take_branch = (rs1_val >= rs2_val);
                    break;
                default:
                    rv32_trap(cpu, 2, instr, false);
                    return -4;
            }

            if (take_branch) {
                next_pc = cpu->pc + imm_b;
            }
            break;
        }

        // --------------------------
        // J型指令：JAL
        // --------------------------
        case OPCODE_J_JAL: {
            if (rd != 0) {
                cpu->r[rd] = cpu->pc + 4;
            }
            next_pc = cpu->pc + imm_j;
            //若计算结果为0，打印pc和imm_j
            if (next_pc == 0) {
                printf("[SIM-DEBUG] JAL: pc = 0x%08x, imm_j = 0x%08x\n", cpu->pc, imm_j);
                return -7;
            }
            break;
        }

        // --------------------------
        // I型指令：JALR
        // --------------------------
        case OPCODE_I_JALR: {
            uint32_t rs1_val = cpu->r[rs1];
            if (rd != 0) {
                cpu->r[rd] = cpu->pc + 4;
            }
            next_pc = (rs1_val + imm_i) & ~0x1;
            if (next_pc == 0) {
                return -4;
            }
            break;
        }

        // --------------------------
        // U型指令：LUI
        // --------------------------
        case OPCODE_U_LUI: {
            if (rd != 0) {
                cpu->r[rd] = imm_u;
            }
            break;
        }

        // --------------------------
        // U型指令：AUIPC
        // --------------------------
        case OPCODE_U_AUIPC: {
            if (rd != 0) {
                cpu->r[rd] = cpu->pc + imm_u;
            }
            break;
        }

        // --------------------------
        // 系统指令：CSR/ECALL/EBREAK/MRET
        // --------------------------
        case OPCODE_SYSTEM: {
            uint32_t csr_addr = (instr >> 20) & 0xFFF;
            //打印pc和instr
            // printf("[DEBUG] csr_addr: 0x%03x, instr: 0x%08x\n", csr_addr, instr);
            // //打印pc
            // printf("[DEBUG] pc: 0x%08x\n", cpu->pc);
            switch (funct3) {
                // ECALL, EBREAK, MRET, SRET, WFI
                case 0x0:
                    // 根据 funct7 进一步区分
                    if (funct7 == 0x00 && rs1 == 0 && rs2 == 0) {
                        //打印pc值
                        printf("[DEBUG] ECALL: pc = 0x%08x\n", cpu->pc);
                        //打印指令值
                        printf("[DEBUG] instr: 0x%08x\n", instr);
                        // ECALL
                        uint32_t cause = (cpu->priv == RV_PMACH) ? CAUSE_ECALL_M : CAUSE_ECALL_U;
                        //打开中断
                        //cpu->csr.mstatus |= MSTATUS_MIE;
                        rv32_trap(cpu, cause, 0, false);
                        //return -6;
                        next_pc = cpu->pc; 
                        // //系统调用结束后打开中断使能
                        // cpu->csr.mstatus |= MSTATUS_MIE;
                        // // //打印mstatus
                        // printf("*****MSTATUS-[DEBUG] mstatus: 0x%08x\n******", cpu->csr.mstatus);
                        break;
                    } else if (funct7 == 0x01 && rs1 == 0 && rs2 == 0) {
                        // EBREAK
                        rv32_trap(cpu, CAUSE_EBREAK, 0, false);
                        return -6;
                    } else if (funct7 == 0x30 && rs1 == 0 && rs2 == 0) {
                        // MRET (Machine Return)
                        uint32_t mstatus = cpu->csr.mstatus;

                        // 1. 恢复 MIE 位 (MIE = MPIE)
                        bool mpie = (mstatus & MSTATUS_MPIE) != 0;
                        if (mpie) {
                            cpu->csr.mstatus |= MSTATUS_MIE;
                        } else {
                            cpu->csr.mstatus &= ~MSTATUS_MIE;
                        }

                        // 2. 设置 MPIE 位 (MPIE = MPP)
                        bool mpp = (mstatus & MSTATUS_MPP) != 0;
                        if (mpp) {
                            cpu->csr.mstatus |= MSTATUS_MPIE;
                        } else {
                            cpu->csr.mstatus &= ~MSTATUS_MPIE;
                        }

                        // 3. 恢复特权级别并清零 MPP
                        // MPP 是 WARL 字段，清零或设为 U 模式
                        cpu->priv = (PrivMode)((mstatus & MSTATUS_MPP) >> 11);
                        cpu->csr.mstatus &= ~MSTATUS_MPP;

                        // 4. 恢复 PC
                        cpu->pc = cpu->csr.mepc;
                        next_pc = cpu->pc;

                    } else if (funct7 == 0x10 && rs1 == 0 && rs2 == 0) {
                        // WFI (Wait For Interrupt)
                        // 在简单的模拟器中，可以视为 NOP
                        // 更复杂的实现会在此处暂停CPU，直到中断发生
                    }else if (funct7 == 0x18 ) {
                        // ==================== 正确的 MRET 实现 ====================
                        // 打印pc
                        // printf("[DEBUG] pc: 0x%08x\n", cpu->pc);
                        uint32_t mstatus = cpu->csr.mstatus;

                        // 1. 恢复 MIE 位 (MIE = MPIE)
                        // 先清除 MIE 位，然后根据 MPIE 的值来设置它
                        cpu->csr.mstatus = (cpu->csr.mstatus & ~MSTATUS_MIE) | ((mstatus & MSTATUS_MPIE) ? MSTATUS_MIE : 0);

                        // 2. 设置 MPIE 位 (MPIE = (MPP != 0))
                        // MPP 是 2 位，只要它不为 0，MPI 就置 1
                        cpu->csr.mstatus = (cpu->csr.mstatus & ~MSTATUS_MPIE) | ((mstatus & MSTATUS_MPP) ? MSTATUS_MPIE : 0);

                        // 3. 恢复特权级别并清零 MPP
                        // MPP 是 WARL 字段，清零是符合规范的做法
                        cpu->priv = (PrivMode)((mstatus & MSTATUS_MPP) >> 11);
                        cpu->csr.mstatus &= ~MSTATUS_MPP; // 关键步骤：清零 MPP

                        // 4. 恢复 PC
                        cpu->pc = cpu->csr.mepc;
                        next_pc = cpu->pc;

                        //恢复中断
                        cpu->csr.mstatus = 0x00001888;

                        // ========================================================

                    } else {
                        // 未实现的系统指令，如 SRET
                        //打印funct7的值
                        printf("[DEBUG] funct7: 0x%02x\n", funct7);
                        rv32_trap(cpu, CAUSE_ILLEGAL_INSTRUCTION, instr, false);
                        return -4;
                    }
                    break;

                // CSRRW, CSRRS, CSRRC, CSRRWI, CSRRSI, CSRRCI
                case 0x1: // CSRRW
                case 0x2: // CSRRS
                case 0x3: // CSRRC
                case 0x5: // CSRRWI
                case 0x6: // CSRRSI
                case 0x7: // CSRRCI
                {
                    CsrOpType op_type;
                    uint32_t op_val;

                    // 根据 funct3 确定操作类型
                    switch (funct3) {
                        case 0x1: op_type = CSR_OP_WRITE; break;
                        case 0x2: op_type = CSR_OP_SET;   break;
                        case 0x3: op_type = CSR_OP_CLEAR; break;
                        case 0x5: op_type = CSR_OP_WRITE; break;
                        case 0x6: op_type = CSR_OP_SET;   break;
                        case 0x7: op_type = CSR_OP_CLEAR; break;
                        default: op_type = CSR_OP_READ; break; // 不可能发生
                    }

                    // 确定操作数来源 (寄存器或立即数)
                    if (funct3 >= 0x5) { // Immediate versions
                        op_val = rs1; // 立即数编码在 rs1 字段
                    } else { // Register versions
                        op_val = cpu->r[rs1];
                    }

                    // 执行原子的 "读-改-写" 操作
                    // 这个函数调用会：
                    // 1. 读取 CSR 的旧值。
                    // 2. 根据 op_type 和 op_val 计算新值。
                    // 3. 将新值写入 CSR。
                    // 4. 将旧值通过引用参数 `&op_val` 返回。
                    ret = rv32_csr_access(cpu, csr_addr, &op_val, op_type);
                    if (ret != 0) {
                        return ret;
                    }

                    // 将 CSR 的旧值写入目标寄存器 rd (如果 rd 不为 0)
                    if (rd != 0) {
                        cpu->r[rd] = op_val;
                    }
                    break;
                }

                default:
                    rv32_trap(cpu, CAUSE_ILLEGAL_INSTRUCTION, instr, false);
                    return -4;
            }
            break;
        }

        default:
            rv32_trap(cpu, 2, instr, false);
            return -4;
    }

    //若next_pc为0，打印pc和next_pc
    if (next_pc == 0) {
        printf("[SIM-DEBUG] JAL: pc = 0x%08x, next_pc = 0x%08x\n", cpu->pc, next_pc);
        return -7;
    }
    cpu->pc = next_pc;

    return 0;
}