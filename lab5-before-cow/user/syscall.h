// syscall.h
#ifndef SYSCALL_H
#define SYSCALL_H

#include "stddef.h"

// 系统调用号定义
#define SYS_WRITE    64
#define SYS_GETPID   172
#define SYS_CLONE    220

// 系统调用函数原型
long sys_write(unsigned int fd, const char *buf, size_t count);
long sys_getpid(void);

#endif // SYSCALL_H