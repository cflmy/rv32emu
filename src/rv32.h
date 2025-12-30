#ifndef RV32_H
#define RV32_H

#include <cstdint>
#include <functional>
// rv32.h 或 rv32.cpp
#define IRQ_M_EXT 11
// 特权模式定义
enum PrivMode {
    RV_PUSER = 0,   // 用户模式
    RV_PSUPER = 1,  // 监督模式
    RV_PMACH = 3    // 机器模式
};

// 内存访问类型
enum AccessType {
    RV_AR = 0,      // 读指令
    RV_AW = 1,      // 写数据
    RV_AX = 2       // 读数据
};

// 异常类型
enum Exception {
    RV_EIFAULT = 0, // 取指地址错误
    RV_EIALIGN = 1, // 取指对齐错误
    RV_EIPAGE = 2,  // 取指页错误
    RV_ELFAULT = 3, // 加载地址错误
    RV_ELALIGN = 4, // 加载对齐错误
    RV_ELPAGE = 5,  // 加载页错误
    RV_ESFAULT = 6, // 存储地址错误
    RV_ESALIGN = 7, // 存储对齐错误
    RV_ESPAGE = 8   // 存储页错误
};

// ==================== 新增部分：PMP 寄存器地址 ====================
#define PMP_ENTRY_COUNT 16 // 假设我们支持16个PMP条目
#define CSR_PMPADDR0  0x3B0
#define CSR_PMPADDR1  0x3B1
// ... up to CSR_PMPADDR15 0x3BF
#define CSR_PMPCFG0   0x3A0
#define CSR_PMPCFG1   0x3A1
// ... up to CSR_PMPCFG15 0x3AF
// =================================================================

// CSR寄存器定义
struct CSR {
    uint32_t mstatus;  // 机器状态寄存器
    uint32_t misa;     // 机器指令集架构
    uint32_t medeleg;  // 机器异常委托
    uint32_t mideleg;  // 机器中断委托
    uint32_t mie;      // 机器中断使能
    uint32_t mtvec;    // 机器陷阱向量
    uint32_t mscratch; // 机器暂存寄存器
    uint32_t mepc;     // 机器异常程序计数器
    uint32_t mcause;   // 机器异常原因
    uint32_t mtval;    // 机器异常值
    uint32_t mip;      // 机器中断挂起
    uint32_t satp;     // 地址转换和保护

    // 监督模式寄存器
    uint32_t sstatus;
    uint32_t sie;
    uint32_t stvec;
    uint32_t sscratch;
    uint32_t sepc;
    uint32_t scause;
    uint32_t stval;
    uint32_t sip;

    // 新增：机器模式核ID寄存器
    uint32_t mhartid;

    // ==================== 新增部分：PMP 寄存器存储 ====================
    uint32_t pmpaddr[PMP_ENTRY_COUNT];
    uint32_t pmpcfg[PMP_ENTRY_COUNT / 4]; // pmpcfg 寄存器每4个PMP条目共享一个32位寄存器
        // =================================================================
};

// CPU状态结构
struct RV32 {
    uint32_t r[32];    // 通用寄存器
    uint32_t pc;       // 程序计数器
    PrivMode priv;     // 当前特权模式
    CSR csr;           // 控制状态寄存器
    bool running;      // 运行状态

    // 内存访问回调
    std::function<int(void*, uint32_t, uint8_t*, bool, uint32_t)> bus_cb;
    void* user_data;   // 用户数据指针

    // 外设交互接口
    std::function<void()> check_interrupts;

};

// 在你的头文件中定义
typedef enum {
    CSR_OP_READ,       // 用于调试或特殊指令
    CSR_OP_WRITE,      // 对应 csrrw
    CSR_OP_SET,        // 对应 csrrs (bitwise OR)
    CSR_OP_CLEAR       // 对应 csrrc (bitwise AND NOT)
} CsrOpType;
// rv32.h

// ...

// --- MIP Register Bit Definitions ---
#define MIP_SSIP (1 << 1) // Supervisor Software Interrupt Pending
#define MIP_MSIP (1 << 3) // Machine Software Interrupt Pending
// ... 其他 MIP 位 ...

// --- Exception Cause Codes ---
#define CAUSE_ILLEGAL_INSTRUCTION 2
#define CAUSE_BREAKPOINT          3
#define CAUSE_ECALL_U             8
#define CAUSE_ECALL_M            11
// ... 其他原因码 ...

// ...


// 初始化CPU
void rv32_init(RV32* cpu, void* user_data, 
              std::function<int(void*, uint32_t, uint8_t*, bool, uint32_t)> bus_cb);

// 执行一条指令
int rv32_step(RV32* cpu);

// 触发陷阱
void rv32_trap(RV32* cpu, uint32_t cause, uint32_t tval, bool is_interrupt);

// 修改函数签名
int rv32_csr_access(RV32* cpu, uint32_t addr, uint32_t* val, CsrOpType op_type);

#endif // RV32_H