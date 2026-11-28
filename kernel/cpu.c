#include "kernel.h"

/* ---------------- GDT + TSS ---------------- *
 * 0x00 null | 0x08 kcode | 0x10 kdata | 0x18 udata | 0x20 ucode | 0x28 TSS
 * Sıralama SYSRET için zorunlu: STAR[63:48]=0x10 -> SS=0x18|3, CS=0x20|3 */
struct __attribute__((packed)) tss {
    uint32_t r0; uint64_t rsp0, rsp1, rsp2; uint64_t r1; uint64_t ist[7]; uint64_t r2; uint16_t r3, iopb;
};
struct __attribute__((packed)) dtr { uint16_t limit; uint64_t base; };

static struct tss tss;
static uint64_t gdt[7] __attribute__((aligned(16)));

void tss_set_rsp0(uint64_t rsp0) { tss.rsp0 = rsp0; }

static void gdt_init(void) {
    gdt[0] = 0;
    gdt[1] = 0x00AF9A000000FFFFULL;
    gdt[2] = 0x00CF92000000FFFFULL;
    gdt[3] = 0x00CFF2000000FFFFULL;
    gdt[4] = 0x00AFFA000000FFFFULL;
    uint64_t base = (uint64_t)&tss, lim = sizeof(tss) - 1;
    gdt[5] = (lim & 0xFFFF) | ((base & 0xFFFFFF) << 16) | (0x89ULL << 40) |
             (((lim >> 16) & 0xF) << 48) | (((base >> 24) & 0xFF) << 56);
    gdt[6] = base >> 32;
    tss.iopb = sizeof(tss);

    struct dtr g = { sizeof(gdt) - 1, (uint64_t)gdt };
    asm volatile(
        "lgdt %0\n\t"
        "pushq $0x08\n\t"
        "leaq 1f(%%rip), %%rax\n\t"
        "pushq %%rax\n\t"
        "lretq\n"
        "1:\n\t"
        "movw $0x10, %%ax\n\t"
        "movw %%ax, %%ds\n\t"
        "movw %%ax, %%es\n\t"
        "movw %%ax, %%ss\n\t"
        "xorl %%eax, %%eax\n\t"
        "movw %%ax, %%fs\n\t"
        "movw %%ax, %%gs\n\t"
        :: "m"(g) : "rax", "memory");
    asm volatile("ltr %%ax" :: "a"((uint16_t)0x28));
}

/* ---------------- IDT (sadece 32 CPU istisnası) ---------------- */
struct __attribute__((packed)) idt_entry {
    uint16_t lo, sel; uint8_t ist, attr; uint16_t mid; uint32_t hi, zero;
};
static struct idt_entry idt[32];
extern uint64_t isr_stub_table[32];

static void idt_init(void) {
    for (int i = 0; i < 32; i++) {
        uint64_t a = isr_stub_table[i];
        idt[i] = (struct idt_entry){ a & 0xFFFF, 0x08, 0, 0x8E, (a >> 16) & 0xFFFF, a >> 32, 0 };
    }
    struct dtr d = { sizeof(idt) - 1, (uint64_t)idt };
    asm volatile("lidt %0" :: "m"(d));
}

static const char *exc_names[32] = {
    "#DE bolme", "#DB debug", "NMI", "#BP", "#OF", "#BR", "#UD gecersiz opcode", "#NM",
    "#DF double fault", "coproc", "#TS", "#NP", "#SS", "#GP genel koruma", "#PF sayfa hatasi", "rsv",
    "#MF", "#AC", "#MC", "#XM", "#VE", "#CP", "rsv", "rsv", "rsv", "rsv", "rsv", "rsv", "#HV", "#VC", "#SX", "rsv"
};

void exception_handler(struct trap_frame *f) {
    uint64_t cr2; asm volatile("mov %%cr2,%0" : "=r"(cr2));
    if ((f->cs & 3) == 3) {
        kprintf("[kernel] user istisnasi: %s (#%llu) rip=%llx cr2=%llx err=%llx -> thread olduruldu\n",
                exc_names[f->vector], f->vector, f->rip, cr2, f->error);
        thread_exit_current();
    }
    panic("CPU istisnasi: %s (#%llu) rip=%llx cr2=%llx err=%llx rsp=%llx",
          exc_names[f->vector], f->vector, f->rip, cr2, f->error, f->rsp);
}

/* ---------------- SYSCALL/SYSRET ---------------- */
extern void syscall_entry(void);
#define MSR_EFER   0xC0000080
#define MSR_STAR   0xC0000081
#define MSR_LSTAR  0xC0000082
#define MSR_SFMASK 0xC0000084

static void syscall_init(void) {
    wrmsr(MSR_EFER, rdmsr(MSR_EFER) | 1);                         /* SCE */
    wrmsr(MSR_STAR, (0x10ULL << 48) | (0x08ULL << 32));
    wrmsr(MSR_LSTAR, (uint64_t)syscall_entry);
    wrmsr(MSR_SFMASK, 0x700);                                     /* TF, IF, DF temizle */
}

void cpu_init(void) {
    outb(0x21, 0xFF); outb(0xA1, 0xFF);                           /* eski PIC'i sustur */
    gdt_init();
    idt_init();
    syscall_init();
}
