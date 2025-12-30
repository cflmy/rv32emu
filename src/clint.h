// clint.h
#ifndef CLINT_H
#define CLINT_H

#include <cstdint>
#include "rv32.h" // 需要包含CPU头文件以访问其状态

// CLINT 寄存器偏移（来自 platform.h）
#define CLINT_MSIP_OFFSET        0x0000
#define CLINT_MTIMECMP_OFFSET    0x4000
#define CLINT_MTIME_OFFSET       0xBFF8

struct CLINT {
    uint32_t base_addr;
    RV32* cpu; // 指向CPU实例，以便直接设置中断

    // 寄存器状态
    uint64_t mtime;
    uint64_t mtimecmp;
    uint32_t msip_pending; 
};

// 初始化CLINT
void clint_init(CLINT* clint, uint32_t base_addr, RV32* cpu);

// 内存访问处理
int clint_bus_access(CLINT* clint, uint32_t addr, uint8_t* data, bool write, uint32_t size);

// 时钟滴答更新
void clint_tick(CLINT* clint);

#endif // CLINT_H