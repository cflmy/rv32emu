
// plic.cpp
#include "plic.h"
#include <cstring>
#include <algorithm>

// PLIC 寄存器偏移定义（符合 RISC-V PLIC 规范）
#define PLIC_PRIORITY_OFFSET    0x000000  // 中断优先级寄存器偏移（每个IRQ 4字节）
#define PLIC_PENDING_OFFSET     0x001000  // 中断挂起寄存器偏移（每32个IRQ 4字节）
#define PLIC_ENABLE_OFFSET      0x002000  // 中断使能寄存器偏移（每个上下文0x80字节）
#define PLIC_CONTEXT_OFFSET     0x200000  // 上下文寄存器偏移（每个上下文0x1000字节）
#define PLIC_THRESHOLD_OFFSET   0x00      // 中断阈值寄存器偏移（上下文内）
#define PLIC_CLAIM_COMPLETE_OFFSET 0x04   // 中断认领/完成寄存器偏移（上下文内）

// 辅助函数：计算寄存器对应的IRQ编号
static size_t plic_get_irq_from_addr(uint32_t offset, uint32_t reg_base, uint32_t reg_stride)
{
    return (offset - reg_base) / 4;
}

// 初始化PLIC
void plic_init(PLIC* plic, uint32_t base_addr, size_t num_irqs, size_t num_contexts, 
              std::function<void()> irq_callback)
{
    if (!plic || num_irqs == 0 || num_contexts == 0) {
        return;
    }

    // 初始化PLIC基础参数
    plic->base_addr = base_addr;
    plic->num_irqs = num_irqs;
    plic->num_contexts = num_contexts;
    plic->irq_callback = irq_callback;
    
    // 初始化优先级、挂起向量（IRQ编号从1开始，0为无效中断）
    plic->priorities.resize(num_irqs + 1, 0);  // +1 因为IRQ从1开始
    plic->pending.resize(num_irqs + 1, false);
    
    // 初始化每个CPU核心的上下文
    plic->contexts.resize(num_contexts);
    for (size_t i = 0; i < num_contexts; i++) {
        plic->contexts[i].enable.resize(num_irqs + 1, false);
        plic->contexts[i].threshold = 0;
        plic->contexts[i].claim = 0;
    }
}

// PLIC 总线访问处理（对接系统总线）
int plic_bus_access(PLIC* plic, uint32_t addr, uint8_t* data, bool write, uint32_t size)
{
    if (!plic || !data) {
        return -1; // 无效参数
    }

    // 计算相对于PLIC基地址的偏移
    uint32_t offset = addr - plic->base_addr;
    // 仅支持4字节访问（PLIC寄存器均为32位）
    if (size != 4) {
        return -2;
    }

    uint32_t reg_val = 0;
    size_t irq_num = 0;

    // 写操作：先读取输入数据为32位
    if (write) {
        memcpy(&reg_val, data, 4);
    }

    // 根据偏移地址分发处理各个PLIC寄存器
    if (offset >= PLIC_PRIORITY_OFFSET && offset < PLIC_PENDING_OFFSET) {
        // 中断优先级寄存器访问（每个IRQ对应一个4字节寄存器）
        irq_num = plic_get_irq_from_addr(offset, PLIC_PRIORITY_OFFSET, 4);
        if (irq_num == 0 || irq_num > plic->num_irqs) {
            return -1; // IRQ编号越界
        }

        if (write) {
            // 写优先级：仅低3位有效（PLIC通常支持0-7优先级）
            plic->priorities[irq_num] = reg_val & 0x7;
        } else {
            // 读优先级
            reg_val = plic->priorities[irq_num];
            memcpy(data, &reg_val, 4);
        }
    } else if (offset >= PLIC_PENDING_OFFSET && offset < PLIC_ENABLE_OFFSET) {
        // 中断挂起寄存器访问（只读，每32个IRQ对应一个4字节寄存器）
        if (write) {
            return -1; // 挂起寄存器只读
        }

        reg_val = 0;
        size_t base_irq = ((offset - PLIC_PENDING_OFFSET) / 4) * 32 + 1; // +1 因为IRQ从1开始
        // 遍历该寄存器对应的32个IRQ，设置挂起标志
        for (size_t i = 0; i < 32; i++) {
            if (base_irq + i > plic->num_irqs) {
                break;
            }
            if (plic->pending[base_irq + i]) {
                reg_val |= (1 << i);
            }
        }
        memcpy(data, &reg_val, 4);
    } else if (offset >= PLIC_ENABLE_OFFSET && offset < PLIC_CONTEXT_OFFSET) {
        // 中断使能寄存器访问（每个上下文0x80字节，每32个IRQ对应一个4字节寄存器）
        size_t context_id = (offset - PLIC_ENABLE_OFFSET) / 0x80;
        if (context_id >= plic->num_contexts) {
            return -1; // 上下文ID越界
        }
        
        irq_num = ((offset - PLIC_ENABLE_OFFSET) % 0x80 / 4) * 32 + 1; // +1 因为IRQ从1开始
        if (irq_num > plic->num_irqs) {
            return -1; // IRQ编号越界
        }

        if (write) {
            // 写使能寄存器：按位设置对应IRQ的使能状态
            for (size_t i = 0; i < 32; i++) {
                if (irq_num + i > plic->num_irqs) {
                    break;
                }
                plic->contexts[context_id].enable[irq_num + i] = (reg_val & (1 << i)) ? true : false;
            }
        } else {
            // 读使能寄存器
            reg_val = 0;
            for (size_t i = 0; i < 32; i++) {
                if (irq_num + i > plic->num_irqs) {
                    break;
                }
                if (plic->contexts[context_id].enable[irq_num + i]) {
                    reg_val |= (1 << i);
                }
            }
            memcpy(data, &reg_val, 4);
        }
    } else if (offset >= PLIC_CONTEXT_OFFSET) {
        // 上下文寄存器访问（阈值、认领/完成）
        size_t context_id = (offset - PLIC_CONTEXT_OFFSET) / 0x1000;
        if (context_id >= plic->num_contexts) {
            return -1; // 上下文ID越界
        }
        
        uint32_t context_offset = (offset - PLIC_CONTEXT_OFFSET) % 0x1000;
        
        if (context_offset == PLIC_THRESHOLD_OFFSET) {
            // 中断阈值寄存器访问
            if (write) {
                // 写阈值：仅低3位有效
                plic->contexts[context_id].threshold = reg_val & 0x7;
            } else {
                // 读阈值
                reg_val = plic->contexts[context_id].threshold;
                memcpy(data, &reg_val, 4);
            }
        } else if (context_offset == PLIC_CLAIM_COMPLETE_OFFSET) {
            // 中断认领/完成寄存器访问
            if (write) {
                // 写操作：完成中断处理（irq_num为写入的IRQ编号）
                plic_complete_irq(plic, context_id, reg_val);
            } else {
                // 读操作：认领最高优先级中断
                reg_val = plic_claim_irq(plic, context_id);
                memcpy(data, &reg_val, 4);
            }
        } else {
            return -1; // 无效偏移地址
        }
    } else {
        return -1; // 无效偏移地址
    }

    return 0; // 访问成功
}

// 触发指定编号的中断
void plic_trigger_irq(PLIC* plic, size_t irq_num)
{
    if (!plic || irq_num == 0 || irq_num > plic->num_irqs) {
        return; // 无效IRQ（0为保留，超出范围也无效）
    }

    // 设置中断挂起标志
    plic->pending[irq_num] = true;

    // 触发中断回调，通知CPU检查中断
    if (plic->irq_callback) {
        plic->irq_callback();
    }
}

// 认领指定上下文的最高优先级中断
uint32_t plic_claim_irq(PLIC* plic, size_t context_id)
{
    if (!plic || context_id >= plic->num_contexts) {
        return 0;
    }

    size_t highest_prio_irq = 0;
    uint32_t highest_prio = 0;

    // 遍历所有IRQ，查找最高优先级（优先级>阈值、已挂起、已使能）
    for (size_t i = 1; i <= plic->num_irqs; i++) {
        if (plic->pending[i] && plic->contexts[context_id].enable[i]) {
            uint32_t prio = plic->priorities[i];
            if (prio > plic->contexts[context_id].threshold && prio > highest_prio) {
                highest_prio = prio;
                highest_prio_irq = i;
            }
        }
    }

    // 若找到有效中断，记录认领编号并清除挂起标志
    if (highest_prio_irq != 0) {
        plic->contexts[context_id].claim = highest_prio_irq;
        plic->pending[highest_prio_irq] = false; // 认领后清除挂起
        return highest_prio_irq;
    }

    return 0; // 无有效中断
}

// 完成指定上下文的中断处理
void plic_complete_irq(PLIC* plic, size_t context_id, uint32_t irq_num)
{
    if (!plic || context_id >= plic->num_contexts || irq_num == 0 || irq_num > plic->num_irqs) {
        return;
    }

    // 重置认领寄存器，标记中断处理完成
    if (plic->contexts[context_id].claim == irq_num) {
        plic->contexts[context_id].claim = 0;
    }
}

// 检查指定上下文是否有未处理的中断
bool plic_has_pending_irq(PLIC* plic, size_t context_id)
{
    if (!plic || context_id >= plic->num_contexts) {
        return false;
    }

    // 检查是否有满足条件的中断
    for (size_t i = 1; i <= plic->num_irqs; i++) {
        if (plic->pending[i] && plic->contexts[context_id].enable[i] && 
            plic->priorities[i] > plic->contexts[context_id].threshold) {
            return true;
        }
    }

    return false;
}