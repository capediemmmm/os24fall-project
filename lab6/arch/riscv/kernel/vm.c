#include "defs.h"
#include "string.h"
#include "mm.h" 
#include "types.h"
#include "printk.h"
#include "virtio.h"

/* early_pgtbl: 用于 setup_vm 进行 1GiB 的映射 */
uint64_t early_pgtbl[512] __attribute__((__aligned__(0x1000)));
/* swapper_pg_dir: kernel pagetable 根目录，在 setup_vm_final 进行映射 */
uint64_t swapper_pg_dir[512] __attribute__((__aligned__(0x1000)));

extern char _stext[], _etext[];
extern char _srodata[], _erodata[];
extern char _sdata[], _edata[];
extern char _sbss[], _ebss[];
extern char _ekernel[];

#define PTE_V (1L << 0) 
#define PTE_R (1L << 1)
#define PTE_W (1L << 2)
#define PTE_X (1L << 3)

#define KERNEL_TEXT_START ((uint64_t)_stext)
#define KERNEL_TEXT_END   ((uint64_t)_etext)
#define KERNEL_RODATA_START ((uint64_t)_srodata)
#define KERNEL_RODATA_END   ((uint64_t)_erodata)
#define KERNEL_DATA_START ((uint64_t)_sdata)
#define KERNEL_DATA_END   ((uint64_t)_edata)
#define KERNEL_BSS_START ((uint64_t)_sbss)
#define KERNEL_BSS_END   ((uint64_t)_ebss)
#define KERNEL_END ((uint64_t)_ekernel)
#define WHOLE_END ((uint64_t)(PHY_END + PA2VA_OFFSET))

#define KERNEL_TEXT_SIZE (KERNEL_TEXT_END - KERNEL_TEXT_START)
#define KERNEL_RODATA_SIZE (KERNEL_RODATA_END - KERNEL_RODATA_START)
#define KERNEL_DATA_SIZE (KERNEL_DATA_END - KERNEL_DATA_START)
#define KERNEL_BSS_SIZE (KERNEL_BSS_END - KERNEL_BSS_START)
#define OTHER_MEMORY_START KERNEL_DATA_START
#define OTHER_MEMORY_SIZE (WHOLE_END - KERNEL_DATA_START)

int isMapped(uint64_t *pgdir, uint64_t va) {
    uint64_t vpn[3] = {
        (va >> 12) & 0x1FF,
        (va >> 21) & 0x1FF,
        (va >> 30) & 0x1FF
    };
    uint64_t *pgtbl = pgdir;

    for (int level = 2; level > 0; level--) {
        uint64_t pte = pgtbl[vpn[level]];
        if (!(pte & PTE_V)) {
            // 分配新的页表
            uint64_t *new_table = (uint64_t *)kalloc();
            if (!new_table) return NULL;
            memset(new_table, 0, PGSIZE);
            uint64_t pa = ((uint64_t)new_table) - PA2VA_OFFSET;
            pgtbl[vpn[level]] = (pa >> 2) | PTE_V;
            pgtbl = new_table;
        } else {
            pgtbl = (uint64_t *)(((pte >> 10) << 12) + PA2VA_OFFSET);
        }
    }
    
    if (pgtbl[vpn[0]] & PTE_W) {
        // 此处将PTE_W位置0
        pgtbl[vpn[0]] &= ~PTE_W;
        return 1;
    } else {
        return 0;
    }
}

uint64_t get_pa(uint64_t *pgdir, uint64_t va) {
    uint64_t vpn[3] = {
        (va >> 12) & 0x1FF,
        (va >> 21) & 0x1FF,
        (va >> 30) & 0x1FF
    };
    uint64_t *pgtbl = pgdir;

    for (int level = 2; level > 0; level--) {
        uint64_t pte = pgtbl[vpn[level]];
        if (!(pte & PTE_V)) {
            // 分配新的页表
            uint64_t *new_table = (uint64_t *)kalloc();
            if (!new_table) return NULL;
            memset(new_table, 0, PGSIZE);
            uint64_t pa = ((uint64_t)new_table) - PA2VA_OFFSET;
            pgtbl[vpn[level]] = (pa >> 2) | PTE_V;
            pgtbl = new_table;
        } else {
            pgtbl = (uint64_t *)(((pte >> 10) << 12) + PA2VA_OFFSET);
        }
    }
    
    if (pgtbl[vpn[0]] & PTE_V) {
        // 此处将PTE_W位置0
        uint64_t pa = ((pgtbl[vpn[0]] >> 10) << 12) | (va & 0xFFF);
        return pa;
    } else {
        return 0;
    }
}

int is_cow_pg(uint64_t *pgdir, uint64_t va) {
    uint64_t vpn[3] = {
        (va >> 12) & 0x1FF,
        (va >> 21) & 0x1FF,
        (va >> 30) & 0x1FF
    };
    uint64_t *pgtbl = pgdir;

    for (int level = 2; level > 0; level--) {
        uint64_t pte = pgtbl[vpn[level]];
        if (!(pte & PTE_V)) {
            // 分配新的页表
            uint64_t *new_table = (uint64_t *)kalloc();
            if (!new_table) return NULL;
            memset(new_table, 0, PGSIZE);
            uint64_t pa = ((uint64_t)new_table) - PA2VA_OFFSET;
            pgtbl[vpn[level]] = (pa >> 2) | PTE_V;
            pgtbl = new_table;
        } else {
            pgtbl = (uint64_t *)(((pte >> 10) << 12) + PA2VA_OFFSET);
        }
    }

    // 如果PTE_W位是0，返回1
    if (pgtbl[vpn[0]] & PTE_V && !(pgtbl[vpn[0]] & PTE_W)) {
        return 1;
    } else {
        return 0;
    }   
}

void set_ptew_back(uint64_t *pgdir, uint64_t va) {
    uint64_t vpn[3] = {
        (va >> 12) & 0x1FF,
        (va >> 21) & 0x1FF,
        (va >> 30) & 0x1FF
    };
    uint64_t *pgtbl = pgdir;

    for (int level = 2; level > 0; level--) {
        uint64_t pte = pgtbl[vpn[level]];
        if (!(pte & PTE_V)) {
            // 分配新的页表
            uint64_t *new_table = (uint64_t *)kalloc();
            if (!new_table) return ;
            memset(new_table, 0, PGSIZE);
            uint64_t pa = ((uint64_t)new_table) - PA2VA_OFFSET;
            pgtbl[vpn[level]] = (pa >> 2) | PTE_V;
            pgtbl = new_table;
        } else {
            pgtbl = (uint64_t *)(((pte >> 10) << 12) + PA2VA_OFFSET);
        }
    }

    // 重新设置pte_w为1
    pgtbl[vpn[0]] |= PTE_W;
}

void setup_vm(void) {
    /* 
     * 1. 由于是进行 1GiB 的映射，这里不需要使用多级页表 
     * 2. 将 va 的 64bit 作为如下划分： | high bit | 9 bit | 30 bit |
     *     high bit 可以忽略
     *     中间 9 bit 作为 early_pgtbl 的 index
     *     低 30 bit 作为页内偏移，这里注意到 30 = 9 + 9 + 12，即我们只使用根页表，根页表的每个 entry 都对应 1GiB 的区域
     * 3. Page Table Entry 的权限 V | R | W | X 位设置为 1
    **/
    unsigned long pa = 0x80000000;
    unsigned long va = 0xffffffe000000000;
    unsigned long entry = (pa >> 2) | 0xF;

    // early_pgtbl[(pa >> 30) & 0x1FF] = entry;  // 等值映射
    early_pgtbl[(va >> 30) & 0x1FF] = entry;
    printk("...setup_vm done!\n");
}

/* 创建多级页表映射关系 */
/* 不要修改该接口的参数和返回值 */
void create_mapping(uint64_t *pgtbl, uint64_t va, uint64_t pa, uint64_t sz, uint64_t perm) {
    /*
     * pgtbl 为根页表的基地址
     * va, pa 为需要映射的虚拟地址、物理地址
     * sz 为映射的大小，单位为字节
     * perm 为映射的权限（即页表项的低 8 位）
     * 
     * 创建多级页表的时候可以使用 kalloc() 来获取一页作为页表目录
     * 可以使用 V bit 来判断页表项是否存在
    **/

    uint64_t num_pages = (sz + (uint64_t)PGSIZE - 1) / (uint64_t)PGSIZE;  

    printk("[vm.c,74,create_mapping] root: %#lx, [%#lx, %#lx) -> [%#lx, %#lx), perm: %#lx\n", 
        (uint64_t)pgtbl, pa, pa + sz, va, va + sz, perm);
    // printk("size = %d, num_pages = %d\n", sz, num_pages); 

    for (uint64_t i = 0; i < num_pages; i+=1) {
        uint64_t current_va = va + i * PGSIZE;
        uint64_t current_pa = pa + i * PGSIZE;
        uint64_t vpn[3] = {(current_va >> 12) & 0x1FF, (current_va >> 21) & 0x1FF, (current_va >> 30) & 0x1FF};
        uint64_t *pgdir = pgtbl;
        // printk("i = %d, current_va = %#lx, current_pa = %#lx, vpn[0] = %#lx, vpn[1] = %#lx, vpn[2] = %#lx, pgdir = %#lx\n", (int)i, current_va, current_pa, vpn[0], vpn[1], vpn[2], pgdir);   

        for (int level = 2; level > 0; level--) { 
            if (!(pgdir[vpn[level]] & PTE_V)) {
                uint64_t *new_page = (uint64_t *)kalloc();
                if (!new_page) {
                    printk("kalloc failed\n");
                    return;
                }
                uint64_t new_page_pa = (uint64_t)((uint64_t)new_page - PA2VA_OFFSET);
                pgdir[vpn[level]] = ((new_page_pa >> 12) << 10) | PTE_V;  // RWX all 0, the pointer to the next level page table
                // printk("i = %d, pa2va_offset: %#lx, new_page: %#lx, new_page_pa = %#lx, pgdir[vpn[%d]] = %#lx\n", (int)i, PA2VA_OFFSET, new_page, new_page_pa, level, pgdir[vpn[level]]);     
            }
            uint64_t ppn = (uint64_t)pgdir[vpn[level]];
            pgdir = (uint64_t *)((((pgdir[vpn[level]] >> 10) & 0xfffffffffff) << 12) + PA2VA_OFFSET);
            ppn = (uint64_t)pgdir[vpn[level]];
            // printk("pgdir turn to: %#lx\n", pgdir); 
            // if (level == 1) while(1);
        }
        pgdir[vpn[0]] = (((current_pa >> 12) << 10) | perm | PTE_V);
        // printk("i = %d, level = 0, pgdir[%d] = %#lx\n", i, vpn[0], pgdir[vpn[0]]);  
    }
}

void setup_vm_final(void) {
    memset(swapper_pg_dir, 0x0, PGSIZE);

    // No OpenSBI mapping required

    // mapping kernel text X|-|R|V
    create_mapping((uint64_t *)swapper_pg_dir, KERNEL_TEXT_START, KERNEL_TEXT_START - PA2VA_OFFSET, (uint64_t)KERNEL_TEXT_SIZE, (uint64_t)(PTE_X | PTE_R | PTE_V));
    // while(1);
    // mapping kernel rodata -|-|R|V
    create_mapping((uint64_t *)swapper_pg_dir, KERNEL_RODATA_START, KERNEL_RODATA_START - PA2VA_OFFSET, (uint64_t)KERNEL_RODATA_SIZE, (uint64_t)(PTE_R | PTE_V));
    
    // mapping other memory -|W|R|V
    create_mapping((uint64_t *)swapper_pg_dir, OTHER_MEMORY_START, OTHER_MEMORY_START - PA2VA_OFFSET, (uint64_t)OTHER_MEMORY_SIZE, (uint64_t)(PTE_W | PTE_R | PTE_V));
    
    // virtio
    create_mapping(swapper_pg_dir, io_to_virt(VIRTIO_START), VIRTIO_START, VIRTIO_SIZE * VIRTIO_COUNT, PTE_W | PTE_R | PTE_V);
    printk("mapping complete\n");   
    // set satp with swapper_pg_dir

    // YOUR CODE HERE
    unsigned long satp_value = ((unsigned long)((uint64_t)swapper_pg_dir - PA2VA_OFFSET) >> 12) | (8UL << 60);  // 顶级页表的物理地址
    printk("satp_value = %#lx\n", satp_value);  
    __asm__ volatile("csrw satp, %0" : : "r"(satp_value));

    printk("satp set\n");   

    // flush TLB
    __asm__ volatile("sfence.vma zero, zero");

    printk("TLB flush done\n");

    // flush icache
    __asm__ volatile("fence.i");
    printk("icache flush done\n");

    printk("...setup_vm_final done!\n"); 
    return;
}