#ifndef MEMORY_H
#define MEMORY_H

#include <cstdint>

// 内存结构体定义
struct RAM {
    uint32_t size;       // 内存总大小（字节）
    uint8_t* data;       // 内存数据缓冲区指针
    bool initialized;    // 内存初始化状态标记
};

// 初始化内存模块
// 功能：分配指定大小的内存缓冲区，并初始化为0
// 参数：ram - RAM结构体指针；size - 内存大小（字节，建议为2的幂次）
void ram_init(RAM* ram, uint32_t size);

// 内存总线访问接口（兼容系统总线回调规范）
// 功能：处理对内存的读写请求，进行地址合法性检查
// 参数：
//   ram - RAM结构体指针
//   addr - 访问的内存地址（偏移地址，已在总线层做基地址转换）
//   data - 读写数据缓冲区（读：存储读取结果；写：传入要写入的数据）
//   write - 读写标识（true=写操作，false=读操作）
//   size - 访问数据大小（1/2/4字节，对应RV32的字节/半字/字访问）
// 返回值：0=访问成功；-1=地址越界/内存未初始化；-2=无效数据大小
int ram_access(RAM* ram, uint32_t addr, uint8_t* data, bool write, uint32_t size);

// 销毁内存模块
// 功能：释放内存缓冲区，重置RAM结构体状态，避免内存泄漏
// 参数：ram - RAM结构体指针
void ram_destroy(RAM* ram);

#endif // MEMORY_H