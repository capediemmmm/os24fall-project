    .section .text.entry
    .align 2
    .globl _traps 
_traps:
    # YOUR CODE HERE
    # -----------

    # 判断是否是内核线程
    csrrw sp, sscratch, sp
    beqz sp, kernel_trap 

    # 用户态陷入处理: 切换到内核态
    j user_2_kernel_trap

kernel_trap:
        # 1. save 32 registers and sepc to stack
    csrrw sp, sscratch, sp
user_2_kernel_trap:
    addi sp, sp, -272        # 为 32 个寄存器和 sepc, sscratch 分配空间 (32 * 8 + 8 + 8)
    sd x2, 264(sp)           # 保存栈指针
    sd x5, 256(sp)           # 保存 t0
    csrr t0, sscratch        # 从 csr sscratch 读取到临时寄存器 t0
    sd t0, 248(sp)           # 保存 sscratch
    csrr t0, sepc
    sd t0, 240(sp)           # 保存sepc

    # 保存 30 个寄存器 (栈指针和 t0 已经保存)
    sd x0, 0(sp)              # 保存 x0, zero 常量
    sd x1, 8(sp)              # 保存 x1, ra 返回地址
    sd x3, 16(sp)             # 保存 x3
    sd x4, 24(sp)             # 保存 x4
    sd x6, 32(sp)             # 保存 x6
    sd x7, 40(sp)             # 保存 x7
    sd x8, 48(sp)             # 保存 x8
    sd x9, 56(sp)             # 保存 x9
    sd x10, 64(sp)            # 保存 x10
    sd x11, 72(sp)            # 保存 x11
    sd x12, 80(sp)            # 保存 x12
    sd x13, 88(sp)            # 保存 x13
    sd x14, 96(sp)            # 保存 x14
    sd x15, 104(sp)           # 保存 x15
    sd x16, 112(sp)           # 保存 x16
    sd x17, 120(sp)           # 保存 x17
    sd x18, 128(sp)           # 保存 x18
    sd x19, 136(sp)           # 保存 x19
    sd x20, 144(sp)           # 保存 x20
    sd x21, 152(sp)           # 保存 x21
    sd x22, 160(sp)           # 保存 x22
    sd x23, 168(sp)           # 保存 x23
    sd x24, 176(sp)           # 保存 x24
    sd x25, 184(sp)           # 保存 x25
    sd x26, 192(sp)           # 保存 x26
    sd x27, 200(sp)           # 保存 x27
    sd x28, 208(sp)           # 保存 x28
    sd x29, 216(sp)           # 保存 x29
    sd x30, 224(sp)           # 保存 x30
    sd x31, 232(sp)           # 保存 x31
    # -----------

        # 2. call trap_handler
    csrr a0, scause            # 将 scause 传递给 trap_handler
    csrr a1, sepc              # 将 sepc 传递给 trap_handler
    csrr a2, stval
    addi a3, sp, 0             # 将 sp (pt_regs) 传递给trap_handler
    jal trap_handler           # 调用 trap_handler

    .globl __ret_from_fork
__ret_from_fork:

    # -----------

        # 3. restore sepc,sscratch and 32 registers (x2(sp) should be restore last) from stack
    ld t0, 248(sp)
    csrw sscratch, t0        # 恢复sscratch
    ld t0, 240(sp)           # 恢复 sepc 读取到临时寄存器 t0
    csrr t1, scause         
    li t2, 8
    bne t1, t2, recover_sepc

    addi t0, t0, 4           # 手动+4，跳过ecall指令

recover_sepc:
    csrw sepc, t0            # 恢复 sepc
    ld x5, 256(sp)           # 恢复 t0

    # 恢复 30 个寄存器
    ld x0, 0(sp)              # 恢复 x0
    ld x1, 8(sp)              # 恢复 x1
    ld x3, 16(sp)             # 恢复 x3
    ld x4, 24(sp)             # 恢复 x4
    ld x6, 32(sp)             # 恢复 x6
    ld x7, 40(sp)             # 恢复 x7
    ld x8, 48(sp)             # 恢复 x8
    ld x9, 56(sp)             # 恢复 x9
    ld x10, 64(sp)            # 恢复 x10
    ld x11, 72(sp)            # 恢复 x11
    ld x12, 80(sp)            # 恢复 x12
    ld x13, 88(sp)            # 恢复 x13
    ld x14, 96(sp)            # 恢复 x14
    ld x15, 104(sp)           # 恢复 x15
    ld x16, 112(sp)           # 恢复 x16
    ld x17, 120(sp)           # 恢复 x17
    ld x18, 128(sp)           # 恢复 x18
    ld x19, 136(sp)           # 恢复 x19
    ld x20, 144(sp)           # 恢复 x20
    ld x21, 152(sp)           # 恢复 x21
    ld x22, 160(sp)           # 恢复 x22
    ld x23, 168(sp)           # 恢复 x23
    ld x24, 176(sp)           # 恢复 x24
    ld x25, 184(sp)           # 恢复 x25
    ld x26, 192(sp)           # 恢复 x26
    ld x27, 200(sp)           # 恢复 x27
    ld x28, 208(sp)           # 恢复 x28
    ld x29, 216(sp)           # 恢复 x29
    ld x30, 224(sp)           # 恢复 x30
    ld x31, 232(sp)           # 恢复 x31

    ld x2, 264(sp)
    addi sp, sp, 272         # 恢复栈指针

    # 判断是否需要切换回用户栈
    addi sp, sp, -16
    sd t1, 0(sp)
    sd t0, 8(sp)
    csrr t0, sscratch
    bnez t0, done_trap

    j end_trap

done_trap:
    # 用户态陷入，切换回用户栈
    csrr t0, sscratch
    addi sp, sp, 16
    mv t1, sp
    mv sp, t0
    csrw sscratch, t1

    j trap_ret

    # -----------

        # 4. 如果是内核线程
end_trap:
    sd t1, 0(sp)
    sd t0, 8(sp)
    addi sp, sp, 16

trap_ret:
     sret            # 从 trap 返回
    # -----------

    .global __dummy
__dummy:
    # 交换内核栈(sp)和用户栈(sscratch)
    csrr t0, sscratch
    mv t1, sp
    csrw sscratch, t1
    mv sp, t0

    # 交换回内核栈
    # csrr t0, sscratch
    # mv t1, sp
    # csrw sscratch, t1
    # mv sp, t0

    sret

    .globl __switch_to
__switch_to:
    # save state to prev process
    # YOUR CODE HERE
    sd ra, 32(a0)
    sd sp, 40(a0)
    sd s0, 48(a0)
    sd s1, 56(a0)
    sd s2, 64(a0)
    sd s3, 72(a0)
    sd s4, 80(a0)
    sd s5, 88(a0)
    sd s6, 96(a0)
    sd s7, 104(a0)
    sd s8, 112(a0)
    sd s9, 120(a0)
    sd s10, 128(a0)
    sd s11, 136(a0)

    # 保存sepc, sstatus, sscratch
    csrr t0, sepc
    sd t0, 144(a0)
    csrr t0, sstatus
    sd t0, 152(a0)
    csrr t0, sscratch
    sd t0, 160(a0)

    # 切换页表
    # 取到的是虚拟地址
    li t1, 0xffffffdf80000000
    ld t0, 168(a1)
    sub t0, t0, t1
    srli t0, t0, 12
    li t1, (8 << 60)
    or t0, t0, t1
    csrw satp, t0
    
    sfence.vma zero, zero

    # restore state from next process
    # YOUR CODE HERE
    ld ra, 32(a1)
    ld sp, 40(a1)
    ld s0, 48(a1)
    ld s1, 56(a1)
    ld s2, 64(a1)
    ld s3, 72(a1)
    ld s4, 80(a1)
    ld s5, 88(a1)
    ld s6, 96(a1)
    ld s7, 104(a1)
    ld s8, 112(a1)
    ld s9, 120(a1)
    ld s10, 128(a1) 
    ld s11, 136(a1)

    # 恢复sepc, sstatus, sscratch
    ld t0, 144(a1)
    csrw sepc, t0
    ld t0, 152(a1)
    csrw sstatus, t0
    ld t0, 160(a1)
    csrw sscratch, t0

    ret