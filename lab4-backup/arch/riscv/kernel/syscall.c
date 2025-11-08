// syscall.c
#include "syscall.h"
#include "stdio.h"
#include "mm.h"
#include "proc.h"

extern struct task_struct *current;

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