#include "printk.h"
#include "defs.h"
#include "sbi.h"

// Please do not modify

void test() {
    int i=0;
    while (1) {
        if ((++i) % 500000000 == 0) {
            printk("kernel is running!\n");
            i=0;
        }
    }
    sbi_system_reset(SBI_SRST_RESET_TYPE_SHUTDOWN, SBI_SRST_RESET_REASON_NONE);
    __builtin_unreachable();
}
