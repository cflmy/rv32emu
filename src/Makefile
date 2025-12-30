# **************************
# 基础配置
# **************************
# 编译器选择（使用g++，因代码依赖C++11特性：std::function、std::vector等）
CXX = g++
# 编译选项：
# -Wall：开启所有警告信息
# -g：生成调试信息，支持GDB调试
# -std=c++11：启用C++11标准（兼容std::function等特性）
# -O0：关闭优化（方便调试，如需性能优化可改为-O2）
CXXFLAGS = -Wall -g -std=c++11 -O0

# 可执行文件名称
TARGET = emu

# **************************
# 源文件与目标文件配置
# **************************
# 所有.cpp源文件列表（与前文文件结构一一对应）
SRCS = emu.cpp \
       rv32.cpp \
       uart.cpp \
       clint.cpp \
       plic.cpp \
       memory.cpp

# 自动推导目标文件（将所有.cpp替换为.o）
OBJS = $(SRCS:.cpp=.o)

# **************************
# 编译规则
# **************************
# 默认目标：生成可执行文件
all: $(TARGET)

# 生成可执行文件：链接所有目标文件
$(TARGET): $(OBJS)
	$(CXX) $(CXXFLAGS) -o $(TARGET) $(OBJS)

# 生成单个目标文件：每个.o依赖对应的.cpp和所有头文件
# 注：此处列出所有头文件，确保修改头文件时对应.o会重新编译
emu.o: emu.cpp rv32.h uart.h timer.h plic.h memory.h
	$(CXX) $(CXXFLAGS) -c emu.cpp -o emu.o

rv32.o: rv32.cpp rv32.h
	$(CXX) $(CXXFLAGS) -c rv32.cpp -o rv32.o

uart.o: uart.cpp uart.h
	$(CXX) $(CXXFLAGS) -c uart.cpp -o uart.o

timer.o: timer.cpp timer.h
	$(CXX) $(CXXFLAGS) -c timer.cpp -o timer.o

plic.o: plic.cpp plic.h
	$(CXX) $(CXXFLAGS) -c plic.cpp -o plic.o

memory.o: memory.cpp memory.h
	$(CXX) $(CXXFLAGS) -c memory.cpp -o memory.o

# **************************
# 清理规则
# **************************
# 清理所有编译产物（.o文件和可执行文件）
clean:
	rm -f $(OBJS) $(TARGET)

# 伪目标声明（避免与同名文件冲突）
.PHONY: all clean