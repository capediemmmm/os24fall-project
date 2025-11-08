// syscall.c
#include "syscall.h"
#include "stdio.h"
#include "mm.h"
#include "proc.h"
#include "defs.h"

extern struct task_struct *current;
extern int nr_tasks;
extern uint64_t swapper_pg_dir[];
extern void __ret_from_fork();
extern struct task_struct *task[NR_TASKS]; // 线程数组，所有的线程都保存在此

// 从用户空间复制数据到内核空间
static int copy_from_user(char *dst, const char *src, size_t count) {
    memcpy(dst, src, count);
    return 0;
}

// sys_write 实现
long sys_write(unsigned int fd, const char *buf, size_t count) {
    if (fd != 1) { // 目前只支持标准输出
        return -1; // 错误返回
    }

    char *kernel_buf = (char *)kalloc(); // 分配内核缓冲区
    if (!kernel_buf) {
        return -1;
    }

    if (copy_from_user(kernel_buf, buf, count) < 0) {
        kfree(kernel_buf);
        return -1;
    }

    kernel_buf[count] = '\0'; // 确保字符串结束

    // 打印到屏幕
    printk("%s", kernel_buf);

    kfree(kernel_buf);
    return count; // 返回打印的字符数
}

// sys_getpid 实现
long sys_getpid(void) {
    return current->pid;
}

uint64_t do_fork(struct pt_regs *regs) {
    // 检查是否超过最大进程数
    if (nr_tasks >= NR_TASKS) {
        printk("Cannot fork: Maximum number of tasks reached.\n");
        return -1;
    }

    // 分配新的物理页用于 task_struct 和内核栈
    struct task_struct *new_task = (struct task_struct *)kalloc();
    if (!new_task) {
        printk("Cannot fork: Failed to allocate task_struct.\n");
        return -1;
    }

    // 拷贝当前进程的 task_struct 和内核栈
    memcpy((void*)new_task, (void*)current, PGSIZE);

    // 修改新进程的 task_struct
    new_task->pid = nr_tasks++;
    new_task->state = TASK_RUNNING;

    // 修改 thread 结构体
    new_task->thread.ra = &__ret_from_fork;  
    // 输出thread.ra
    // printk("thread.ra = %lx\n", new_task->thread.ra);   
    new_task->thread.sp = (uint64_t)new_task + PGSIZE;
    new_task->thread.sscratch = current->thread.sscratch;
    task[nr_tasks-1] = new_task;

    // 为新进程分配页表
    new_task->pgd = (uint64_t *)kalloc();
    if (!new_task->pgd) {
        printk("Cannot fork: Failed to allocate page table.\n");
        kfree((void *)new_task);
        return -1;
    }
    memset(new_task->pgd, 0, PGSIZE);

    // 复制内核页表映射
    memcpy(new_task->pgd, swapper_pg_dir, PGSIZE);

    // 初始化新进程的 mm_struct
    new_task->mm.mmap = NULL;

    struct vm_area_struct *vma = current->mm.mmap;

    // 复制父进程的VMA链表
    while (vma != NULL) {
        // 分配新的 VMA
        struct vm_area_struct *new_vma = (struct vm_area_struct *)kalloc();
        if (!new_vma) {
            printk("Cannot fork: Failed to allocate vm_area_struct.\n");
            // 需要释放已分配的资源（省略错误处理）
            return -1;
        }
        memcpy(new_vma, vma, sizeof(struct vm_area_struct));
        new_vma->vm_prev = NULL;
        new_vma->vm_next = NULL;

        // 将新 VMA 添加到子进程的 VMA 链表中
        if (new_task->mm.mmap == NULL) {
            new_task->mm.mmap = new_vma;
        } else {
            new_vma->vm_next = new_task->mm.mmap;
            new_task->mm.mmap->vm_prev = new_vma;
            new_task->mm.mmap = new_vma;
        }
        vma = vma->vm_next;
    }

    // 遍历父进程页表
    // 遍历父进程的 VMA
    vma = current->mm.mmap;
    while (vma != NULL) {
        uint64_t start = PGROUNDDOWN(vma->vm_start);
        uint64_t end = vma->vm_end;
        uint64_t flags = vma->vm_flags;

        for (uint64_t addr = start; addr < end; addr += PGSIZE) {
            // 检查页表项是否存在
            if (isMapped(current->pgd, addr)) {
                // 分配新的物理页
                printk("addr: %#lx\n", addr);
                void *page = kalloc();
                if (!page) {
                    printk("Cannot fork: Failed to allocate user page.\n");
                    // 需要释放已分配的资源（省略错误处理）
                    return -1;
                }
                // 复制页面内容
                memcpy(page, (void *)PGROUNDDOWN(addr), PGSIZE);
                // 建立映射
                uint64_t perm = PTE_U | PTE_V;
                if (flags & VM_READ)  perm |= PTE_R;
                if (flags & VM_WRITE) perm |= PTE_W;
                if (flags & VM_EXEC)  perm |= PTE_X;
                create_mapping(new_task->pgd, PGROUNDDOWN(addr), ((uint64_t)page) - PA2VA_OFFSET, PGSIZE, perm);
            }
        }
        vma = vma->vm_next;
    }

    // 计算子进程的pt_regs地址，即sp地址
    uint64_t offset = (uint64_t)regs - PGROUNDDOWN((uint64_t)regs);
    struct pt_regs *new_regs = (struct pt_regs *)((uint64_t)new_task + offset);
    new_task->thread.sp = (uint64_t)new_regs;
    memcpy((void*)new_regs, (void*)regs, sizeof(struct pt_regs));

    // 设置子进程的pt_regs
    new_regs->x10 = 0;  // 子进程返回值为0
    new_regs->x2 = (uint64_t)new_regs;  // sp 
    new_regs->sepc = regs->sepc + 4;  // 跳过fork

    // 返回pid
    printk("[PID = %d] forked from [PID = %d]\n", new_task->pid, current->pid);
    return new_task->pid;
}
