.extern start_kernel

    .section .text.init
    .globl _start
_start:
    la sp, boot_stack_top  # 初始化栈指针

    call setup_vm
    call relocate
    
    call mm_init

    call setup_vm_final
    call task_init

    call virtio_dev_init
    call mbr_init

    # set sie[STIE] = 1
    li t0, 0x20  # 将STIE对应的mask加载到t0
    csrs sie, t0 # 设置sie[STIE] = 1

    # set first time interrupt
    rdtime t1  # 读取当前时间到t1
    lui t2, 1000  # 设置1秒（因为risc-v是10MHz，所以1秒就是10000000，lui是左移12位）
    add t1, t1, t2 # 设置下一个时钟中断的时间（加1秒）
    mv a0, t1              # arg0
    li a1, 0               # arg1 = 0
    li a2, 0               # arg2 = 0
    li a3, 0               # arg3 = 0
    li a4, 0               # arg4 = 0
    li a5, 0               # arg5 = 0
    li a7, 0x00            # 设置 ext 为 0x00 (Extension ID)
    li a6, 0               # 设置 fid 为 0 (Function ID)
    ecall                  # 触发 ecall 指令

    # set sstatus[SIE] = 1
    # li t0, 0x2  # 将SIE的mask加载到t0
    # csrs sstatus, t0  # 设置sstatus[SIE] = 1

    j start_kernel

relocate:
    li t0, 0xffffffdf80000000
    add ra, ra, t0
    add sp, sp, t0

    # first set stvec to change pc from physical address to virtual address
    la t1, 1f
    add t1, t1, t0
    csrw stvec, t1

    la t2, early_pgtbl
    srli t2, t2, 12
    li t1, 0x8000000000000000
    or t2, t2, t1
    sfence.vma zero, zero
    csrw satp, t2

.align 2
1:
    # set stvec = _traps
    la t0, _traps  # 加载_traps地址到t0
    csrw stvec, t0 # 将t0的值写入stvec

    ret

    .section .bss.stack
    .globl boot_stack

boot_stack:
    .space 4096 # <-- change to your stack size

    .globl boot_stack_top
boot_stack_top: