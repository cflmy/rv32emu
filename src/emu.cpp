#include "rv32.h"
#include "uart.h"
#include "clint.h"
#include "plic.h"
#include "memory.h"
#include <fstream>
#include <iostream>
#include <vector>

// =================================================================
// 1. 宏定义 (保持不变)
// =================================================================
#define MSTATUS_MIE (1 << 3)
#define MIE_MEIE    (1 << 11)
#define MIE_MTIE    (1 << 7)
#define MIE_MSIE    (1 << 3) // 新增：软件中断使能位
#define IRQ_M_EXT   11
#define IRQ_M_TIMER 7
#define IRQ_M_SOFT  3  // 新增：软件中断原因码
#define RV_ESFAULT  6

// =================================================================
// 2. 系统配置和全局变量 (保持不变)
// =================================================================
const uint32_t RAM_SIZE = 0x1000000;
const uint32_t UART_ADDR = 0x10000000;
const uint32_t PLIC_ADDR = 0x0c000000;
const uint32_t CLINT_ADDR = 0x2000000;
const uint32_t RESET_VEC = 0x80000000;

#define UART_SIZE   0x100
#define PLIC_SIZE   0x400000
#define CLINT_SIZE  0x10000

RAM ram;
UART uart;
CLINT clint;
PLIC plic;
RV32 cpu;


// =================================================================
// 3. 总线访问函数 (保持不变)
// =================================================================
int system_bus_access(void* user_data, uint32_t addr, uint8_t* data, bool write, uint32_t size) {
    if (addr >= RESET_VEC && addr < RESET_VEC + RAM_SIZE) {
        return ram_access(&ram, addr - RESET_VEC, data, write, size);
    } else if (addr >= UART_ADDR && addr < UART_ADDR + UART_SIZE) {
        return uart_bus_access(&uart, addr - UART_ADDR, data, write, size);
    } else if (addr >= PLIC_ADDR && addr < PLIC_ADDR + PLIC_SIZE) {
        return plic_bus_access(&plic, addr, data, write, size);
    } else if (addr >= CLINT_ADDR && addr < CLINT_ADDR + CLINT_SIZE) {
        // 打印pc
        printf("[DEBUG] pc: 0x%08x\n", cpu.pc);
        return clint_bus_access(&clint, addr, data, write, size);
    } else {
        // if (addr == 0 && write) {
        //     // 触发地址错误异常，这是一个同步异常，不是中断
        //     rv32_trap(&cpu, RV_ESFAULT, addr, false);
        //     return -3;
        // }
        printf("[BUS FATAL] 无效访问地址: 0x%08X\n", addr);
        //打印pc
        printf("[BUS FATAL] 无效访问地址: 0x%08X, PC: 0x%08X\n", addr, cpu.pc);
        //打印寄存器的值
        printf("[BUS FATAL] 无效访问地址: 0x%08X, PC: 0x%08X\n", addr, cpu.pc);
        for (int i = 0; i < 32; i++) {
            printf("[BUS FATAL] r[%d]: 0x%08x\n", i, cpu.r[i]);
        }
        return -6;
    }
}

// =================================================================
// 4. 中断检查和处理函数 (已修正)
// =================================================================
// =================================================================
// 4. 中断检查和处理函数 (已修正)
// =================================================================
//增加定时器变量
static uint64_t timer_tick = 0;
void check_and_handle_interrupts() {
    // 1. 检查全局中断是否开启
    //如果mscratch为0，说明中断栈未初始化，不处理中断
    //如果mstatus值不为零打印mstatus
    if (!(cpu.csr.mstatus & MSTATUS_MIE) || cpu.csr.mscratch == 0) {
        //打印mstatus
        //printf("[DEBUG] mstatus: 0x%08x\n", cpu.csr.mstatus);
        return;
    }

    // 2. 原子地计算出所有被使能且挂起的中断
    uint32_t pending_interrupts = cpu.csr.mip & cpu.csr.mie;

    // 3. 按优先级顺序检查，并只处理一个
    // 优先级: 软件中断 (MSIP) > 定时器中断 (MTIP) > 外部中断 (MEIP)

    // 检查软件中断
    if (pending_interrupts & MIE_MSIE) {
        // 在真实硬件中，通常通过写CLINT的MSIP寄存器来清除中断
        // 这里我们简化处理，直接清除mip中的挂起位
        cpu.csr.mip &= ~MIE_MSIE;
        // 触发中断，is_interrupt = true
        rv32_trap(&cpu, IRQ_M_SOFT, 0, true);
        return; // 处理完一个就返回，本次时钟周期不再处理其他中断
    }

    // 检查定时器中断
    if (pending_interrupts & MIE_MTIE) {
        timer_tick++;
        // 检查是否到了下一个时间比较点
        if (timer_tick >= 10000000) {
            // 同样，在真实硬件中由CLINT逻辑清除
            cpu.csr.mip &= ~MIE_MTIE;
            // printf("[SIM-DEBUG] Timer interrupt detected! Current SP (cpu.r[2]) = 0x%08x\n", cpu.r[2]);
            // 触发中断
            timer_tick = 0;
            rv32_trap(&cpu, IRQ_M_TIMER, 0, true);
            return;
        }   
    }

    // 检查外部中断 (PLIC)
    // 外部中断比较特殊，需要PLIC确认有更高优先级的中断
    const size_t context_id = 0;
    if ((pending_interrupts & MIE_MEIE) && plic_has_pending_irq(&plic, context_id)) {
        // 对于PLIC，中断的确认和清除通常在PLIC的claim/complete流程中
        // 这里我们只负责触发
        rv32_trap(&cpu, IRQ_M_EXT, 0, true);
        return;
    }
}

// =================================================================
// 5. 加载二进制文件函数 (保持不变)
// =================================================================
bool load_binary(const char* filename, uint32_t addr) {
    std::ifstream file(filename, std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
        std::cerr << "Failed to open file: " << filename << std::endl;
        return false;
    }
    size_t size = file.tellg();
    file.seekg(0, std::ios::beg);
    std::vector<uint8_t> buffer(size);
    file.read(reinterpret_cast<char*>(buffer.data()), size);
    
    for (size_t i = 0; i < size; i++) {
        uint8_t data = buffer[i];
        ram_access(&ram, (addr - RESET_VEC) + i, &data, true, 1);
    }
    return true;
}

// =================================================================
// 6. 主函数 (已修正)
// =================================================================
int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::cerr << "Usage: " << argv[0] << " <os.bin>" << std::endl;
        return 1;
    }

    // 修正点 1: 调整初始化顺序，先初始化CPU
    std::cout << "Initializing CPU..." << std::endl;
    rv32_init(&cpu, nullptr, system_bus_access);
    
    std::cout << "Initializing hardware peripherals..." << std::endl;
    ram_init(&ram, RAM_SIZE);
    uart_init(&uart, UART_ADDR, [](){ plic_trigger_irq(&plic, 10); }); // UART0_IRQ is 10
    clint_init(&clint, CLINT_ADDR, &cpu);
    plic_init(&plic, PLIC_ADDR, 128, 1, [](){ check_and_handle_interrupts(); });

    std::cout << "Loading OS image: " << argv[1] << std::endl;
    if (!load_binary(argv[1], RESET_VEC)) {
        return 1;
    }

    std::cout << "Starting emulator..." << std::endl;
    uint64_t instruction_count = 0; // 用于计数，避免输出过多
    // 修正点 2: 简化主循环逻辑
    while (cpu.running) {
        // 驱动硬件时钟
        clint_tick(&clint);
        uart_tick(&uart); // 修正点 3: 添加UART时钟滴答，这对printf至关重要

        // --- 调试代码开始 ---
        // 每隔一定数量的指令，打印一次状态
        // if (instruction_count % 100000 == 0) {
        //     std::cout << "Debug: PC = 0x" << std::hex << cpu.pc 
        //               << ", mstatus = 0x" << cpu.csr.mstatus 
        //               << ", mcause = 0x" << cpu.csr.mcause << std::dec << std::endl;
        // }
        instruction_count++;
        // --- 调试代码结束 ---
        // 执行一条CPU指令
        int res = rv32_step(&cpu);
        if (res != 0 && res != -3) {
            std::cerr << "Execution error: " << res << std::endl;
            break;
        }

        uint32_t pc_before = cpu.pc;
        uint32_t a0_before = cpu.r[10];
        // 打印PC和A0的变化
        //printf("[STEP-DEBUG] PC: 0x%08x | A0: 0x%08x -> 0x%08x\n",
           //pc_before, a0_before, cpu.r[10]);
        // 在每条指令后检查并处理中断
        check_and_handle_interrupts();
    }

    std::cout << "Emulator stopped." << std::endl;
    return 0;
}