#include "defs.h"
#include "clock.h"
#include "printk.h"
#include "proc.h"

void trap_handler(unsigned long scause, unsigned long sepc, unsigned long stval) {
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
        // 如果是异常（scause 的第 63 位为 0），忽略或处理其他异常
        printk("Unhandled trap: scause = %#lx, sepc = %#lx, stval = %#lx\n", scause, sepc, stval);
        while(1);
    }
}