#ifndef PLIC_H
#define PLIC_H
#include <cstring>
#include <cstdint>
#include <vector>
#include <functional>
#include <cstddef>

// PLIC上下文结构（每个CPU核心一个）
struct PLICContext {
    std::vector<bool> enable;      // 中断使能
    uint32_t threshold;            // 中断阈值
    uint32_t claim;                // 最后认领的中断
};

struct PLIC {
    uint32_t base_addr;               // 基地址
    size_t num_irqs;                  // 中断总数
    size_t num_contexts;              // 上下文数量（CPU核心数）
    std::vector<uint32_t> priorities; // 中断优先级
    std::vector<bool> pending;        // 中断挂起
    
    // 每个CPU核心的上下文
    std::vector<PLICContext> contexts;
    
    // 中断触发回调
    std::function<void()> irq_callback;
};

// 初始化PLIC
void plic_init(PLIC* plic, uint32_t base_addr, size_t num_irqs, size_t num_contexts, 
              std::function<void()> irq_callback);

// 内存访问处理
int plic_bus_access(PLIC* plic, uint32_t addr, uint8_t* data, bool write, uint32_t size);

// 触发中断
void plic_trigger_irq(PLIC* plic, size_t irq_num);

// 处理中断
uint32_t plic_claim_irq(PLIC* plic, size_t context_id);

// 完成中断处理
void plic_complete_irq(PLIC* plic, size_t context_id, uint32_t irq_num);

// 检查是否有未处理的中断
bool plic_has_pending_irq(PLIC* plic, size_t context_id);

#endif // PLIC_H