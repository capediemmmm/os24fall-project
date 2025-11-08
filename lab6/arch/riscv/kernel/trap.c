#include "defs.h"
#include "clock.h"
#include "printk.h"
#include "proc.h"
#include "elf.h"

#define SYS_WRITE    64
#define SYS_GETPID   172
#define SYS_CLONE    220
#define SYS_READ     63
#define SYS_OPENAT   56
#define SYS_CLOSE    57
#define SYS_LSEEK    62

extern int64_t sys_write(uint64_t fd, const char *buf, uint64_t len);
extern int64_t sys_read(uint64_t fd, char *buf, uint64_t len);
extern int64_t sys_openat(int dirfd, const char *filename, int flags);
extern int64_t sys_close(int fd);
extern int64_t sys_lseek(int fd, int64_t offset, int whence);
extern long sys_getpid(void);
extern uint64_t do_fork(struct pt_regs *regs);  
extern struct task_struct *current;
extern char _sramdisk[];
extern char _eramdisk[];
extern int nr_tasks;

void handle_syscall(struct pt_regs *regs);

void do_page_fault(uint64_t scause, uint64_t sepc, uint64_t stval);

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
                while(1);
                break;
        }
    } else {
        uint64_t exception = scause;
        switch (exception) {
            case 8:  // Environment call from U-mode (ECALL)
                handle_syscall(regs);
                break;
            case 12:
            case 13:
            case 15:
                // 输出Page fault信息
                printk(RED "PID = %lu, Page fault at address: %#lx with cause %d and sepc %#lx\n" CLEAR, current->pid, stval, exception, sepc);
                do_page_fault(scause, sepc, stval);
                break;
            default:
                printk("Unhandled exception: scause = %#lx, sepc = %#lx, stval = %#lx\n", scause, sepc, stval);
                while(1);
        }
    }
}

void do_page_fault(uint64_t scause, uint64_t sepc, uint64_t stval) {
    uint64_t bad_address = stval;
    struct vm_area_struct *vma = find_vma(&current->mm, bad_address);
    // printk("bad_address at: %#lx, vma start at: %#lx, end at: %#lx\n", bad_address, vma->vm_start, vma->vm_end);

    if (vma == NULL || bad_address < vma->vm_start || bad_address >= vma->vm_end) {
        printk(RED "Segmentation fault at address: %#lx with sepc %#lx\n" CLEAR, bad_address, sepc);
        while (1);
    }

    // 检查权限

    uint64_t exception = scause & 0xFF;
    if (exception == 12 && !(vma->vm_flags & VM_EXEC)) { // 指令页错误，但 VMA 不可执行
        printk(RED "权限错误：尝试执行地址 %#lx\n" CLEAR, bad_address);
        while (1);
    } else if (exception == 13 && !(vma->vm_flags & VM_READ)) { // 加载页错误，但 VMA 不可读
        printk(RED "权限错误：尝试读取地址 %#lx\n" CLEAR, bad_address);
        while (1);
    } else if (exception == 15 && !(vma->vm_flags & VM_WRITE)) { // 存储页错误，但 VMA 不可写
        printk(RED "权限错误：尝试写入地址 %#lx\n" CLEAR, bad_address);
        while(1);
    } 

    uint64_t va_start = PGROUNDDOWN(bad_address);
    // 此时是COW，即是已经映射到pte中但是被我们提前把pte_w置为0的，而不是uapp中未映射的，需要拷贝页面并重新创建映射
    // printk("vma->vm_flags & VM_WRITE = %d\n", vma->vm_flags & VM_WRITE);    
    // printk("is_cow_pg = %d\n", is_cow_pg(current->pgd, va_start));  
    if (exception == 15 && is_cow_pg(current->pgd, va_start)) {
        printk(PURPLE "Copy on write at address: %#lx\n" CLEAR, bad_address);
        uint64_t va_start_pa = get_pa(current->pgd, va_start);  
        // printk("va start pa: %#lx\n", va_start_pa);
        uint64_t page_ref = get_page_refcnt(va_start_pa + PA2VA_OFFSET);
        // 如果是父进程COW后，子进程再写入
        if (page_ref == 1) {
            set_ptew_back(current->pgd, va_start);  // 父进程已经重新映射到拷贝的页面上，此时子进程可以直接用原来的
        } else {
            void *page = kalloc(); // 新分配一个页
            if (page == NULL) {
                printk("内存不足，无法分配物理页\n");
                while (1);
            }
            memset(page, 0, PGSIZE);
            uint64_t pa = (uint64_t)page - PA2VA_OFFSET;
            memcpy(page, (void *)va_start, PGSIZE); // 拷贝页面内容 
            put_page(va_start_pa + PA2VA_OFFSET); // 页面引用减一
            // 重新映射，修改PTE_W位为1
            uint64_t perm = PTE_U | PTE_V;
            if (vma->vm_flags & VM_READ)  perm |= PTE_R;
            if (vma->vm_flags & VM_WRITE) perm |= PTE_W;
            if (vma->vm_flags & VM_EXEC)  perm |= PTE_X;
            create_mapping(current->pgd, va_start, pa, PGSIZE, perm);  
        } 
        __asm__ volatile("sfence.vma zero, zero");
    } else {   // 正常的缺页处理
        // 分配物理页
        void *page = kalloc();
        // 输出page的地址
        // printk("page = %#lx\n", (uint64_t)page);
        if (page == NULL) {
            printk("内存不足，无法分配物理页\n");
            while (1);
        }
        memset(page, 0, PGSIZE);

        uint64_t pa = (uint64_t)page - PA2VA_OFFSET;

        // 如果是文件映射，需要从 ELF 中加载数据
        if (!(vma->vm_flags & VM_ANON)) {
            // 非匿名，从 ELF 文件中加载数据
            // 输出filesz
            // printk("filesz = %d\n", vma->vm_filesz);
            // printk("vm_pgoff = %#lx\n", vma->vm_pgoff); 
            // printk("va_start = %#lx, vma start = %#lx\n", va_start, vma->vm_start);
            // printk("vma end = %#lx\n", vma->vm_end);
            uint64_t file_offset = vma->vm_pgoff + (va_start - vma->vm_start);
            uint64_t vma_file_end = vma->vm_pgoff + vma->vm_filesz + vma->vm_start;
            // printk("vma file end at: %#lx\n", vma_file_end);
            uint64_t remaining_filesz = vma_file_end - va_start;
            uint64_t copy_size = remaining_filesz < PGSIZE ? remaining_filesz : PGSIZE;

            if (_sramdisk + file_offset < _eramdisk) {
                memcpy((void *)page, _sramdisk + file_offset, copy_size);
                // 输出src地址：
                // printk("src = %lx\n", (uint64_t)(_sramdisk + file_offset));
            } else {
                printk("from %#lx set a page to 0\n", va_start);
            }
        }

        // 设置页表项
        uint64_t perm = PTE_U | PTE_V;
        if (vma->vm_flags & VM_READ)  perm |= PTE_R;
        if (vma->vm_flags & VM_WRITE) perm |= PTE_W;
        if (vma->vm_flags & VM_EXEC)  perm |= PTE_X;

        create_mapping(current->pgd, va_start, pa, PGSIZE, perm);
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
    // printk("sscratch = %#lx\n", regs->sscratch);

    switch (syscall_num) {
        case SYS_WRITE:
            // 系统调用参数在 a0, a1, a2 中
            ret = sys_write((unsigned int)regs->x10, (const char *)regs->x11, (size_t)regs->x12);
            break;
        case SYS_GETPID:
            ret = sys_getpid();
            break;
        case SYS_CLONE:
            ret = do_fork(regs);
            break;
        case SYS_READ:
            ret = sys_read((unsigned int)regs->x10, (const char *)regs->x11, (size_t)regs->x12);
            break;
        case SYS_OPENAT:
            ret = sys_openat((unsigned int)regs->x10, (const char *)regs->x11, (size_t)regs->x12);
            break;
        case SYS_CLOSE:
            ret = sys_close((unsigned int)regs->x10);
            break;
        case SYS_LSEEK:
            ret = sys_lseek((int)regs->x10, (int64_t)regs->x11, (int)regs->x12);
            break;
        default:
            printk("Unknown syscall: %lu\n", syscall_num);
            while(1);
            ret = -1;
            break;
    }

    regs->x10 = ret; // 系统调用返回值放在 a0 中
}