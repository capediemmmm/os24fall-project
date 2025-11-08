#include "types.h"
#include "sbi.h"

#define SBI_EXT_DEBUG_CONSOLE 0x4442434e
#define SBI_FID_DEBUG_CONSOLE_READ 1

struct sbiret sbi_debug_console_read(uint64_t num_bytes, uint64_t base_addr_lo, 
                                     uint64_t base_addr_hi) 
{
    return sbi_ecall(0x4442434e, 1, num_bytes, base_addr_lo, base_addr_hi, 0, 0, 0);
}

struct sbiret sbi_ecall(uint64_t ext, uint64_t fid, uint64_t arg0,
			            uint64_t arg1, uint64_t arg2,
			            uint64_t arg3, uint64_t arg4,
			            uint64_t arg5) 
{
    // implemented           
	// struct sbiret ret;
	// __asm__ volatile (
	// 	"mv a7, %[ext]\n"        // 将 ext 放入寄存器 a7
    //     "mv a6, %[fid]\n"        // 将 fid 放入寄存器 a6
    //     "mv a0, %[arg0]\n"        // 将 arg0 放入寄存器 a0
    //     "mv a1, %[arg1]\n"        // 将 arg1 放入寄存器 a1
    //     "mv a2, %[arg2]\n"        // 将 arg2 放入寄存器 a2
    //     "mv a3, %[arg3]\n"        // 将 arg3 放入寄存器 a3
    //     "mv a4, %[arg4]\n"        // 将 arg4 放入寄存器 a4
    //     "mv a5, %[arg5]\n"        // 将 arg5 放入寄存器 a5
    //     "ecall\n"            // 调用 ecall 指令
    //     : "=r" (ret.error), "=r" (ret.value) // 输出操作数
    //     : [ext] "r" (ext), [fid] "r" (fid), [arg0] "r" (arg0), [arg1] "r" (arg1), [arg2] "r" (arg2), [arg3] "r" (arg3), [arg4] "r" (arg4), [arg5] "r" (arg5) // 输入操作数
    //     : "memory"           // 可能影响的内存
	// );

	// return ret;
    struct sbiret ret;
    uint64_t error, value;
    __asm__ volatile (
        "mv a7, %[ext]\n"
        "mv a6, %[fid]\n"
        "mv a0, %[arg0]\n"
        "mv a1, %[arg1]\n"
        "mv a2, %[arg2]\n"
        "mv a3, %[arg3]\n"
        "mv a4, %[arg4]\n"
        "mv a5, %[arg5]\n"
        "ecall\n"
        "mv %[error], a0\n"
        "mv %[value], a1\n"
        : [error] "=r" (error), [value] "=r" (value)
        : [ext] "r" (ext), [fid] "r" (fid),
          [arg0] "r" (arg0), [arg1] "r" (arg1),
          [arg2] "r" (arg2), [arg3] "r" (arg3),
          [arg4] "r" (arg4), [arg5] "r" (arg5)
        : "memory", "a0", "a1", "a2", "a3", "a4", "a5", "a6", "a7"
    );

    ret.error = error;
    ret.value = value;

    return ret;
    // struct sbiret ret;
    // register uint64_t a0 asm("a0") = arg0;
    // register uint64_t a1 asm("a1") = arg1;
    // register uint64_t a2 asm("a2") = arg2;
    // register uint64_t a3 asm("a3") = arg3;
    // register uint64_t a4 asm("a4") = arg4;
    // register uint64_t a5 asm("a5") = arg5;
    // register uint64_t a6 asm("a6") = fid;
    // register uint64_t a7 asm("a7") = ext;

    // asm volatile (
    //     "ecall"
    //     : "+r" (a0), "+r" (a1)
    //     : "r" (a2), "r" (a3), "r" (a4), "r" (a5), "r" (a6), "r" (a7)
    //     : "memory"
    // );

    // ret.error = a0;
    // ret.value = a1;
    // return ret;
}

struct sbiret sbi_debug_console_write_byte(uint8_t byte) {
    return sbi_ecall(0x4442434e, 2, byte, 0, 0, 0, 0, 0);
}

struct sbiret sbi_system_reset(uint32_t reset_type, uint32_t reset_reason) {
    return sbi_ecall(0x53525354, 0, reset_type, reset_reason, 0, 0, 0, 0);
}
