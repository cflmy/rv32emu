// divmod.c
// 提供软件实现的有符号整数除法、取模和乘法函数。

#include <stdint.h>

// Helper function: Compute the absolute value of a 32-bit signed integer
static int32_t abs32(int32_t n) {
    if (n == INT32_MIN) {
        return INT32_MIN; // 特殊情况，-2^31 的绝对值无法用32位有符号整数表示
    }
    return (n < 0) ? -n : n;
}

// __mulsi3: Signed 32-bit multiplication (a * b)
// Implements a simple shift-and-add algorithm.
int32_t __mulsi3(int32_t a, int32_t b) {
    int32_t result = 0;
    int32_t multiplicand = a;
    int32_t multiplier = b;

    // Handle negative multiplier by inverting both operands
    if (multiplier < 0) {
        multiplicand = -multiplicand;
        multiplier = -multiplier;
    }

    while (multiplier > 0) {
        if (multiplier & 1) {
            result += multiplicand;
        }
        multiplicand <<= 1;
        multiplier >>= 1;
    }

    return result;
}


// __divsi3: Signed 32-bit division (a / b)
// Implements a simple repeated subtraction algorithm.
int32_t __divsi3(int32_t a, int32_t b) {
    if (b == 0) {
        return 0; // 除零错误，简单处理
    }
    if (a == INT32_MIN && b == -1) {
        return INT32_MIN; // 溢出错误，简单处理
    }

    int32_t abs_a = abs32(a);
    int32_t abs_b = abs32(b);
    int32_t quotient = 0;

    while (abs_a >= abs_b) {
        abs_a -= abs_b;
        quotient++;
    }

    // Determine the sign of the quotient
    if ((a < 0) ^ (b < 0)) {
        quotient = -quotient;
    }

    return quotient;
}

// __modsi3: Signed 32-bit modulus (a % b)
// Implements a % b = a - (a / b) * b
int32_t __modsi3(int32_t a, int32_t b) {
    if (b == 0) {
        return 0; // 除零错误
    }
    if (a == INT32_MIN && b == -1) {
        return 0; // 溢出情况，a % b 未定义，但通常返回0
    }
    
    int32_t quotient = __divsi3(a, b);
    return a - quotient * b;
}