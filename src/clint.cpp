// clint.cpp
#include "clint.h"
#include <cstring>
#include <cstdio>
// 确保在 rv32.h 或其他公共头文件中定义了这些宏
#ifndef MIP_MTIP
#define MIP_MTIP (1 << 7) // Machine Timer Interrupt Pending
#endif
// 定义MSIP寄存器区域的偏移量
#define CLINT_MSIP_OFFSET 0x0
// 初始化CLINT
void clint_init(CLINT* clint, uint32_t base_addr, RV32* cpu) {
    if (!clint || !cpu) {
        return;
    }
    clint->base_addr = base_addr;
    clint->cpu = cpu;
    clint->mtime = 0;
    clint->mtimecmp = 0; // 根据RISC-V规范，mtimecmp在复位时是未定义的，但通常设为0
}
static uint32_t _tick = 0;
// CLINT 总线访问处理
// CLINT 总线访问处理
int clint_bus_access(CLINT* clint, uint32_t addr, uint8_t* data, bool write, uint32_t size) {
    if (!clint || !data) {
        return -1;
    }

    uint32_t offset = addr - clint->base_addr;

    // 我们的模拟器是32位的，所以只支持4字节的访问
    if (size != 4) {
        // 返回错误码，表示不支持的访问大小
        return -2;
    }

     // ==================== 新增部分：处理 MSIP 寄存器 ====================
    // MSIP寄存器区域通常在 0x0 到 0xFFC
    if (offset >= CLINT_MSIP_OFFSET && offset < 0x1000) {
        // 每个hart的MSIP寄存器占4字节
        uint32_t hart_id = offset / 4;

        // 我们的模拟器通常只模拟一个hart (hart 0)
        if (hart_id == 0) {
            if (write) {
                uint32_t value;
                memcpy(&value, data, 4);
                
                // 根据写入的值设置或清除挂起位
                // 写入非零值 -> 置位
                // 写入零 -> 清零
                if (value != 0) {
                    clint->msip_pending |= (1 << hart_id);
                } else {
                    clint->msip_pending &= ~(1 << hart_id);
                }

                // 立即检查并设置CPU的中断
                // 这是一个简化的实现，在真实硬件中，中断信号会异步传递
                clint_tick(clint); 
                return 0;
            } else {
                // 读取操作：返回挂起状态
                uint32_t value = (clint->msip_pending & (1 << hart_id)) ? 1 : 0;
                memcpy(data, &value, 4);
                return 0;
            }
        }
    }
    // ========================================================

    // 处理 mtime (只读)
    if (offset == CLINT_MTIME_OFFSET) {
        if (write) {
            // mtime 通常是只读的，忽略写入
            return 0;
        } else {
            // 读取低32位
            uint32_t low_bits = static_cast<uint32_t>(clint->mtime & 0xFFFFFFFF);
            memcpy(data, &low_bits, 4);
            return 0;
        }
    }
    // 处理 mtime 的高32位 (只读)
    else if (offset == CLINT_MTIME_OFFSET + 4) {
        if (write) {
            return 0; // 忽略写入
        } else {
            // 读取高32位
            uint32_t high_bits = static_cast<uint32_t>((clint->mtime >> 32) & 0xFFFFFFFF);
            memcpy(data, &high_bits, 4);
            return 0;
        }
    }
    // 处理 mtimecmp (可读写)
    else if (offset == CLINT_MTIMECMP_OFFSET) {
        if (write) {
            // 写入低32位
            uint32_t low_bits;
            memcpy(&low_bits, data, 4);
            clint->mtimecmp = (clint->mtimecmp & 0xFFFFFFFF00000000ULL) | low_bits;
            return 0;
        } else {
            // 读取低32位
            uint32_t low_bits = static_cast<uint32_t>(clint->mtimecmp & 0xFFFFFFFF);
            memcpy(data, &low_bits, 4);
            return 0;
        }
    }
    // 处理 mtimecmp 的高32位 (可读写)
    else if (offset == CLINT_MTIMECMP_OFFSET + 4) {
        if (write) {
            // 写入高32位
            uint32_t high_bits;
            memcpy(&high_bits, data, 4);
            clint->mtimecmp = (clint->mtimecmp & 0x00000000FFFFFFFFULL) | (static_cast<uint64_t>(high_bits) << 32);
            // 写入 mtimecmp 后，需要立即检查是否触发中断
            clint_tick(clint);
            return 0;
        } else {
            // 读取高32位
            uint32_t high_bits = static_cast<uint32_t>((clint->mtimecmp >> 32) & 0xFFFFFFFF);
            memcpy(data, &high_bits, 4);
            return 0;
        }
    }
    // 忽略对其他寄存器（如MSIP）的访问
    else {
        return -1;
    }
}


// CLINT 时钟滴答更新
void clint_tick(CLINT* clint) {
    if (!clint) {
        return;
    }

    // 增加全局时间
    clint->mtime++;

    // 检查是否需要触发中断
    if (clint->mtime >= clint->mtimecmp) {
        // 设置CPU的 mip 寄存器的 MTIP 位
        clint->cpu->csr.mip |= MIP_MTIP;
    } else {
        // 如果时间还没到，清除中断挂起位
        // 注意：这可能不完全符合硬件行为，但对于简单模拟器是可行的
        // 更精确的做法是在写入 mtimecmp 时才检查。
        clint->cpu->csr.mip &= ~MIP_MTIP;
    }

    // ==================== 新增/修改部分：检查软件中断 ====================
    // 检查 hart 0 的软件中断挂起状态
    if (clint->msip_pending & 1) {
        // 设置 mip 中的 MSIP 位
        clint->cpu->csr.mip |= MIP_MSIP;
    } else {
        // 清除 mip 中的 MSIP 位
        clint->cpu->csr.mip &= ~MIP_MSIP;
    }
    // =================================================================
}