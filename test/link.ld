/* RV32模拟器链接脚本 */
MEMORY {
    ram (rxw) : ORIGIN = 0x80000000, LENGTH = 0x1000000  # 16MB RAM（与模拟器一致）
}

SECTIONS {
    .text : {
        *(.text)
    } > ram

    .rodata : {
        *(.rodata)
        . = ALIGN(4);       # 4字节对齐
        BYTE(0);            # 强制添加终止符
    } > ram

    .data : {
        *(.data)
    } > ram

    .bss : {
        *(.bss)
    } > ram
}