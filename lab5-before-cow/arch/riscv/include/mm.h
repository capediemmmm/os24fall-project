#ifndef __MM_H__
#define __MM_H__

#include "stdint.h"

struct run {
    struct run *next;
};

void mm_init();

void *kalloc();
void kfree(void *);

struct buddy {
  uint64_t size;
  uint64_t *bitmap; 
};

void buddy_init();
uint64_t buddy_alloc(uint64_t);
void buddy_free(uint64_t);

void *alloc_pages(uint64_t);
void *alloc_page();
void free_pages(void *);

uint64_t *walk_page_table(uint64_t *pgdir, uint64_t va, int alloc);

void create_mapping(uint64_t *pgtbl, uint64_t va, uint64_t pa, uint64_t sz, uint64_t perm);

#endif