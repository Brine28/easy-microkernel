#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdarg.h>
#include "abi.h"

/* ---------- port / msr / cr yardımcıları ---------- */
static inline void outb(uint16_t p, uint8_t v) { asm volatile("outb %0,%1" :: "a"(v), "Nd"(p)); }
static inline uint8_t inb(uint16_t p) { uint8_t v; asm volatile("inb %1,%0" : "=a"(v) : "Nd"(p)); return v; }
static inline void wrmsr(uint32_t m, uint64_t v) { asm volatile("wrmsr" :: "c"(m), "a"((uint32_t)v), "d"((uint32_t)(v >> 32))); }
static inline uint64_t rdmsr(uint32_t m) { uint32_t lo, hi; asm volatile("rdmsr" : "=a"(lo), "=d"(hi) : "c"(m)); return ((uint64_t)hi << 32) | lo; }
static inline uint64_t read_cr3(void) { uint64_t v; asm volatile("mov %%cr3,%0" : "=r"(v)); return v; }
static inline void write_cr3(uint64_t v) { asm volatile("mov %0,%%cr3" :: "r"(v) : "memory"); }

/* ---------- lib.c ---------- */
void serial_init(void);
void kputc(char c);
void kvprintf(const char *fmt, va_list ap);
void kprintf(const char *fmt, ...);
__attribute__((noreturn)) void panic(const char *fmt, ...);
void *memcpy(void *d, const void *s, size_t n);
void *memset(void *d, int c, size_t n);
void *memmove(void *d, const void *s, size_t n);
int   memcmp(const void *a, const void *b, size_t n);

/* ---------- cpu.c ---------- */
struct trap_frame {            /* isr_common'un push sırasıyla eşleşmeli */
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8, rbp, rdi, rsi, rdx, rcx, rbx, rax;
    uint64_t vector, error;
    uint64_t rip, cs, rflags, rsp, ss;
};
struct sys_frame {             /* syscall_entry'nin push sırasıyla eşleşmeli */
    uint64_t rax, rdi, rsi, rdx, r10, r8, r9, rcx /*user rip*/, r11 /*user rflags*/, rsp;
};
void cpu_init(void);
void tss_set_rsp0(uint64_t rsp0);

/* ---------- mm.c ---------- */
#define PAGE_SIZE 4096ULL
#define VMM_WRITE 0x2ULL
#define VMM_USER  0x4ULL
extern uint64_t hhdm_offset;
#define P2V(p) ((void *)((uint64_t)(p) + hhdm_offset))
struct limine_memmap_response;
void     pmm_init(struct limine_memmap_response *mm);
uint64_t pmm_alloc(void);               /* sıfırlanmış 1 sayfa (fiziksel adres) */
uint64_t pmm_alloc_n(size_t n);         /* ardışık n sayfa, sıfırlanmış         */
void     vmm_init(uint64_t hhdm);
uint64_t vmm_new_space(void);           /* yeni PML4 (üst yarı çekirdekten kopya) */
void     vmm_map(uint64_t pml4, uint64_t va, uint64_t pa, uint64_t flags);

/* ---------- sched.c ---------- */
void sched_init(void);
int  thread_create_user(const uint8_t *image, size_t size);
void schedule(void);
__attribute__((noreturn)) void thread_exit_current(void);
void syscall_dispatch(struct sys_frame *f);
