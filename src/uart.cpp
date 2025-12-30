#include "uart.h"
#include <cstdio>
#include <cstring>

// --- 时序模拟常量 ---
// 定义发送一个字符所需的CPU周期数。这个值需要根据你的模拟器速度和期望的波特率来调整。
// 1000是一个比较合理的初始值。
const int CYCLES_PER_CHAR = 1000;
static int tick_count = 0;
/**
 * @brief 初始化16550 UART设备
 * @param uart UART设备结构体指针
 * @param base_addr UART在内存映射中的基地址
 * @param irq_callback 中断触发时的回调函数
 */
void uart_init(UART* uart, uint32_t base_addr, std::function<void()> irq_callback)
{
    if (!uart) {
        return;
    }

    // 初始化基地址
    uart->base_addr = base_addr;
    // 16550寄存器默认值
    uart->rbr = 0;
    uart->thr = 0;
    uart->ier = 0;
    uart->lcr = 0;
    uart->divisor = 0x0003; // 默认波特率除数
    // 线路状态初始化：THR空（可发送）
    uart->lsr = UART_LSR_THRE | UART_LSR_TEMT;
    // 缓冲状态
    uart->rx_ready = false;
    uart->tx_ready = true;
    uart->irq_enabled = false;
    // 绑定中断回调
    uart->irq_callback = irq_callback;
    
    // 初始化时序模拟变量
    uart->tx_busy_cycles = 0;

    // 仅保留一条初始化信息
    printf("[SIM] UART 16550 initialized at 0x%08X\n", base_addr);
}

/**
 * @brief UART时钟滴答函数，用于模拟发送时序
 * @param uart UART设备结构体指针
 * @note 此函数必须在模拟器的主循环中被**每个CPU周期调用一次**
 */
void uart_tick(UART* uart) {
    if (!uart || uart->tx_busy_cycles <= 0) {
        return;
    }

    uart->tx_busy_cycles--;
    tick_count++;

    // 每10000个周期打印一次，避免刷屏
    if (tick_count % 1000 == 0) {
        //printf("[UART TICK] tx_busy_cycles = %d\n", uart->tx_busy_cycles);
    }

    if (uart->tx_busy_cycles == 0) {
        //printf("[UART TICK] Sending complete! Calling uart_transmit.\n"); // 添加这句
        uart_transmit(uart);
    }
}


/**
 * @brief 处理对UART寄存器的内存映射访问
 * @param uart UART设备结构体指针
 * @param addr 访问的地址
 * @param data 用于写入或读取数据的缓冲区
 * @param write 是否为写操作
 * @param size 访问的数据大小（字节）
 * @return 0 表示成功, -1 表示失败
 */
/**
 * @brief 处理对UART寄存器的内存映射访问 (已修正逻辑错误)
 * @param uart UART设备结构体指针
 * @param addr 访问的地址 (UART内部偏移量)
 * @param data 用于写入或读取数据的缓冲区
 * @param write 是否为写操作
 * @param size 访问的数据大小（字节）
 * @return 0 表示成功, -1 表示失败
 */
int uart_bus_access(UART* uart, uint32_t addr, uint8_t* data, bool write, uint32_t size)
{
    if (!uart || !data || size != 1) {
        return -1;
    }

    // addr 已经是 uart_bus_access 内部的偏移量
    uint32_t offset = addr;
    uint8_t reg_val = 0;

    if (write) {
        reg_val = data[0];
        switch (offset) {
            case UART_RBR_THR_DLL:
                if (uart->lcr & UART_LCR_DLAB) {
                    uart->divisor = (uart->divisor & 0xFF00) | reg_val;
                } else {
                    // 写THR（发送保持寄存器）
                    if (uart->tx_ready) {
                        uart->thr = reg_val;
                        uart->tx_ready = false;
                        uart->lsr &= ~UART_LSR_THRE; // 标记THR为忙
                        // 启动发送时序
                        uart->tx_busy_cycles = CYCLES_PER_CHAR;
                    }
                }
                break; // 确保 break

            case UART_IER_DLM:
                if (uart->lcr & UART_LCR_DLAB) {
                    uart->divisor = (uart->divisor & 0x00FF) | (reg_val << 8);
                } else {
                    uart->ier = reg_val;
                    uart->irq_enabled = (reg_val != 0);
                }
                break; // !!! 核心修复：添加缺失的 break !!!

            case UART_LCR:
                uart->lcr = reg_val;
                break; // 确保 break

            case UART_MCR:
                // 即使不实现，也明确写出，避免意外的 fall-through
                break;

            case UART_SCR:
                // 暂存寄存器，可写
                // 即使不实现，也明确写出
                break;
            
            // 以下为只读寄存器，忽略写操作
            case UART_IIR_FCR:
            case UART_LSR:
            case UART_MSR:
            default:
                // 忽略对只读或无效寄存器的写操作
                break;
        }
    } else { // Read operation
        switch (offset) {
            case UART_RBR_THR_DLL:
                if (uart->lcr & UART_LCR_DLAB) {
                    reg_val = uart->divisor & 0xFF;
                } else {
                    reg_val = uart->rbr;
                    if (uart->rx_ready) {
                        uart->rx_ready = false;
                        uart->lsr &= ~UART_LSR_DR;
                    }
                }
                break;

            case UART_IER_DLM:
                if (uart->lcr & UART_LCR_DLAB) {
                    reg_val = (uart->divisor >> 8) & 0xFF;
                } else {
                    reg_val = uart->ier;
                }
                break;

            case UART_IIR_FCR:
                reg_val = 0x01; // 无中断挂起
                break;

            case UART_LCR:
                reg_val = uart->lcr;
                break;

            case UART_LSR:
                reg_val = uart->lsr;
                break;

            case UART_MSR:
                reg_val = 0; // 未实现
                break;
            
            case UART_SCR:
                reg_val = 0; // 未实现
                break;

            default:
                reg_val = 0; // 无效地址返回0
                break;
        }
        data[0] = reg_val;
    }

    return 0;
}

/**
 * @brief 模拟UART接收一个字符（例如，来自用户输入）
 * @param uart UART设备结构体指针
 * @param data 接收到的字符
 */
void uart_receive(UART* uart, uint8_t data)
{
    if (!uart || uart->rx_ready) {
        return; // 接收缓冲区已满，丢弃数据
    }

    uart->rbr = data;
    uart->rx_ready = true;
    uart->lsr |= UART_LSR_DR;

    // 触发接收中断
    if (uart->irq_enabled && (uart->ier & UART_IER_RX_IRQ) && uart->irq_callback) {
        uart->irq_callback();
    }
}

/**
 * @brief 完成UART字符的发送（由uart_tick在发送时序结束后调用）
 * @param uart UART设备结构体指针
 * @return 发送的字符
 */
uint8_t uart_transmit(UART* uart)
{
    if (!uart || uart->tx_ready) {
        return 0;
    }

    uint8_t tx_data = uart->thr;
    uart->tx_ready = true;
    // 更新LSR：THR空、发送器空
    uart->lsr |= UART_LSR_THRE | UART_LSR_TEMT;

    // --- 最终输出 ---
    // 直接将字符打印到控制台，这是操作系统printf的最终去向
    //printf("[UART] 发送字符: %c (0x%02X)\n", tx_data, tx_data);
    putchar(tx_data);
    fflush(stdout); // 确保字符被立即输出

    // 触发发送完成中断
    if (uart->irq_enabled && (uart->ier & UART_IER_TX_IRQ) && uart->irq_callback) {
        uart->irq_callback();
    }

    return tx_data;
}