# ============================================================================
# Common part for the Makefile.
# This file will be included by the Makefile of each project.
#
# Features:
# 1. Compiles for RISC-V 32-bit architecture (rv32i_zicsr_zifencei).
# 2. Links against software implementations of division/multiplication
#    functions (__divsi3, __modsi3, __mulsi3) located in a shared 'lib' directory.
# 3. Provides standard targets: all, clean, run, debug, code.
# ============================================================================

# --- Custom Macro Definition (Common part) ---
include ../defines.mk
DEFS +=

# --- Toolchain Configuration ---
CROSS_COMPILE = riscv64-unknown-linux-gnu-
CC = $(CROSS_COMPILE)gcc
AS = $(CROSS_COMPILE)as
LD = $(CROSS_COMPILE)ld
OBJCOPY = $(CROSS_COMPILE)objcopy
OBJDUMP = $(CROSS_COMPILE)objdump

# --- Compilation Flags ---
# -nostdlib: Do not link against the standard library.
# -fno-builtin: Do not use built-in functions like memcpy, memset, etc.
# -g: Generate debug information.
# -Wall: Enable all compiler warnings.
# -march=rv32i_zicsr_zifencei: Target architecture (I + Zicsr + Zifencei extensions).
# -mabi=ilp32: Use the 32-bit integer/long/pointer ABI.
CFLAGS += -nostdlib -fno-builtin -g -Wall
CFLAGS += -march=rv32i_zicsr_zifencei -mabi=ilp32

# --- Emulator Configuration ---
RV32EMU = ../../rv32emu/build/rv32emu
RV32EMU_FLAGS = 

# --- QEMU and GDB Configuration (if used) ---
# QEMU = qemu-system-riscv32
# QFLAGS = -nographic -machine virt
# GDB = $(CROSS_COMPILE)gdb

# --- Utility Commands ---
MKDIR = mkdir -p
RM = rm -rf

# --- Build Output Configuration ---
OUTPUT_PATH = out

# --- Source and Object File Lists ---
# SRCS_ASM & SRCS_C are defined in the Makefile of each individual project.
# They contain the project-specific source files.
OBJS_ASM := $(addprefix ${OUTPUT_PATH}/, $(patsubst %.S, %.o, ${SRCS_ASM}))
OBJS_C   := $(addprefix $(OUTPUT_PATH)/, $(patsubst %.c, %.o, ${SRCS_C}))

# --- Shared Library Configuration ---
# This section handles common source files (like divmod.c) located in a 'lib'
# directory at the project root. This avoids copying files into each subdirectory.
LIB_DIR = ../lib
LIB_SRCS = $(LIB_DIR)/divmod.c
# Convert shared source file paths to object file paths in the output directory.
LIB_OBJS := $(addprefix ${OUTPUT_PATH}/, $(notdir $(patsubst %.c, %.o, ${LIB_SRCS})))

# Combine project-specific and shared object files into a single list.
OBJS = ${OBJS_ASM} ${OBJS_C} ${LIB_OBJS}

# --- Final Targets ---
ELF = ${OUTPUT_PATH}/os.elf
BIN = ${OUTPUT_PATH}/os.bin

# --- Linker Configuration ---
USE_LINKER_SCRIPT ?= true
ifeq (${USE_LINKER_SCRIPT}, true)
LDFLAGS = -T ${OUTPUT_PATH}/os.ld.generated -m elf32lriscv
else
LDFLAGS = -Ttext=0x80000000 -m elf32lriscv
endif

# --- Build Rules ---
.DEFAULT_GOAL := all
all: ${OUTPUT_PATH} ${ELF}

${OUTPUT_PATH}:
	@${MKDIR} $@

# Link the final ELF binary.
# start.o must be the first in the object file list!
${ELF}: ${OBJS}
ifeq (${USE_LINKER_SCRIPT}, true)
	@echo "Generating linker script..."
	${CC} -E -P -x c ${DEFS} ${CFLAGS} os.ld > ${OUTPUT_PATH}/os.ld.generated
endif
	@echo "Linking objects into ${ELF}..."
	${LD} ${LDFLAGS} ${OBJS} -o ${ELF}
	@echo "Generating binary image ${BIN}..."
	${OBJCOPY} -O binary ${ELF} ${BIN}

# Compile C source files from the shared library directory.
# This rule is more specific and will be used for files in ../lib.
${OUTPUT_PATH}/%.o: $(LIB_DIR)/%.c
	@echo "Compiling shared lib file: $<"
	${CC} ${DEFS} ${CFLAGS} -c -o $@ $<

# Compile project-specific C source files.
${OUTPUT_PATH}/%.o : %.c
	@echo "Compiling C file: $<"
	${CC} ${DEFS} ${CFLAGS} -c -o $@ $<

# Compile project-specific assembly source files.
${OUTPUT_PATH}/%.o : %.S
	@echo "Compiling ASM file: $<"
	${CC} ${DEFS} ${CFLAGS} -c -o $@ $<

# --- Phony Targets for Development ---
.PHONY: run
run: all
	@echo "========================================"
	@echo "Running with rv32emu..."
	@echo "----------------------------------------"
	@${RV32EMU} ${RV32EMU_FLAGS} ${ELF}

.PHONY: debug
debug: all
	@echo "========================================"
	@echo "Starting QEMU and GDB for debugging..."
	@echo "Press Ctrl-C and then input 'quit' to exit."
	@echo "----------------------------------------"
	@if [ -z "${QEMU}" ]; then \
		echo "Error: QEMU is not defined. Please set the QEMU variable."; \
		exit 1; \
	fi
	@${QEMU} ${QFLAGS} -kernel ${ELF} -s -S &
	@sleep 1 # Wait for QEMU to start
	@${GDB} ${ELF} -q -x ../gdbinit

.PHONY: code
code: all
	@echo "========================================"
	@echo "Displaying disassembly with source code..."
	@echo "----------------------------------------"
	${OBJDUMP} -S ${ELF} | less

.PHONY: clean
clean:
	@echo "Cleaning build artifacts in ${OUTPUT_PATH}..."
	@${RM} ${OUTPUT_PATH}