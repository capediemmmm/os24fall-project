#include "printk.h"
#include "sbi.h"
#include "defs.h"

#define sscratch_value 0x123456

extern void test();

void read_sstatus() {
    uint64 sstatus = csr_read(sstatus);
    printk("sstatus: %lx\n", sstatus);  
}

void write_sscratch() {
    csr_write(sscratch, sscratch_value);
    uint64 read_value = csr_read(sscratch);
    printk("sscratch: %lx\n", read_value);
    if (read_value != sscratch_value) {
        printk("Write sscratch failed\n");
    } 
    else {
        printk("Write sscratch success\n");
    }   
}

void read_sie() {
    uint64 sie = csr_read(sie);
    printk("sie: %lx\n", sie);  
}

int start_kernel() {
    printk("2024");
    printk(" Hello RISC-V\n");
    // sbi_ecall(0x1, 0x0, 0x30, 0, 0, 0, 0, 0); printk("\n"); // test sbi_ecall
    // read_sstatus();
    // write_sscratch();
    // read_sie();

    schedule();
    test(); // DO NOT DELETE !!!

	return 0;
}
