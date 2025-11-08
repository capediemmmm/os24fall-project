#include "mm.h"
#include "defs.h"
#include "proc.h"
#include "stdlib.h"
#include "printk.h"
#include "elf.h"

#define PTE_V (1L << 0) 
#define PTE_R (1L << 1)
#define PTE_W (1L << 2)
#define PTE_X (1L << 3)
#define PTE_U (1L << 4)

#define SSTATUS_SPP (1L << 8)
#define SSTATUS_SPIE (1L << 5)
#define SSTATUS_SUM (1L << 18)

extern void __dummy();
extern char _sramdisk[], _eramdisk[];
extern uint64_t swapper_pg_dir[];    
extern void create_mapping(uint64_t *pgtbl, uint64_t va, uint64_t pa, uint64_t sz, uint64_t perm);

struct task_struct *idle;           // idle process
struct task_struct *current;        // 指向当前运行线程的 task_struct
struct task_struct *task[NR_TASKS]; // 线程数组，所有的线程都保存在此

extern void __switch_to(struct task_struct *prev, struct task_struct *next);

void switch_to(struct task_struct *next) {
    // YOUR CODE HERE
    if (current != next) {
        printk("switch to [PID = %d PRIORITY = %d COUNTER = %d]\n", next->pid, next->priority, next->counter);
        // printk("switch target [RA = %lx SP = %lx]\n", next->thread.ra, next->thread.sp);    
        struct task_struct *prev = current; 
        current = next;
        __switch_to(prev, next);
    }   
}

void do_timer() {
    // 1. 如果当前线程是 idle 线程或当前线程时间片耗尽则直接进行调度
    // 2. 否则对当前线程的运行剩余时间减 1，若剩余时间仍然大于 0 则直接返回，否则进行调度

    // printk("do_timer\n");
    // YOUR CODE HERE
    if (current == idle || current->counter == 0) {
        // if (current == idle) printk("idle\n");
        // if (current->counter == 0) printk("counter = 0\n");
        schedule();
    } else {
        // printk("current is not idle and counter is not 0\n");
        current->counter--;
        if (current->counter > 0) {
            return;
        } else {
            schedule();
        }
    }
}

void load_program(struct task_struct *task) {
    Elf64_Ehdr *ehdr = (Elf64_Ehdr *)_sramdisk;
    Elf64_Phdr *phdrs = (Elf64_Phdr *)(_sramdisk + ehdr->e_phoff);

    for (int i = 0; i < ehdr->e_phnum; ++i) {
        Elf64_Phdr *phdr = phdrs + i;
        if (phdr->p_type == PT_LOAD) {
            uint64_t start_va = phdr->p_vaddr & ~(PGSIZE - 1);
            uint64_t end_va = (phdr->p_vaddr + phdr->p_memsz + PGSIZE - 1) & ~(PGSIZE - 1);
            uint64_t size = end_va - start_va;
            uint64_t offset = phdr->p_vaddr - start_va;

            // 分配物理内存
            uint64_t nr_pages = size / (uint64_t)PGSIZE;
            uint64_t va = (uint64_t)alloc_pages(nr_pages);

            // 拷贝文件中的段内容
            memcpy((void *)(va + offset), _sramdisk + phdr->p_offset, phdr->p_filesz);
            // 清零未初始化的部分（如 BSS 段）
            memset((void *)(va + offset + phdr->p_filesz), 0, phdr->p_memsz - phdr->p_filesz);

            // 建立页表映射
            uint64_t pa = va - PA2VA_OFFSET;
            uint64_t flags = PTE_U;
            if (phdr->p_flags & PF_R) flags |= PTE_R;
            if (phdr->p_flags & PF_W) flags |= PTE_W;
            if (phdr->p_flags & PF_X) flags |= PTE_X;
            create_mapping(task->pgd, start_va, pa, size, flags);
        }
    }

    // 映射用户栈
    uint64_t ustack_va = USER_END - PGSIZE;
    uint64_t ustack_pa = (uint64_t)kalloc() - PA2VA_OFFSET;
    create_mapping(task->pgd, ustack_va, ustack_pa, PGSIZE, PTE_R | PTE_W | PTE_U);

    // 设置程序入口地址
    task->thread.sepc = ehdr->e_entry;
}

void task_init() {
    srand(2024);

    // 1. 调用 kalloc() 为 idle 分配一个物理页
    // 2. 设置 state 为 TASK_RUNNING;
    // 3. 由于 idle 不参与调度，可以将其 counter / priority 设置为 0
    // 4. 设置 idle 的 pid 为 0
    // 5. 将 current 和 task[0] 指向 idle

    /* YOUR CODE HERE */
    idle = (struct task_struct *)kalloc();  
    idle->state = TASK_RUNNING;
    idle->counter = 0;
    idle->priority = 0;
    idle->pid = 0;
    current = idle;
    task[0] = idle; 

    // 1. 参考 idle 的设置，为 task[1] ~ task[NR_TASKS - 1] 进行初始化
    // 2. 其中每个线程的 state 为 TASK_RUNNING, 此外，counter 和 priority 进行如下赋值：
    //     - counter  = 0;
    //     - priority = rand() 产生的随机数（控制范围在 [PRIORITY_MIN, PRIORITY_MAX] 之间）
    // 3. 为 task[1] ~ task[NR_TASKS - 1] 设置 thread_struct 中的 ra 和 sp
    //     - ra 设置为 __dummy（见 4.2.2）的地址
    //     - sp 设置为该线程申请的物理页的高地址

    /* YOUR CODE HERE */
    for (int i = 1; i <= NR_TASKS - 1; i++) {
        task[i] = (struct task_struct *)kalloc();
        task[i]->state = TASK_RUNNING;
        task[i]->counter = 0;
        task[i]->priority = PRIORITY_MIN + rand() % (PRIORITY_MAX - PRIORITY_MIN + 1);
        task[i]->pid = i;
        task[i]->thread.ra = (uint64_t)__dummy;
        task[i]->thread.sp = (uint64_t)task[i] + PGSIZE;   

        task[i]->thread.sepc = USER_START;
        task[i]->thread.sstatus = SSTATUS_SPIE | SSTATUS_SUM;
        // 输出现在的sstatus的十六进制
        // printk("sstatus = %lx\n", task[i]->thread.sstatus);
        task[i]->thread.sscratch = USER_END;
        
        // 创建用户态页表
        task[i]->pgd = (uint64_t *)kalloc();    
        memset(task[i]->pgd, 0, PGSIZE);
        // 输出swapper_pg_dir地址
        // printk("swapper_pg_dir = %lx\n", swapper_pg_dir);
        memcpy(task[i]->pgd, swapper_pg_dir, PGSIZE);

        // 加载ELF程序到内存
        load_program(task[i]);

        printk(RED "PID = %d SP = %lx\n" CLEAR, task[i]->pid, task[i]->thread.sp);
        // printk("SET [PID = %d PRIORITY = %d COUNTER = %d]\n", task[i]->pid, task[i]->priority, task[i]->counter);  
    }

    printk("...task_init done!\n");
}

void schedule() {
    // printk("schedule\n");
    uint64_t max_counter = 0;
    struct task_struct *next_task = idle;

    // 选择 counter 最大的线程运行
    for (int i = 1; i <= NR_TASKS - 1; i++) {
        // printk("[PID = %d PRIORITY = %d COUNTER = %d]\n", task[i]->pid, task[i]->priority, task[i]->counter);  
        if (task[i]->counter > max_counter) {
            max_counter = task[i]->counter;
            next_task = task[i];
        }
        // printk("max_counter = %d\n", max_counter);  
    }

    // 如果所有线程 counter 都为 0，则令所有线程 counter = priority
    if (max_counter == 0) {
        for (int i = 1; i <= NR_TASKS - 1; i++) {
            task[i]->counter = task[i]->priority;
            printk("SET [PID = %d PRIORITY = %d COUNTER = %d]\n", task[i]->pid, task[i]->priority, task[i]->counter);  
        }
        // 重新进行调度
        schedule();
        return;
    }

    // 切换到下一个线程
    if (next_task && next_task != current) {
        switch_to(next_task);
    }
}


#if TEST_SCHED
#define MAX_OUTPUT ((NR_TASKS - 1) * 10)
char tasks_output[MAX_OUTPUT];
int tasks_output_index = 0;
char expected_output[] = "2222222222111111133334222222222211111113";
#include "sbi.h"
#endif

void dummy() {
    uint64_t MOD = 1000000007;
    uint64_t auto_inc_local_var = 0;
    int last_counter = -1;
    // printk("current counter = %d, last_counter = %d, current_PID = %d\n", current->counter, last_counter, current->pid); 
    while (1) {
        if ((last_counter == -1 || current->counter != last_counter) && current->counter > 0) {
            if (current->counter == 1) {
                --(current->counter);   // forced the counter to be zero if this thread is going to be scheduled
            }                           // in case that the new counter is also 1, leading the information not printed.
            last_counter = current->counter;
            auto_inc_local_var = (auto_inc_local_var + 1) % MOD;
            printk("[PID = %d] is running. auto_inc_local_var = %d\n", current->pid, auto_inc_local_var);
            #if TEST_SCHED
            tasks_output[tasks_output_index++] = current->pid + '0';
            if (tasks_output_index == MAX_OUTPUT) {
                for (int i = 0; i < MAX_OUTPUT; ++i) {
                    if (tasks_output[i] != expected_output[i]) {
                        printk("\033[31mTest failed!\033[0m\n");
                        printk("\033[31m    Expected: %s\033[0m\n", expected_output);
                        printk("\033[31m    Got:      %s\033[0m\n", tasks_output);
                        sbi_system_reset(SBI_SRST_RESET_TYPE_SHUTDOWN, SBI_SRST_RESET_REASON_NONE);
                    }
                }
                printk("\033[32mTest passed!\033[0m\n");
                printk("\033[32m    Output: %s\033[0m\n", expected_output);
                sbi_system_reset(SBI_SRST_RESET_TYPE_SHUTDOWN, SBI_SRST_RESET_REASON_NONE);
            }
            #endif
        }
    }
}
