#include "types.h"
#include "sbi.h"


struct sbiret sbi_ecall(uint64_t ext, uint64_t fid, uint64_t arg0,
			            uint64_t arg1, uint64_t arg2,
			            uint64_t arg3, uint64_t arg4,
			            uint64_t arg5) 
{
    // implemented           
	struct sbiret ret;
	__asm__ volatile (
		"mv a7, %[ext]\n"        // 将 ext 放入寄存器 a7
        "mv a6, %[fid]\n"        // 将 fid 放入寄存器 a6
        "mv a0, %[arg0]\n"        // 将 arg0 放入寄存器 a0
        "mv a1, %[arg1]\n"        // 将 arg1 放入寄存器 a1
        "mv a2, %[arg2]\n"        // 将 arg2 放入寄存器 a2
        "mv a3, %[arg3]\n"        // 将 arg3 放入寄存器 a3
        "mv a4, %[arg4]\n"        // 将 arg4 放入寄存器 a4
        "mv a5, %[arg5]\n"        // 将 arg5 放入寄存器 a5
        "ecall\n"            // 调用 ecall 指令
        : "=r" (ret.error), "=r" (ret.value) // 输出操作数
        : [ext] "r" (ext), [fid] "r" (fid), [arg0] "r" (arg0), [arg1] "r" (arg1), [arg2] "r" (arg2), [arg3] "r" (arg3), [arg4] "r" (arg4), [arg5] "r" (arg5) // 输入操作数
        : "memory"           // 可能影响的内存
	);

	return ret;
}

struct sbiret sbi_debug_console_write_byte(uint8_t byte) {
    return sbi_ecall(0x4442434e, 2, byte, 0, 0, 0, 0, 0);
}

struct sbiret sbi_system_reset(uint32_t reset_type, uint32_t reset_reason) {
    return sbi_ecall(0x53525354, 0, reset_type, reset_reason, 0, 0, 0, 0);
}
