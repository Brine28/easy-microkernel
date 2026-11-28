#include <limine.h>
#include "kernel.h"

uint64_t hhdm_offset;

/* ------------------------------------------------------------------ *
 *  PMM: bitmap (bit=1 -> kullanımda). Bitmap kendisi ilk uygun        *
 *  USABLE bölgenin başına yerleştirilir.                              *
 * ------------------------------------------------------------------ */
static uint8_t *bitmap;
static uint64_t total_pages, free_pages;

static inline bool bit_test(uint64_t i) { return bitmap[i >> 3] & (1u << (i & 7)); }
static inline void bit_set(uint64_t i)  { bitmap[i >> 3] |=  (1u << (i & 7)); }
static inline void bit_clr(uint64_t i)  { bitmap[i >> 3] &= ~(1u << (i & 7)); }

void pmm_init(struct limine_memmap_response *mm) {
    uint64_t top = 0;
    for (uint64_t i = 0; i < mm->entry_count; i++) {
        struct limine_memmap_entry *e = mm->entries[i];
        if (e->type != LIMINE_MEMMAP_USABLE) continue;
        if (e->length > UINT64_MAX - e->base) panic("PMM: gecersiz bellek araligi");
        if (e->base + e->length > top) top = e->base + e->length;
    }
    total_pages = top / PAGE_SIZE;
    if (!total_pages) panic("PMM: kullanilabilir bellek yok");
    uint64_t bm_bytes = total_pages / 8 + (total_pages % 8 != 0);
    uint64_t bm_pages = bm_bytes / PAGE_SIZE + (bm_bytes % PAGE_SIZE != 0);

    uint64_t bm_phys = 0;
    for (uint64_t i = 0; i < mm->entry_count; i++) {
        struct limine_memmap_entry *e = mm->entries[i];
        if (e->type != LIMINE_MEMMAP_USABLE || e->length > UINT64_MAX - e->base) continue;
        uint64_t start_page = e->base / PAGE_SIZE + (e->base % PAGE_SIZE != 0);
        uint64_t end_page = (e->base + e->length) / PAGE_SIZE;
        if (start_page >= 0x100000 / PAGE_SIZE &&
            end_page >= start_page && end_page - start_page >= bm_pages) {
            bm_phys = start_page * PAGE_SIZE;
            break;
        }
    }
    if (!bm_phys) panic("PMM: bitmap icin yer yok");
    bitmap = P2V(bm_phys);
    memset(bitmap, 0xFF, bm_bytes);

    for (uint64_t i = 0; i < mm->entry_count; i++) {
        struct limine_memmap_entry *e = mm->entries[i];
        if (e->type != LIMINE_MEMMAP_USABLE || e->length > UINT64_MAX - e->base) continue;
        uint64_t start = e->base / PAGE_SIZE + (e->base % PAGE_SIZE != 0);
        uint64_t end = (e->base + e->length) / PAGE_SIZE;
        for (uint64_t p = start; p < end; p++) {
            bit_clr(p);
            free_pages++;
        }
    }
    for (uint64_t p = 0; p < bm_pages; p++) { bit_set(bm_phys / PAGE_SIZE + p); free_pages--; }
    if (!bit_test(0)) { bit_set(0); free_pages--; }
    kprintf("[pmm] %llu MiB serbest (%llu sayfa)\n", free_pages * 4 / 1024, free_pages);
}

uint64_t pmm_alloc_n(size_t n) {
    if (!n || n > total_pages || n > SIZE_MAX / PAGE_SIZE || free_pages < n)
        panic("PMM: gecersiz veya karsilanamayan sayfa istegi (%llu)", (unsigned long long)n);
    uint64_t run = 0;
    for (uint64_t i = 0; i < total_pages; i++) {
        run = bit_test(i) ? 0 : run + 1;
        if (run == n) {
            uint64_t start = i + 1 - n;
            for (uint64_t k = 0; k < n; k++) bit_set(start + k);
            free_pages -= n;
            memset(P2V(start * PAGE_SIZE), 0, n * PAGE_SIZE);
            return start * PAGE_SIZE;
        }
    }
    panic("PMM: bellek bitti");
}
uint64_t pmm_alloc(void) { return pmm_alloc_n(1); }

/* ------------------------------------------------------------------ *
 *  VMM: 4 seviyeli sayfalama. Her adres uzayının üst yarısı (PML4     *
 *  256..511: çekirdek + HHDM) Limine'ın kurduğu tablolardan kopyalanır.*
 * ------------------------------------------------------------------ */
#define PTE_P    0x1ULL
#define PTE_ADDR 0x000FFFFFFFFFF000ULL
static uint64_t kernel_pml4;

void vmm_init(uint64_t hhdm) { hhdm_offset = hhdm; kernel_pml4 = read_cr3() & PTE_ADDR; }

uint64_t vmm_new_space(void) {
    uint64_t phys = pmm_alloc();
    uint64_t *n = P2V(phys), *k = P2V(kernel_pml4);
    for (int i = 256; i < 512; i++) n[i] = k[i];
    return phys;
}

void vmm_map(uint64_t pml4, uint64_t va, uint64_t pa, uint64_t flags) {
    uint64_t idx[4] = { (va >> 39) & 511, (va >> 30) & 511, (va >> 21) & 511, (va >> 12) & 511 };
    uint64_t *t = P2V(pml4);
    for (int i = 0; i < 3; i++) {
        if (!(t[idx[i]] & PTE_P)) t[idx[i]] = pmm_alloc() | PTE_P | VMM_WRITE | VMM_USER;
        t = P2V(t[idx[i]] & PTE_ADDR);
    }
    t[idx[3]] = (pa & PTE_ADDR) | flags | PTE_P;
}
