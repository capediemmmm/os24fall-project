// syscall.c
#include "syscall.h"
#include "stdio.h"
#include "mm.h"
#include "proc.h"
#include "defs.h"

#define ERROR_NO_FREE_FD   -1
#define ERROR_FILE_OPEN    -2
#define ERROR_FILE_CLOSE   -3
#define ERROR_INVALID_FD   -4
#define ERROR_LSEEK        -5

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

// 从内核空间复制数据到用户空间
static int copy_to_user(char *dst, const char *src, size_t count) {
    memcpy(dst, src, count);
    return 0;
}

// 从用户空间复制字符串到内核空间，并转换为小写
static int copy_path_from_user(char *dst, const char *src, size_t max_len) {
    size_t i;
    for (i = 0; i < max_len - 1; i++) {
        if (copy_from_user(&dst[i], &src[i], 1) < 0) {
            return -1;
        }
        if (dst[i] == '\0') {
            break;
        }
        // 将字符转换为小写
        if (dst[i] >= 'A' && dst[i] <= 'Z') {
            dst[i] += 32;
        }
    }
    dst[i] = '\0';
    return 0;
}

// 寻找一个空闲的文件描述符
int64_t find_free_fd(struct files_struct *files) {
    for (int fd = 0; fd < MAX_FILE_NUMBER; fd++) {
        if (!files->fd_array[fd].opened) {
            return fd;
        }
    }
    return ERROR_NO_FREE_FD;
}

// sys_openat 实现
int64_t sys_openat(int dirfd, const char *filename, int flags) {

    // 将文件名转换为小写
    char filename_lower[MAX_PATH_LENGTH];

    // 从用户空间复制文件名到内核空间，并转换为小写
    if (copy_path_from_user(filename_lower, filename, MAX_PATH_LENGTH) < 0) {
        return ERROR_FILE_OPEN;
    }
    
    // 寻找空闲的文件描述符
    int64_t fd = find_free_fd(current->files);
    if (fd < 0) {
        return ERROR_NO_FREE_FD;
    }

    // 调用 file_open 初始化文件描述符
    int64_t ret = file_open(&current->files->fd_array[fd], filename_lower, flags);
    if (ret == -1) {
        return ERROR_FILE_OPEN;
    }

    printk("open file %s, fd = %d\n", filename_lower, fd);
    return fd;
}

// sys_close 实现
int64_t sys_close(int fd) {
    if (fd < 0 || fd >= MAX_FILE_NUMBER) {
        printk("invalid file descriptor\n");
        return ERROR_INVALID_FD;
    }

    struct file *file = &current->files->fd_array[fd];

    if (!file->opened) {
        printk("file not opened\n");
        return ERROR_FILE_NOT_OPEN;
    }

    int ret = file_close(file);
    if (ret < 0) {
        printk("file close failed\n");
        return ERROR_FILE_CLOSE;
    }

    file->opened = 0;
    return 0;
}

// sys_lseek 实现
int64_t sys_lseek(int fd, int64_t offset, int whence) {
    int64_t ret;
    struct file *file = &(current->files->fd_array[fd]);

    if (file->opened == 0) {
        printk("file not opened\n");
        return ERROR_FILE_NOT_OPEN;
    }

    ret = file->lseek(file, offset, whence);
    if (ret < 0) {
        printk("file lseek failed\n");
        return ret;
    }

    return ret;
}

int64_t sys_read(uint64_t fd, char *buf, uint64_t len) {
    int64_t ret;
    struct file *file = &(current->files->fd_array[fd]);
    if (file->opened == 0) {
        printk("file not opened\n");
        return ERROR_FILE_NOT_OPEN;
    } else {
        // check perms and call read function of file
        if (!(file->perms & FILE_READABLE)) {
            printk("file not readable\n");
            return -1;
        }

        char *kernel_buf = (char *)kalloc();
        if (!kernel_buf) {
            printk("kalloc failed\n");
            return -1;
        }

        // 调用文件的 read 函数
        ret = file->read(file, kernel_buf, len);
        if (ret < 0) {
            printk("file read failed\n");
            kfree(kernel_buf);
            return ret;
        }

        // 从内核缓冲区复制数据到用户空间
        if (copy_to_user(buf, kernel_buf, ret) < 0) {
            printk("copy_to_user failed\n");
            kfree(kernel_buf);
            return -1;
        }

        // 释放内核缓冲区
        kfree(kernel_buf);
    }
    return ret;
}

int64_t sys_write(uint64_t fd, const char *buf, uint64_t len) {
    int64_t ret;
    struct file *file = &(current->files->fd_array[fd]);
    if (file->opened == 0) {
        printk("file not opened\n");
        return ERROR_FILE_NOT_OPEN;
    } else {
        // check perms and call write function of file
        if (!(file->perms & FILE_WRITABLE)) {
            printk("file not writable\n");
            return -1;
        }

        char *kernel_buf = (char *)kalloc();
        if (!kernel_buf) {
            printk("kalloc failed\n");
            return -1;
        }
        
        // 从用户空间复制数据到内核缓冲区
        if (copy_from_user(kernel_buf, buf, len) < 0) {
            printk("copy_from_user failed\n");
            kfree(kernel_buf);
            return -1;
        }

        // 调用文件的 write 函数
        ret = file->write(file, kernel_buf, len);

        // 释放内核缓冲区
        kfree(kernel_buf);

    }
    return ret;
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
    new_task->thread.ra = &__ret_from_fork;  // 不需要&？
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
            // 检查页表项是否存在，isMapped中顺便将PTE_W位置0
            if (isMapped(current->pgd, addr)) {
                uint64_t addr_pa = get_pa(current->pgd, addr);   
                printk("addr_pa = %lx\n", addr_pa);  
                get_page((void*)(addr_pa+PA2VA_OFFSET));  // 父进程物理页引用计数+1
                __asm__ volatile("sfence.vma zero, zero");  // 更新了页表项，刷新TLB
                // 复制页面内容
                // memcpy(page, (void *)PGROUNDDOWN(addr), PGSIZE);
                // 建立映射，权限不带PTE_W，指向父进程的物理页
                uint64_t perm = PTE_U | PTE_V;
                if (flags & VM_READ)  perm |= PTE_R;
                if (flags & VM_EXEC)  perm |= PTE_X;
                create_mapping(new_task->pgd, PGROUNDDOWN(addr), addr_pa, PGSIZE, perm);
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
