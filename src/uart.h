#ifndef UART_H
#define UART_H

#include <cstdint>
#include <functional>

// 标准16550 UART寄存器偏移（1字节对齐）
#define UART_RBR_THR_DLL 0x00  // 接收缓冲(RBR,只读)/发送保持(THR,只写)/除数锁存低字节(DLL,DLAB=1)
#define UART_IER_DLM     0x01  // 中断使能(IER,读写)/除数锁存高字节(DLM,DLAB=1)
#define UART_IIR_FCR     0x02  // 中断标识(IIR,只读)/FIFO控制(FCR,只写)
#define UART_LCR         0x03  // 线路控制寄存器(读写)
#define UART_MCR         0x04  // 调制解调器控制(读写)
#define UART_LSR         0x05  // 线路状态寄存器(只读)
#define UART_MSR         0x06  // 调制解调器状态(只读)
#define UART_SCR         0x07  // 暂存寄存器(读写)

// LCR（线路控制寄存器）位定义
#define UART_LCR_DLAB    (1 << 7)  // 除数锁存访问位
#define UART_LCR_WLEN8   (3 << 0)  // 8位数据位
#define UART_LCR_STOP1   (0 << 2)  // 1位停止位
#define UART_LCR_PARITY_NONE (0 << 3) // 无校验

// LSR（线路状态寄存器）位定义
#define UART_LSR_DR      (1 << 0)  // 数据就绪（RBR有数据）
#define UART_LSR_THRE    (1 << 5)  // 发送保持寄存器空（可写数据）
#define UART_LSR_TEMT    (1 << 6)  // 发送器空（发送完成）

// IER（中断使能寄存器）位定义
#define UART_IER_RX_IRQ  (1 << 0)  // 接收中断使能
#define UART_IER_TX_IRQ  (1 << 1)  // 发送中断使能

struct UART {
    uint32_t base_addr;  // UART基地址（如0x10000000）
    // 16550核心寄存器
    uint8_t rbr;         // 接收缓冲寄存器（只读）
    uint8_t thr;         // 发送保持寄存器（只写）
    uint8_t ier;         // 中断使能寄存器
    uint8_t lcr;         // 线路控制寄存器
    uint8_t lsr;         // 线路状态寄存器（只读，自动更新）
    uint16_t divisor;    // 波特率除数（DLL+DLM）
    // 缓冲状态
    bool rx_ready;       // 接收就绪（RBR有数据）
    bool tx_ready;       // 发送就绪（THR空）
    bool irq_enabled;    // 全局中断使能
    // 中断回调（关联PLIC）
    std::function<void()> irq_callback;
     // --- 新增：用于模拟发送时序 ---
    int tx_busy_cycles; // 记录发送一个字符还需要多少个CPU周期
};

// 新增：UART时钟滴答函数（每个CPU周期调用）
void uart_tick(UART* uart);



// 初始化16550 UART
void uart_init(UART* uart, uint32_t base_addr, std::function<void()> irq_callback);

// 16550 UART内存映射访问处理
int uart_bus_access(UART* uart, uint32_t addr, uint8_t* data, bool write, uint32_t size);

// 模拟UART接收字符（外部调用，如用户输入）
void uart_receive(UART* uart, uint8_t data);

// 模拟UART发送字符（内部调用，完成发送）
uint8_t uart_transmit(UART* uart);

#endif // UART_H