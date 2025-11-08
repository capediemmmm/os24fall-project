#include "defs.h"
#include "clock.h"
#include "printk.h"
#include "proc.h"

#define SYS_WRITE    64
#define SYS_GETPID   172

extern long sys_write(unsigned int fd, const char *buf, size_t count);
extern long sys_getpid(void);
void handle_syscall(struct pt_regs *regs);

void trap_handler(uint64_t scause, uint64_t sepc, uint64_t stval, struct pt_regs *regs) {
    // 通过 `scause` 判断trap类型
    // 如果是interrupt 判断是否是timer interrupt
    // 如果是timer interrupt 则打印输出相关信息, 并通过 `clock_set_next_event()` 设置下一次时钟中断
    // `clock_set_next_event()` 见 4.3.4 节
    // 其他interrupt / exception 可以直接忽略

    // YOUR CODE HERE
    // 判断是否是中断（scause 的第 63 位为 1）
    // printk("scause = %#lx, sepc = %#lx, stval = %#lx\n", scause, sepc, stval);  
    if ((scause >> 63) == 1) {
        // 进一步判断具体的中断类型
        unsigned long cause = scause & 0xFF; // 获取 scause 的低 8 位，包含中断类型
        
        switch (cause) {
            // case 4:  // User timer interrupt
            //     printk("[U] User timer interrupt occurred\n");
            //     // 设置下一次时钟中断
            //     clock_set_next_event();
            //     break;
            case 5:  // Supervisor timer interrupt
                // printk("[S] Supervisor timer interrupt occurred\n");
                // 设置下一次时钟中断
                clock_set_next_event();
                do_timer();
                break;
                
            default:
                printk("Unhandled interrupt: scause = %#lx, sepc = %#lx, stval = %#lx\n", scause, sepc, stval);
                break;
        }
    } else {
        uint64_t exception = scause;
        switch (exception) {
            case 8:  // Environment call from U-mode (ECALL)
                handle_syscall(regs);
                break;
            default:
                printk("Unhandled exception: scause = %#lx, sepc = %#lx, stval = %#lx\n", scause, sepc, stval);
                while(1);
        }
    }
}

// 系统调用处理函数
void handle_syscall(struct pt_regs *regs) {
    unsigned long syscall_num = regs->x17; // 系统调用号在 a7 寄存器中
    long ret = 0;
    // 输出所有的regs属性：
    // printk("Register values:\n");
    // printk("x0  = %#lx\n", regs->x0);
    // printk("x1  = %#lx\n", regs->x1);
    // printk("x2  (sp) = %#lx\n", regs->x2);
    // printk("x3  = %#lx\n", regs->x3);
    // printk("x4  = %#lx\n", regs->x4);
    // printk("x5  (t0) = %#lx\n", regs->x5);
    // printk("x6  = %#lx\n", regs->x6);
    // printk("x7  = %#lx\n", regs->x7);
    // printk("x8  = %#lx\n", regs->x8);
    // printk("x9  = %#lx\n", regs->x9);
    // printk("x10 (a0) = %#lx\n", regs->x10);
    // printk("x11 (a1) = %#lx\n", regs->x11);
    // printk("x12 (a2) = %#lx\n", regs->x12);
    // printk("x13 (a3) = %#lx\n", regs->x13);
    // printk("x14 (a4) = %#lx\n", regs->x14);
    // printk("x15 (a5) = %#lx\n", regs->x15);
    // printk("x16 (a6) = %#lx\n", regs->x16);
    // printk("x17 (a7) = %#lx\n", regs->x17);
    // printk("x18 = %#lx\n", regs->x18);
    // printk("x19 = %#lx\n", regs->x19);
    // printk("x20 = %#lx\n", regs->x20);
    // printk("x21 = %#lx\n", regs->x21);
    // printk("x22 = %#lx\n", regs->x22);
    // printk("x23 = %#lx\n", regs->x23);
    // printk("x24 = %#lx\n", regs->x24);
    // printk("x25 = %#lx\n", regs->x25);
    // printk("x26 = %#lx\n", regs->x26);
    // printk("x27 = %#lx\n", regs->x27);
    // printk("x28 = %#lx\n", regs->x28);
    // printk("x29 = %#lx\n", regs->x29);
    // printk("x30 = %#lx\n", regs->x30);
    // printk("x31 = %#lx\n", regs->x31);
    // printk("sepc    = %#lx\n", regs->sepc);

    switch (syscall_num) {
        case SYS_WRITE:
            // 系统调用参数在 a0, a1, a2 中
            ret = sys_write((unsigned int)regs->x10, (const char *)regs->x11, (size_t)regs->x12);
            break;
        case SYS_GETPID:
            ret = sys_getpid();
            break;
        default:
            printk("Unknown syscall: %lu\n", syscall_num);
            while(1);
            ret = -1;
            break;
    }

    regs->x10 = ret; // 系统调用返回值放在 a0 中
}