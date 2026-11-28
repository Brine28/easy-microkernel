#include <limine.h>
#include "kernel.h"

__attribute__((used, section(".limine_requests")))
static volatile uint64_t limine_base_revision[] = LIMINE_BASE_REVISION(6);

__attribute__((used, section(".limine_requests")))
static volatile struct limine_hhdm_request hhdm_request = {
    .id = LIMINE_HHDM_REQUEST_ID, .revision = 0
};
__attribute__((used, section(".limine_requests")))
static volatile struct limine_memmap_request memmap_request = {
    .id = LIMINE_MEMMAP_REQUEST_ID, .revision = 0
};
__attribute__((used, section(".limine_requests")))
static volatile struct limine_module_request module_request = {
    .id = LIMINE_MODULE_REQUEST_ID, .revision = 0
};

__attribute__((used, section(".limine_requests_start")))
static volatile uint64_t limine_requests_start_marker[] = LIMINE_REQUESTS_START_MARKER;
__attribute__((used, section(".limine_requests_end")))
static volatile uint64_t limine_requests_end_marker[] = LIMINE_REQUESTS_END_MARKER;

static __attribute__((noreturn)) void hcf(void) { asm volatile("cli"); for (;;) asm volatile("hlt"); }

void kmain(void) {
    serial_init();
    kprintf("\n=== ukernel: Limine + x86_64 microkernel ===\n");

    if (!LIMINE_BASE_REVISION_SUPPORTED(limine_base_revision)) { kprintf("Limine base revision desteklenmiyor\n"); hcf(); }
    if (!hhdm_request.response || !memmap_request.response) panic("HHDM/memmap yanitsiz");
    if (!module_request.response || module_request.response->module_count < 1)
        panic("init.bin modulu yok (limine.conf'ta module_path var mi?)");

    vmm_init(hhdm_request.response->offset);
    pmm_init(memmap_request.response);
    cpu_init();
    sched_init();

    struct limine_file *init = module_request.response->modules[0];
    kprintf("[boot] init modulu: %llu byte\n", (unsigned long long)init->size);

    /* Aynı imajdan iki ayrı adres uzayı: tid 1 = server, tid 2 = client */
    int a = thread_create_user(init->address, init->size);
    if (a < 0) panic("init thread olusturulamadi");
    int b = thread_create_user(init->address, init->size);
    if (b < 0) panic("ikinci init thread olusturulamadi");
    kprintf("[boot] thread'ler: %d, %d\n", a, b);

    for (;;) {                       /* kmain = idle thread */
        schedule();
        asm volatile("hlt");         /* IF=0 -> hicbir sey calismiyorsa burada durur */
    }
}
