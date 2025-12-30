#include "timer.h"
#include <cstring>
#include <cstdint>

// 定时器寄存器偏移定义（内存映射，4字节对齐，符合RV32 32位访问规范）
#define TIMER_LOAD       0x00    // 加载寄存器（写：设置计数初始值；读：返回当前加载值）
#define TIMER_VALUE      0x04    // 当前值寄存器（读：返回当前计数值；写：直接设置当前值）
#define TIMER_CONTROL    0x08    // 控制寄存器（读写：配置定时器使能、周期性、中断使能）
#define TIMER_STATUS     0x0C    // 状态寄存器（读：获取中断挂起状态；写：清除中断挂起）
#define TIMER_CLEAR      0x10    // 中断清除寄存器（写：清除中断挂起，兼容部分硬件规范）

// 控制寄存器位定义（每一位对应一个配置项）
#define TIMER_CTRL_ENABLE    (1 << 0)  // 定时器使能位（1=使能计数，0=禁用计数）
#define TIMER_CTRL_PERIODIC  (1 << 1)  // 周期性模式位（1=周期性计数，0=一次性计数）
#define TIMER_CTRL_IRQ_EN    (1 << 2)  // 中断使能位（1=允许触发中断，0=禁用中断）

// 状态寄存器位定义
#define TIMER_STAT_IRQ_PENDING (1 << 0) // 中断挂起标志（1=有未处理中断，0=无中断）

// 初始化硬件定时器
void timer_init(Timer* timer, uint32_t base_addr, std::function<void()> irq_callback)
{
    // 合法性检查：避免空指针操作
    if (!timer) {
        return;
    }

    // 初始化定时器基础参数
    timer->base_addr = base_addr;
    timer->load = 0;          // 初始加载值为0
    timer->value = 0;         // 初始当前计数值为0
    timer->enabled = false;   // 初始禁用定时器
    timer->periodic = false;  // 初始为一次性模式
    timer->irq_pending = false; // 初始无中断挂起
    timer->irq_enabled = false; // 初始禁用中断
    timer->irq_callback = irq_callback; // 绑定中断回调（关联PLIC）
}

// 定时器总线访问处理（对接系统总线，处理内存映射访问）
int timer_bus_access(Timer* timer, uint32_t addr, uint8_t* data, bool write, uint32_t size)
{
    // 前置合法性检查
    if (!timer || !data) {
        return -1; // 无效参数：返回错误码
    }

    // 计算相对于定时器基地址的偏移量
    uint32_t offset = addr ;
    // 仅支持1/2/4字节访问（兼容RV32的LB/LH/LW/SB/SH/SW指令）
    if (size != 1 && size != 2 && size != 4) {
        return -2; // 无效访问大小：返回错误码
    }

    uint32_t reg_val = 0;
    int ret = 0; // 默认返回成功

    // --------------------------
    // 写操作处理：先读取输入数据为32位
    // --------------------------
    if (write) {
        // 根据访问大小，将输入数据转换为32位寄存器值
        if (size == 1) {
            reg_val = data[0] & 0xFF;
        } else if (size == 2) {
            memcpy(&reg_val, data, 2);
            reg_val &= 0xFFFF;
        } else {
            memcpy(&reg_val, data, 4);
        }

        // 按寄存器偏移分发处理
        switch (offset) {
            case TIMER_LOAD:
                // 写加载寄存器：更新定时器加载值
                timer->load = reg_val;
                // 可选：写LOAD寄存器时，同步更新当前VALUE值（兼容部分硬件规范）
                timer->value = timer->load;
                break;

            case TIMER_VALUE:
                // 写当前值寄存器：直接设置当前计数值
                timer->value = reg_val;
                break;

            case TIMER_CONTROL:
                // 写控制寄存器：解析配置位，更新定时器状态
                timer->enabled = (reg_val & TIMER_CTRL_ENABLE) ? true : false;
                timer->periodic = (reg_val & TIMER_CTRL_PERIODIC) ? true : false;
                timer->irq_enabled = (reg_val & TIMER_CTRL_IRQ_EN) ? true : false;
                break;

            case TIMER_STATUS:
                // 写状态寄存器：通常写1清除中断挂起标志（清0无效）
                if (reg_val & TIMER_STAT_IRQ_PENDING) {
                    timer->irq_pending = false;
                }
                break;

            case TIMER_CLEAR:
                // 写中断清除寄存器：无条件清除中断挂起标志
                timer->irq_pending = false;
                break;

            default:
                // 无效偏移地址（地址越界）
                ret = -1;
                break;
        }
    }
    // --------------------------
    // 读操作处理：读取寄存器值并返回
    // --------------------------
    else {
        // 按寄存器偏移分发处理
        switch (offset) {
            case TIMER_LOAD:
                // 读加载寄存器：返回当前加载值
                reg_val = timer->load;
                break;

            case TIMER_VALUE:
                // 读当前值寄存器：返回当前计数值
                reg_val = timer->value;
                break;

            case TIMER_CONTROL:
                // 读控制寄存器：组装当前配置位
                reg_val = 0;
                if (timer->enabled) {
                    reg_val |= TIMER_CTRL_ENABLE;
                }
                if (timer->periodic) {
                    reg_val |= TIMER_CTRL_PERIODIC;
                }
                if (timer->irq_enabled) {
                    reg_val |= TIMER_CTRL_IRQ_EN;
                }
                break;

            case TIMER_STATUS:
                // 读状态寄存器：返回中断挂起状态
                reg_val = timer->irq_pending ? TIMER_STAT_IRQ_PENDING : 0;
                break;

            case TIMER_CLEAR:
                // 读中断清除寄存器：无实际意义，返回0
                reg_val = 0;
                break;

            default:
                // 无效偏移地址（地址越界）
                ret = -1;
                break;
        }

        // 若操作成功，将寄存器值按访问大小写入输出缓冲区
        if (ret == 0) {
            if (size == 1) {
                data[0] = (uint8_t)(reg_val & 0xFF);
            } else if (size == 2) {
                memcpy(data, &reg_val, 2);
            } else {
                memcpy(data, &reg_val, 4);
            }
        }
    }

    return ret; // 返回操作结果（0=成功，-1=无效参数/越界，-2=无效访问大小）
}

// 定时器时钟滴答更新（核心：模拟硬件计数递减，触发中断）
void timer_tick(Timer* timer)
{
    // 合法性检查：避免空指针操作
    if (!timer) {
        return;
    }

    // 若定时器未使能，直接返回（不执行计数逻辑）
    if (!timer->enabled) {
        return;
    }

    // 计数值递减：仅当当前值大于0时递减（避免uint32_t溢出）
    if (timer->value > 0) {
        timer->value--;
    }

    // 检查是否计数到0（触发定时器事件）
    if (timer->value == 0) {
        // 1. 设置中断挂起标志
        timer->irq_pending = true;

        // 2. 若中断使能，触发中断回调（通知PLIC产生中断）
        if (timer->irq_enabled && timer->irq_callback) {
            timer->irq_callback();
        }

        // 3. 根据定时器模式，处理后续计数逻辑
        if (timer->periodic) {
            // 周期性模式：重新加载初始值，继续计数
            timer->value = timer->load;
        } else {
            // 一次性模式：禁用定时器，停止计数
            timer->enabled = false;
        }
    }
}