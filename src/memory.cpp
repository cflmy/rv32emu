#include "memory.h"
#include <cstring>
#include <cstdlib>

// 初始化内存模块
void ram_init(RAM* ram, uint32_t size) {
    if (!ram || size == 0) {
        return;
    }

    // 初始化RAM结构体
    ram->size = size;
    // 分配内存缓冲区（使用malloc兼容C++，也可替换为new[]）
    ram->data = (uint8_t*)malloc(size * sizeof(uint8_t));
    if (ram->data != nullptr) {
        // 内存缓冲区初始化为0
        memset(ram->data, 0, size);
        ram->initialized = true;
    } else {
        ram->initialized = false;
        ram->size = 0;
    }
}

// 内存总线访问接口
int ram_access(RAM* ram, uint32_t addr, uint8_t* data, bool write, uint32_t size) {
    // 合法性前置检查
    if (!ram || !ram->initialized || !data) {
        return -1;
    }
    // 检查地址越界（addr + size 不能超过内存总大小）
    if (addr + size > ram->size) {
        return -1;
    }
    // 检查支持的数据大小（仅支持1/2/4字节，符合RV32规范）
    if (size != 1 && size != 2 && size != 4) {
        return -2;
    }

    // 写操作处理
    if (write) {
        switch (size) {
            case 1: // 字节写
                ram->data[addr] = data[0];
                break;
            case 2: // 半字写（直接拷贝2字节，对齐由上层RV32核心保证）
                memcpy(&ram->data[addr], data, 2);
                break;
            case 4: // 字写（直接拷贝4字节，对齐由上层RV32核心保证）
                memcpy(&ram->data[addr], data, 4);
                break;
            default:
                return -2;
        }
    }
    // 读操作处理
    else {
        switch (size) {
            case 1: // 字节读
                data[0] = ram->data[addr];
                break;
            case 2: // 半字读
                memcpy(data, &ram->data[addr], 2);
                break;
            case 4: // 字读
                memcpy(data, &ram->data[addr], 4);
                break;
            default:
                return -2;
        }
    }

    return 0; // 访问成功
}

// 销毁内存模块
void ram_destroy(RAM* ram) {
    if (!ram) {
        return;
    }

    // 释放内存缓冲区
    if (ram->data != nullptr) {
        free(ram->data); // 与malloc对应释放，若使用new[]需替换为delete[]
        ram->data = nullptr;
    }

    // 重置结构体状态
    ram->size = 0;
    ram->initialized = false;
}