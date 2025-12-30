#ifndef TIMER_H
#define TIMER_H

#include <cstdint>
#include <functional>

struct Timer {
    uint32_t base_addr;    // 基地址
    uint32_t load;         // 加载值
    uint32_t value;        // 当前值
    bool enabled;          // 使能状态
    bool periodic;         // 周期性
    bool irq_pending;      // 中断挂起
    bool irq_enabled;      // 中断使能

    // 中断回调
    std::function<void()> irq_callback;
};

// 初始化定时器
void timer_init(Timer* timer, uint32_t base_addr, std::function<void()> irq_callback);

// 内存访问处理
int timer_bus_access(Timer* timer, uint32_t addr, uint8_t* data, bool write, uint32_t size);

// 时钟滴答更新
void timer_tick(Timer* timer);

#endif // TIMER_H