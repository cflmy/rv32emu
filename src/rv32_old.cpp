//riscv64-unknown-linux-gnu-objdump -d test.elf > test.disasm
#include "rv32.h"
#include <cstring>
#include <cstdio>

// **************************
// 私有辅助常量与函数声明
// **************************
// RV32I 指令操作码 (opcode) 定义
#define OPCODE_R        0x33    // R型指令 (算术逻辑运算)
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
// CSR 寄存器地址定义中新增
#define CSR_MHARTID     0xF14 // 机器模式核ID寄存器

// MSTATUS 寄存器位定义
#define MSTATUS_MPIE    (1 << 7)
#define MSTATUS_MIE     (1 << 3)
#define MSTATUS_SPIE    (1 << 5)
#define MSTATUS_SIE     (1 << 1)
#define MSTATUS_MPP     (3 << 11)
#define MSTATUS_SPP     (1 << 8)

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
    // 检查对齐性
    if ((size == 2 && (addr & 0x1)) || (size == 4 && (addr & 0x3))) {
        // 触发对齐异常
        uint32_t cause = (access_type == RV_AR) ? RV_EIALIGN : 
                         (access_type == RV_AX) ? RV_ELALIGN : RV_ESALIGN;
        rv32_trap(cpu, cause, addr, false);

        // ========== 对齐异常日志（核心） ==========
        printf("[FATAL] 对齐异常！- 地址:0x%08X, 访问大小:%d\n", addr, size);
        printf("[FATAL] 对齐要求：%d字节访问需地址是0x%X的整数倍\n", 
               size, (size==2) ? 2 : 4);
        printf("[FATAL] 地址低2位：0x%X（非对齐导致异常）\n", addr & 0x3);

        return -2;
    }
    // 调用总线回调读取内存
    return cpu->bus_cb(cpu->user_data, addr, (uint8_t*)data, false, size);
}

static int rv32_write_mem(RV32* cpu, uint32_t addr, const void* data, uint32_t size, AccessType access_type)
{
    if (!cpu || !cpu->bus_cb) {
        // 新增：明确日志提示，快速定位问题
        if (!cpu) {
            printf("[ERROR] rv32_read_mem: cpu 指针为空！\n");
        } else if (!cpu->bus_cb) {
            printf("[ERROR] rv32_read_mem: 总线回调函数（bus_cb）未绑定！\n");
        }
        return -1;
        //return -1;
    }
    // 检查对齐性
    if ((size == 2 && (addr & 0x1)) || (size == 4 && (addr & 0x3))) {
        // 触发对齐异常
        uint32_t cause = RV_ESALIGN;
        rv32_trap(cpu, cause, addr, false);
        return -2;
    }
    // 调用总线回调写入内存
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

    // 初始化通用寄存器（x0 固定为 0）
    memset(cpu->r, 0, sizeof(cpu->r));
    // 初始化程序计数器（复位向量 0x80000000，符合 RISC-V 规范）
    cpu->pc = 0x80000000;
    // 默认特权模式：机器模式
    cpu->priv = RV_PMACH;
    // 初始化 CSR 寄存器
    memset(&cpu->csr, 0, sizeof(cpu->csr));
    // MSTATUS 初始化：MPIE=0, MIE=0, MPP=M-mode
    cpu->csr.mstatus = MSTATUS_MPP;
    // MTVEC 初始化为 0（可由 OS 后续配置）
    cpu->csr.mtvec = 0;
    // MISA 初始化：支持 RV32I 指令集
    cpu->csr.misa = (1 << 8) | (1 << 0); // XLEN=32 (bit 8), I 扩展 (bit 0)

    cpu->csr.mhartid = 0; // 新增：默认核ID为0

    // 运行状态
    cpu->running = true;
    // 绑定总线回调和用户数据
    cpu->bus_cb = bus_cb;
    cpu->user_data = user_data;
    // 中断检查回调初始化为空
    cpu->check_interrupts = nullptr;
}

// **************************
// 公共接口实现 - rv32_csr_access
// **************************
int rv32_csr_access(RV32* cpu, uint32_t addr, uint32_t* val, bool write)
{
    if (!cpu || !val) {
        return -1;
    }

    // 检查特权模式权限：仅机器模式可访问大部分 CSR
    if (cpu->priv != RV_PMACH) {
        // 扩展机器模式CSR范围：0x300~0x3ff、0x700~0x7ff、0xF00~0xFFF
        if ((addr >= 0x300 && addr <= 0x3ff) || 
        (addr >= 0x700 && addr <= 0x7ff) ||
        (addr >= 0xF00 && addr <= 0xFFF)) {
            return -2; // 权限不足
        }
    }

    uint32_t csr_val = 0;
    int ret = 0;

    //打印csr地址
    //printf("csr addr: 0x%08X\n", addr);
    // 1. 读取 CSR 寄存器值
    switch (addr) {
        case CSR_MSTATUS:
            csr_val = cpu->csr.mstatus;
            break;
        case CSR_MISA:
            csr_val = cpu->csr.misa;
            break;
        case CSR_MEDELEG:
            csr_val = cpu->csr.medeleg;
            break;
        case CSR_MIDELEG:
            csr_val = cpu->csr.mideleg;
            break;
        case CSR_MIE:
            csr_val = cpu->csr.mie;
            break;
        case CSR_MTVEC:
            csr_val = cpu->csr.mtvec;
            break;
        case CSR_MSCRATCH:
            csr_val = cpu->csr.mscratch;
            break;
        case CSR_MEPC:
            csr_val = cpu->csr.mepc;
            break;
        case CSR_MCAUSE:
            csr_val = cpu->csr.mcause;
            break;
        case CSR_MTVAL:
            csr_val = cpu->csr.mtval;
            break;
        case CSR_MIP:
            csr_val = cpu->csr.mip;
            break;
        case CSR_SSTATUS:
            csr_val = cpu->csr.sstatus;
            break;
        case CSR_SIE:
            csr_val = cpu->csr.sie;
            break;
        case CSR_STVEC:
            csr_val = cpu->csr.stvec;
            break;
        case CSR_SSCRATCH:
            csr_val = cpu->csr.sscratch;
            break;
        case CSR_SEPC:
            csr_val = cpu->csr.sepc;
            break;
        case CSR_SCAUSE:
            csr_val = cpu->csr.scause;
            break;
        case CSR_STVAL:
            csr_val = cpu->csr.stval;
            break;
        case CSR_SIP:
            csr_val = cpu->csr.sip;
            break;
        case CSR_SATP:
            csr_val = cpu->csr.satp;
            break;
        case CSR_MHARTID: csr_val = cpu->csr.mhartid;      
            break; // 新增
        default:
            //先不结束，继续运行，打印值
            printf("csr val: 0x%08X\n", csr_val);
            return -3; // 无效 CSR 地址
    }

    // 2. 写操作：更新 CSR 寄存器（部分位只读，需屏蔽）
    if (write) {
        switch (addr) {
            case CSR_MSTATUS:
                // MPP (bit 11-12)、MPIE (bit7)、MIE (bit3) 可写；其他位只读/保留
                cpu->csr.mstatus = (cpu->csr.mstatus & ~(MSTATUS_MPP | MSTATUS_MPIE | MSTATUS_MIE)) |
                                   (*val & (MSTATUS_MPP | MSTATUS_MPIE | MSTATUS_MIE));
                break;
            case CSR_MISA:
                // MISA 只读（硬件固定）
                break;
            case CSR_MEDELEG:
                cpu->csr.medeleg = *val;
                break;
            case CSR_MIDELEG:
                cpu->csr.mideleg = *val;
                break;
            case CSR_MIE:
                cpu->csr.mie = *val;
                break;
            case CSR_MTVEC:
                cpu->csr.mtvec = *val & ~0x1; // 最低位保留（向量模式标识）
                break;
            case CSR_MSCRATCH:
                cpu->csr.mscratch = *val;
                break;
            case CSR_MEPC:
                cpu->csr.mepc = *val & ~0x3; // 必须 4 字节对齐
                break;
            case CSR_MCAUSE:
                cpu->csr.mcause = *val;
                break;
            case CSR_MTVAL:
                cpu->csr.mtval = *val;
                break;
            case CSR_MIP:
                // 仅软件可写部分（硬件中断挂起位由外设设置）
                cpu->csr.mip |= *val;
                break;
            case CSR_SSTATUS:
                cpu->csr.sstatus = (cpu->csr.sstatus & ~(MSTATUS_SPP | MSTATUS_SPIE | MSTATUS_SIE)) |
                                   (*val & (MSTATUS_SPP | MSTATUS_SPIE | MSTATUS_SIE));
                break;
            case CSR_SIE:
                cpu->csr.sie = *val;
                break;
            case CSR_STVEC:
                cpu->csr.stvec = *val & ~0x1;
                break;
            case CSR_SSCRATCH:
                cpu->csr.sscratch = *val;
                break;
            case CSR_SEPC:
                cpu->csr.sepc = *val & ~0x3;
                break;
            case CSR_SCAUSE:
                cpu->csr.scause = *val;
                break;
            case CSR_STVAL:
                cpu->csr.stval = *val;
                break;
            case CSR_SIP:
                cpu->csr.sip |= *val;
                break;
            case CSR_SATP:
                cpu->csr.satp = *val;
                break;
            case CSR_MHARTID:
                cpu->csr.mhartid = *val;
                break; // 新增
            default:
                ret = -3;
                break;
        }
    }

    // 3. 读操作：返回 CSR 值
    *val = csr_val;
    return ret;
}

// **************************
// 公共接口实现 - rv32_trap
// **************************
void rv32_trap(RV32* cpu, uint32_t cause, uint32_t tval, bool is_interrupt)
{
    if (!cpu) return;

    // 1. 保存当前 PC 到 MEPC（机器模式陷阱）
    cpu->csr.mepc = cpu->pc;
    // 2. 设置 MCAUSE：最高位=1 表示中断，=0 表示异常
    cpu->csr.mcause = is_interrupt ? (1 << 31) | cause : cause;
    // 3. 设置 MTVAL：异常相关值（地址/指令等）
    cpu->csr.mtval = tval;
    // 4. 更新 MSTATUS：保存当前 MIE 到 MPIE，关闭 MIE
    cpu->csr.mstatus = (cpu->csr.mstatus & ~MSTATUS_MIE) |
                       ((cpu->csr.mstatus & MSTATUS_MIE) << 4) | // MIE -> MPIE
                       (cpu->priv << 11); // MPP = 当前特权模式
    // 5. 切换到机器模式
    cpu->priv = RV_PMACH;
    // 6. 设置 PC 到 MTVEC（陷阱入口地址）
    cpu->pc = cpu->csr.mtvec & ~0x1; // 忽略向量模式标识，先支持直接模式

    // 调试信息（可选）
    // printf("Trap triggered: cause=0x%08x, tval=0x%08x, is_interrupt=%d, pc=0x%08x\n",
    //        cause, tval, is_interrupt, cpu->csr.mepc);
}

// **************************
// 公共接口实现 - rv32_step
// **************************
int rv32_step(RV32* cpu)
{
        // ========== 指令执行日志（核心） ==========
        //printf("[DEBUG] 当前执行指令地址：0x%08X\n", cpu->pc);
        // //0x800000B4是打印输出信息
        if (cpu->pc == 0x80002edc) {
            printf("[DEBUG] rem问题\n");
        }
        //在你的模拟器主循环中
        

    if (!cpu || !cpu->running) {
        return -1;
    }

    // 步骤1：检查中断（每条指令执行后检查）
    if (cpu->check_interrupts) {
        cpu->check_interrupts();
    }

    // 步骤2：取指（从 PC 读取 4 字节指令）
    uint32_t instr = 0;
    int ret = rv32_read_mem(cpu, cpu->pc, &instr, 4, RV_AR);
    if (ret != 0) {
        // 取指失败，触发取指地址错误异常
        rv32_trap(cpu, RV_EIFAULT, cpu->pc, false);
        return ret;
    }

    // 这个断点用来确认进入函数，打印 a0 的值
    if (cpu->pc == 0x80002f28) {
        printf("[DEBUG] Entering task_create, a0 (entry addr) = 0x%08x\n", cpu->r[10]); // a0 is x10
    }

    // 这个断点用来确认写入上下文时的值，地址必须是 sw 指令的地址
    if (cpu->pc == 0x80002fb8) { // <--- 断点地址修改为 sw 指令的地址
        printf("[DEBUG] task_create: writing entry addr 0x%08x to context at 0x%08x\n", cpu->r[13], cpu->r[15]); // a3 is x13, a5 is x15
    }

    // 新增：调试 schedule 函数调用 switch_to 时的参数
    if (cpu->pc == 0x80002f14) { // jal 8000205c <switch_to> 的地址
        printf("[DEBUG] schedule: calling switch_to with a0=0x%08x\n", cpu->r[10]); // a0 is x10
    }

    // 新增：统一处理小端序转主机字节序（核心修复，所有指令生效）
    uint8_t* instr_bytes = (uint8_t*)&instr;
    uint32_t correct_instr = (uint32_t)instr_bytes[3] << 24 |
                             (uint32_t)instr_bytes[2] << 16 |
                             (uint32_t)instr_bytes[1] << 8 |
                             (uint32_t)instr_bytes[0];
    // 替换为正确的指令值
    instr = correct_instr;

    // 步骤3：解码指令字段
    uint8_t opcode = instr & 0x7F;          // 低 7 位：操作码
    uint8_t rd     = (instr >> 7) & 0x1F;   // 位 7-11：目标寄存器
    uint8_t funct3 = (instr >> 12) & 0x07;  // 位 12-14：功能码3
    uint8_t rs1    = (instr >> 15) & 0x1F;  // 位 15-19：源寄存器1
    uint8_t rs2    = (instr >> 20) & 0x1F;  // 位 20-24：源寄存器2
    uint32_t funct7 = (instr >> 25) & 0x7F; // 位 25-31：功能码7

    // 步骤4：提取各类立即数
    uint32_t imm_i = sign_extend((instr >> 20) & 0xFFF, 12);  // I型立即数
    uint32_t imm_s = sign_extend(((instr >> 25) << 5) | ((instr >> 7) & 0x1F), 12); // S型立即数
    // uint32_t imm_b = sign_extend(((instr >> 31) << 11) | ((instr >> 7) & 0x1) << 10 |
    //                              ((instr >> 25) << 4) | ((instr >> 8) & 0xF), 13); // B型立即数（左移1位）
    // 步骤4：提取各类立即数 - 修正B型立即数（imm_b）提取
    uint32_t imm_b_raw = 0;
    // 1. 按RISC-V规范拼接B型立即数（imm[12:0]）
    imm_b_raw |= ((instr >> 31) & 0x1) << 12;  // imm[12] = instr[31]（符号位）
    imm_b_raw |= ((instr >> 7) & 0x1) << 11;   // imm[11] = instr[7]
    imm_b_raw |= ((instr >> 25) & 0x3F) << 5;  // imm[10:5] = instr[30:25]（6位，左移5位）
    imm_b_raw |= ((instr >> 8) & 0xF) << 1;    // imm[4:1] = instr[11:8]（4位，左移1位）
    // imm[0] = 0（无需显式赋值，默认0）
    // 2. 符号扩展为13位有符号数（关键：bits=13）
    uint32_t imm_b = sign_extend(imm_b_raw, 13);

    uint32_t imm_u = (instr >> 12) << 12;                                      // U型立即数
    // 修正后的J型立即数提取（无双重左移，符合RISC-V规范）
    uint32_t imm_j_raw = 0;
    // 1. imm[20] = instr[31]（直接映射，无需移位）
    imm_j_raw |= ((instr >> 31) & 0x1) << 20;
    // 2. imm[19:12] = instr[19:12]（直接映射，无需移位）
    imm_j_raw |= ((instr >> 12) & 0xFF) << 12;
    // 3. imm[11] = instr[20]（直接映射，无需移位）
    imm_j_raw |= ((instr >> 20) & 0x1) << 11;
    // 4. imm[10:1] = instr[30:21]（直接映射，取消额外左移1位！）
    imm_j_raw |= ((instr >> 21) & 0x3FF) << 1; // 此处左移1位是为了对齐imm[10:1]，仅需这一次，后续不再左移
    // 修正：取消imm_j_raw << 1，直接对原始拼接值符号扩展（21位）
    uint32_t imm_j = sign_extend(imm_j_raw, 21); 

    // 步骤5：默认 PC 增量（4字节，非跳转/分支指令）
    uint32_t next_pc = cpu->pc + 4;

    //正确：打印完整指令instr，opcode单独标注（可选）
    //  printf("[DEBUG] 执行指令：0x%08X\n", instr);
    // // 可选：单独打印opcode，便于调试
    //  printf("[DEBUG] 提取opcode：0x%02X\n", opcode);
    //步骤6：按 opcode 分发执行指令
    switch (opcode) {
        // --------------------------
        // R型指令：算术逻辑运算
        // --------------------------
        case OPCODE_R: {
            uint32_t rs1_val = cpu->r[rs1];
            uint32_t rs2_val = cpu->r[rs2];
            uint32_t result = 0;

            switch (funct3) {
                case 0x0: // ADD / SUB

                    // 新增：打印 ADD 指令的计算过程
                    if (funct3 == 0x0 && funct7 == 0x00) { // 这是 ADD 指令
                        printf("[SIM-DEBUG] ADD instruction: r[%d](0x%08x) + r[%d](0x%08x)\n", rs1, rs1_val, rs2, rs2_val);
                    }

                    if (funct7 == 0x00) {
                        result = rs1_val + rs2_val; // ADD
                    } else if (funct7 == 0x20) {
                        result = rs1_val - rs2_val; // SUB
                    }
                    break;
                case 0x1: // SLL（逻辑左移）
                    result = rs1_val << (rs2_val & 0x1F);
                    break;
                case 0x2: // SLT（有符号比较，小于则置1）
                    result = ((int32_t)rs1_val < (int32_t)rs2_val) ? 1 : 0;
                    break;
                case 0x3: // SLTU（无符号比较，小于则置1）
                    result = (rs1_val < rs2_val) ? 1 : 0;
                    break;
                // --------------------------
// R型指令：XOR, MUL, DIV, REM 等 (funct3=0x4)
// --------------------------
case 0x4: {
    uint32_t rs1_val = cpu->r[rs1];
    uint32_t rs2_val = cpu->r[rs2];
    uint32_t result = 0;

    // 使用 switch 结构来处理 funct7，更清晰且不易出错
    switch (funct7) {
        // 1. 基础整数指令 (I-extension)
        case 0x00: // XOR
            result = rs1_val ^ rs2_val;
            break;

        // 2. 乘法指令 (M-extension)
        case 0x01: // MUL
            result = (uint32_t)((int64_t)(int32_t)rs1_val * (int64_t)(int32_t)rs2_val);
            break;
        case 0x02: // MULH
            result = (uint32_t)(((int64_t)(int32_t)rs1_val * (int64_t)(int32_t)rs2_val) >> 32);
            break;
        case 0x03: // MULHSU
            result = (uint32_t)(((int64_t)(int32_t)rs1_val * (uint64_t)rs2_val) >> 32);
            break;
        case 0x04: // MULHU
            result = (uint32_t)(((uint64_t)rs1_val * (uint64_t)rs2_val) >> 32);
            break;

        // 3. 除法和取余指令 (M-extension)
        case 0x08: // DIV (signed)
            if (rs2_val == 0) {
                // RISC-V Spec: Division by zero
                result = (uint32_t)((int32_t)rs1_val >= 0 ? -1 : 1);
            } else if (rs1_val == 0x80000000 && rs2_val == 0xFFFFFFFF) {
                // RISC-V Spec: Signed overflow (min_int / -1)
                result = 0x80000000;
            } else {
                result = (uint32_t)((int32_t)rs1_val / (int32_t)rs2_val);
            }
            break;
        case 0x09: // DIVU (unsigned)
            if (rs2_val == 0) {
                result = -1; // 0xFFFFFFFF
            } else {
                result = rs1_val / rs2_val;
            }
            break;
        case 0x0A: // REM (signed)
            if (rs2_val == 0) {
                // RISC-V Spec: Division by zero
                result = (uint32_t)(int32_t)rs1_val;
            } else if (rs1_val == 0x80000000 && rs2_val == 0xFFFFFFFF) {
                // RISC-V Spec: Signed overflow (min_int % -1)
                result = 0;
            } else {
                result = (uint32_t)((int32_t)rs1_val % (int32_t)rs2_val);
            }
            printf("[SIM-DEBUG] REM instruction: r[%d](0x%08x) %% r[%d](0x%08x) = 0x%08x\n", rs1, rs1_val, rs2, rs2_val, result);
            break;
        case 0x0B: // REMU (unsigned)
            if (rs2_val == 0) {
                result = rs1_val;
            } else {
                result = rs1_val % rs2_val;
            }
            printf("[SIM-DEBUG] REMU instruction: r[%d](0x%08x) %% r[%d](0x%08x) = 0x%08x\n", rs1, rs1_val, rs2, rs2_val, result);
            break;

        // 4. 无效的 funct7
        default:
            // 无效指令，触发异常
            rv32_trap(cpu, 2, instr, false);
            return -4;
    }

    // 写入目标寄存器（x0 不可写）
    if (rd != 0) {
        cpu->r[rd] = result;
    }
    break;
}
                case 0x5: // SRL / SRA
                    if (funct7 == 0x00) {
                        result = rs1_val >> (rs2_val & 0x1F); // SRL（逻辑右移）
                    } else if (funct7 == 0x20) {
                        result = (uint32_t)((int32_t)rs1_val >> (rs2_val & 0x1F)); // SRA（算术右移）
                    }
                    break;
                case 0x6: // OR
                    result = rs1_val | rs2_val;
                    break;
                case 0x7: // AND
                    result = rs1_val & rs2_val;
                    break;
                default:
                    // 无效指令，触发异常
                    rv32_trap(cpu, 2, instr, false);
                    return -4;
            }

            // 写入目标寄存器（x0 不可写）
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
                    result = rs1_val + imm_i;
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
                        result = rs1_val >> (imm_i & 0x1F); // SRLI
                    } else if (funct7 == 0x20) {
                        result = (uint32_t)((int32_t)rs1_val >> (imm_i & 0x1F)); // SRAI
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

            // 写入目标寄存器（x0 不可写）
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
            uint32_t load_val = 0;

            switch (funct3) {
                case 0x0: // LB（加载有符号字节）
                    ret = rv32_read_mem(cpu, addr, &load_val, 1, RV_AX);
                    load_val = sign_extend(load_val & 0xFF, 8);
                    break;
                case 0x1: // LH（加载有符号半字）
                    ret = rv32_read_mem(cpu, addr, &load_val, 2, RV_AX);
                    load_val = sign_extend(load_val & 0xFFFF, 16);
                    break;
                case 0x2: // LW（加载字）
                    ret = rv32_read_mem(cpu, addr, &load_val, 4, RV_AX);
                    printf("[SIM-DEBUG] LW: Reading 0x%08x from address 0x%08x\n", load_val, addr);
                    break;
                case 0x4: // LBU（加载无符号字节）
                    ret = rv32_read_mem(cpu, addr, &load_val, 1, RV_AX);
                    load_val = load_val & 0xFF;
                    break;
                case 0x5: // LHU（加载无符号半字）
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

            // 写入目标寄存器（x0 不可写）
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
            // 新增：为1字节/2字节存储准备专用缓冲区
            uint8_t  sb_data;  // SB 存储专用（低8位）
            uint16_t sh_data;  // SH 存储专用（低16位）

            switch (funct3) {
                case 0x0: // SB（存储字节：提取rs2_val低8位）
                    sb_data = (uint8_t)(rs2_val & 0xFF);
                    ret = rv32_write_mem(cpu, addr, &sb_data, 1, RV_AW);
                    break;
                case 0x1: // SH（存储半字：提取rs2_val低16位）
                    sh_data = (uint16_t)(rs2_val & 0xFFFF);
                    ret = rv32_write_mem(cpu, addr, &sh_data, 2, RV_AW);
                    break;
                case 0x2: // SW（存储字：完整32位，无需修改）
                    ret = rv32_write_mem(cpu, addr, &rs2_val, 4, RV_AW);
                    printf("[SIM-DEBUG] SW: Writing 0x%08x to address 0x%08x\n", rs2_val, addr);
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
                case 0x0: // BEQ（相等则分支）
                    take_branch = (rs1_val == rs2_val);
                    break;
                case 0x1: // BNE（不相等则分支）
                    take_branch = (rs1_val != rs2_val);
                    break;
                case 0x4: // BLT（有符号小于则分支）
                    take_branch = ((int32_t)rs1_val < (int32_t)rs2_val);
                    break;
                case 0x5: // BGE（有符号大于等于则分支）
                    take_branch = ((int32_t)rs1_val >= (int32_t)rs2_val);
                    break;
                case 0x6: // BLTU（无符号小于则分支）
                    take_branch = (rs1_val < rs2_val);
                    break;
                case 0x7: // BGEU（无符号大于等于则分支）
                    take_branch = (rs1_val >= rs2_val);
                    break;
                default:
                    rv32_trap(cpu, 2, instr, false);
                    return -4;
            }

            // 分支跳转：更新 next_pc
            if (take_branch) {
                next_pc = cpu->pc + imm_b;
                //打印跳转信息
                //printf("[DEBUG] 分支跳转：PC = 0x%08X -> 0x%08X (imm_b = 0x%08X)\n", cpu->pc, next_pc, imm_b);
            }
            break;
        }

        // --------------------------
        // J型指令：JAL
        // --------------------------
        case OPCODE_J_JAL: {
            if (rd != 0) {
                // 目标寄存器保存返回地址（当前 PC + 4）
                cpu->r[rd] = cpu->pc + 4;
                // JAL日志：追踪ra赋值
                if (rd == 1) { // 写入ra寄存器
                    //printf("[DEBUG] JAL指令 | 返回地址=0x%08X 存入ra(x1)\n", cpu->pc + 4);
                }
            }   
            next_pc = cpu->pc + imm_j;
            break;
        }

        // --------------------------
        // I型指令：JALR
        // --------------------------
        case OPCODE_I_JALR: {
            uint32_t rs1_val = cpu->r[rs1];
            // 保存返回地址（rd≠0时）
            if (rd != 0) {
                cpu->r[rd] = cpu->pc + 4;
            }
            // 计算跳转地址（强制2字节对齐）
            next_pc = (rs1_val + imm_i) & ~0x1;

            // JALR日志：追踪ret指令
            //printf("[DEBUG] JALR/ret指令 | rs1(x%d)=0x%08X, imm_i=0x%08X, next_pc=0x%08X\n",
            //rs1, rs1_val, imm_i, next_pc);

            // 检测next_pc为0的致命错误
            if (next_pc == 0) {
                //printf("[FATAL] JALR跳转到0地址！rs1(x%d)=0x%08X, 指令地址=0x%08X\n",
                //rs1, rs1_val, cpu->pc);
                return -4;
            }
            break;
        }

        // --------------------------
        // U型指令：LUI
        // --------------------------
        case OPCODE_U_LUI: {
            // 加载立即数到 rd 的高 20 位，低 12 位清 0
            if (rd != 0) {
                cpu->r[rd] = imm_u;
            }
            break;
        }

        // --------------------------
        // U型指令：AUIPC
        // --------------------------
        case OPCODE_U_AUIPC: {
            // PC + 立即数，存入 rd
            if (rd != 0) {
                cpu->r[rd] = cpu->pc + imm_u;
            }
            break;
        }

        // --------------------------
        // 系统指令：CSR/ECALL/EBREAK/MRET
        // --------------------------
        case OPCODE_SYSTEM: {
                // 新增：提取12位无符号CSR地址（核心修复）
                uint32_t csr_addr = (instr >> 20) & 0xFFF; 
                switch (funct3) {
                    case 0x0: // ECALL / EBREAK / MRET / WFI
                        if (funct7 == 0x00 && rs1 == 0 && rs2 == 0) {
                            // ECALL：环境调用
                            uint32_t cause = (cpu->priv == RV_PMACH) ? CAUSE_ECALL_M : CAUSE_ECALL_U;
                            rv32_trap(cpu, cause, 0, false);
                        } else if (funct7 == 0x01 && rs1 == 0 && rs2 == 0) {
                            // EBREAK：断点
                            rv32_trap(cpu, CAUSE_EBREAK, 0, false);
                        } else if (funct7 == 0x30 && rs1 == 0 && rs2 == 0) {
                            // MRET：机器模式陷阱返回
                            // 恢复 MIE 从 MPIE
                            cpu->csr.mstatus = (cpu->csr.mstatus & ~(MSTATUS_MIE | MSTATUS_MPIE)) |
                                   ((cpu->csr.mstatus & MSTATUS_MPIE) >> 4) |
                                   (MSTATUS_MPIE & 0); // MPIE 置 0
                            // 恢复 PC 从 MEPC
                            cpu->pc = cpu->csr.mepc;
                            // 恢复之前的特权模式（从 MPP）
                            cpu->priv = (PrivMode)((cpu->csr.mstatus & MSTATUS_MPP) >> 11);
                            // 跳过默认 PC 增量
                            next_pc = cpu->pc;
                        } else if (funct7 == 0x01 && rs1 == 0x05 && rs2 == 0) {
                            // 新增：实现WFI指令（编码0x10500073）
                            //printf("[DEBUG] 执行WFI指令，进入低功耗等待\n");
                            // WFI逻辑：暂停执行，直到中断触发
                            // 简化实现：仅打印日志，继续执行
                        }
                        break;
                case 0x1: // CSRRW：原子读写 CSR
                    {
                        uint32_t csr_val = 0;
                        uint32_t rs1_val = cpu->r[rs1];
                        // 修复：传入12位无符号CSR地址csr_addr，而非imm_i
                        ret = rv32_csr_access(cpu, csr_addr, &csr_val, false);
                        if (ret != 0) return ret;
                        // 写入目标寄存器
                        if (rd != 0) {
                    cpu->r[rd] = csr_val;
                }
                // 修复：传入csr_addr
                ret = rv32_csr_access(cpu, csr_addr, &rs1_val, true);
                if (ret != 0) return ret;
            }
            break;
        case 0x2: // CSRRS：原子置位 CSR
            {
                uint32_t csr_val = 0;
                uint32_t rs1_val = cpu->r[rs1];
                // 修复：传入csr_addr
                ret = rv32_csr_access(cpu, csr_addr, &csr_val, false);
                if (ret != 0) return ret;
                if (rd != 0) {
                    cpu->r[rd] = csr_val;
                }
                uint32_t new_val = csr_val | rs1_val;
                // 修复：传入csr_addr
                ret = rv32_csr_access(cpu, csr_addr, &new_val, true);
                if (ret != 0) return ret;
            }
            break;
        case 0x3: // CSRRC：原子清除 CSR
            {
                uint32_t csr_val = 0;
                uint32_t rs1_val = cpu->r[rs1];
                // 修复：传入csr_addr
                ret = rv32_csr_access(cpu, csr_addr, &csr_val, false);
                if (ret != 0) return ret;
                if (rd != 0) {
                    cpu->r[rd] = csr_val;
                }
                uint32_t new_val = csr_val & ~rs1_val;
                // 修复：传入csr_addr
                ret = rv32_csr_access(cpu, csr_addr, &new_val, true);
                if (ret != 0) return ret;
            }
            break;
        case 0x5: // CSRRWI：立即数原子读写 CSR
            {
                uint32_t csr_val = 0;
                uint32_t imm_val = rs1; // rs1 字段作为 5 位立即数
                // 修复：传入csr_addr
                ret = rv32_csr_access(cpu, csr_addr, &csr_val, false);
                if (ret != 0) return ret;
                if (rd != 0) {
                    cpu->r[rd] = csr_val;
                }
                // 修复：传入csr_addr
                ret = rv32_csr_access(cpu, csr_addr, &imm_val, true);
                if (ret != 0) return ret;
            }
            break;
        case 0x6: // CSRRSI：立即数原子置位 CSR
            {
                uint32_t csr_val = 0;
                uint32_t imm_val = rs1; // 5 位立即数
                // 修复：传入csr_addr
                ret = rv32_csr_access(cpu, csr_addr, &csr_val, false);
                if (ret != 0) return ret;
                if (rd != 0) {
                    cpu->r[rd] = csr_val;
                }
                uint32_t new_val = csr_val | imm_val;
                // 修复：传入csr_addr
                ret = rv32_csr_access(cpu, csr_addr, &new_val, true);
                if (ret != 0) return ret;
            }
            break;
        case 0x7: // CSRRCI：立即数原子清除 CSR
            {
                uint32_t csr_val = 0;
                uint32_t imm_val = rs1; // 5 位立即数
                // 修复：传入csr_addr
                ret = rv32_csr_access(cpu, csr_addr, &csr_val, false);
                if (ret != 0) return ret;
                if (rd != 0) {
                    cpu->r[rd] = csr_val;
                }
                uint32_t new_val = csr_val & ~imm_val;
                // 修复：传入csr_addr
                ret = rv32_csr_access(cpu, csr_addr, &new_val, true);
                if (ret != 0) return ret;
            }
            break;
        default:
            rv32_trap(cpu, 2, instr, false);
            return -4;
    }
    break;
        }

        // --------------------------
        // 无效指令
        // --------------------------
        default:
            rv32_trap(cpu, 2, instr, false);
            return -4;
    }

    // 步骤7：更新 PC
    cpu->pc = next_pc;

    return 0;
}