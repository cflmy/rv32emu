#!/bin/bash
set -euo pipefail  # 开启严格模式，遇到错误立即退出

# 测试脚本：运行RV32模拟器加载不同测试系统
# 支持测试文件路径：../test/XX-XXXX/out/os.bin

# ===================== 配置项 =====================
EMU_PATH="./emu"          # 模拟器可执行文件路径
TEST_ROOT_REL="../test"   # 测试系统根目录（相对脚本的路径）
# ==================================================

# 彩色输出（可选，增强可读性）
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
NC='\033[0m' # 恢复默认颜色

# 打印信息函数
info() {
    echo -e "${GREEN}[INFO]${NC} $1"
}

warn() {
    echo -e "${YELLOW}[WARN]${NC} $1"
}

error() {
    echo -e "${RED}[ERROR]${NC} $1"
    exit 1
}

# ===================== 前置检查 =====================
# 检查模拟器可执行文件是否存在
if [ ! -x "$EMU_PATH" ]; then
    error "模拟器可执行文件不存在或无执行权限：$EMU_PATH"
fi

# 计算测试系统根目录的绝对路径（兼容不同系统，解决readlink兼容性问题）
SCRIPT_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
TEST_ROOT=$(cd "$SCRIPT_DIR/$TEST_ROOT_REL" && pwd 2>/dev/null || echo "$SCRIPT_DIR/$TEST_ROOT_REL")

info "========================================"
info "RV32模拟器测试脚本"
info "========================================"
info "模拟器路径：$EMU_PATH"
info "测试根目录：$TEST_ROOT"
info "========================================"

# ===================== 查找测试系统 =====================
info "可用的测试系统："
echo "---------------------------------------"
test_count=0
declare -a test_dirs_arr  # 用数组存储测试目录，更稳定

# 查找XX-*格式的测试目录（XX为两位数字），并排序
shopt -s nullglob  # 当无匹配项时，glob不返回原始字符串
test_dirs_arr=($(ls -d "$TEST_ROOT"/[0-9][0-9]-* 2>/dev/null | sort))
shopt -u nullglob  # 关闭nullglob

# 遍历并显示测试系统
for test_dir in "${test_dirs_arr[@]}"; do
    if [ -d "$test_dir" ]; then
        test_name=$(basename "$test_dir")
        test_num=${test_name:0:2}  # 提取前两位数字编号
        echo "$test_num: $test_name"
        test_count=$((test_count + 1))
    fi
done

# 无测试系统时退出
if [ $test_count -eq 0 ]; then
    error "未在目录 $TEST_ROOT 中找到XX-*格式的测试系统（例如01-helloRVOS）"
fi

# ===================== 用户输入 =====================
echo "---------------------------------------"
read -p "请输入测试编号（例如01，两位数字）：" test_num

# 验证输入格式（必须是两位数字）
if ! [[ $test_num =~ ^[0-9]{2}$ ]]; then
    error "输入格式错误！请输入两位数字（如01、02）"
fi

# 查找对应的测试目录（精确匹配前两位数字）
target_test_dir=""
for test_dir in "${test_dirs_arr[@]}"; do
    test_name=$(basename "$test_dir")
    if [[ "$test_name" == "${test_num}-"* ]]; then
        target_test_dir=$test_dir
        break  # 找到第一个匹配项即可
    fi
done

# 验证测试目录是否存在
if [ -z "$target_test_dir" ] || [ ! -d "$target_test_dir" ]; then
    error "未找到编号为 $test_num 的测试系统，请检查输入是否正确"
fi

# ===================== 验证二进制文件 =====================
bin_path="$target_test_dir/out/os.bin"
info "找到测试系统：$(basename "$target_test_dir")"
info "二进制文件路径：$bin_path"

if [ ! -f "$bin_path" ]; then
    error "二进制文件不存在！请先编译该测试系统，预期路径：$bin_path"
fi

# ===================== 运行模拟器 =====================
info "========================================"
info "开始运行RV32模拟器，加载测试系统..."
info "========================================"

# 运行模拟器，并传递二进制文件路径作为参数
"$EMU_PATH" "$bin_path"

# 模拟器退出后反馈状态
if [ $? -eq 0 ]; then
    info "========================================"
    info "模拟器正常退出"
    info "========================================"
else
    warn "========================================"
    warn "模拟器异常退出，退出码：$?"
    warn "========================================"
    exit $?
fi