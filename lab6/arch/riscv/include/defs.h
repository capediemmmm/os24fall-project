#ifndef _DEFS_H
#define _DEFS_H

#include "types.h"
#include <stdint.h>

#define csr_read(csr)                       \
({                                          \
    register uint64 __v;                    \
    /* implemented */                       \
    /* 1. 将 csr 的值读入寄存器 __v */       \
    /* 2. 将 __v 放入寄存器 a0 */            \
    asm volatile ("csrr %0, " #csr          \ 
                    : "=r" (__v)            \
                    : : "memory");          \
    __v;                                    \
})

#define csr_write(csr, val)                         \
({                                                  \
    uint64 __v = (uint64)(val);                     \
    asm volatile ("csrw " #csr ", %0"               \
                    : : "r" (__v)                   \
                    : "memory");                    \
})

#define PHY_START 0x0000000080000000
#define PHY_SIZE 128 * 1024 * 1024 // 128 MiB，QEMU 默认内存大小
#define PHY_END (PHY_START + PHY_SIZE)

#define PGSIZE 0x1000 // 4 KiB
#define PGROUNDUP(addr) ((addr + PGSIZE - 1) & (~(PGSIZE - 1)))
#define PGROUNDDOWN(addr) (addr & (~(PGSIZE - 1)))

#define OPENSBI_SIZE (0x200000)

#define VM_START (0xffffffe000000000)
#define VM_END (0xffffffff00000000)
#define VM_SIZE (VM_END - VM_START)

#define PA2VA_OFFSET (VM_START - PHY_START)

#define USER_START (0x0000000000000000) // user space start virtual address
#define USER_END (0x0000004000000000) // user space end virtual address

struct pt_regs {
    uint64_t x0;
    uint64_t x1;
    uint64_t x3;
    uint64_t x4;
    uint64_t x6;
    uint64_t x7;
    uint64_t x8;
    uint64_t x9;
    uint64_t x10;   // a0
    uint64_t x11;
    uint64_t x12;
    uint64_t x13;
    uint64_t x14;
    uint64_t x15;
    uint64_t x16;
    uint64_t x17;   // a7
    uint64_t x18;
    uint64_t x19;
    uint64_t x20;
    uint64_t x21;
    uint64_t x22;
    uint64_t x23;
    uint64_t x24;
    uint64_t x25;
    uint64_t x26;
    uint64_t x27;
    uint64_t x28;
    uint64_t x29;
    uint64_t x30;
    uint64_t x31;
    uint64_t sepc;
    uint64_t sscratch;
    uint64_t x5;   // t0
    uint64_t x2;   // sp
    // 根据需要添加更多寄存器
};


#endif
