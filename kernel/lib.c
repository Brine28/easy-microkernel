#include "kernel.h"

/* ---- COM1 seri port ---- */
void serial_init(void) {
    outb(0x3F9, 0x00);
    outb(0x3FB, 0x80);          /* DLAB */
    outb(0x3F8, 0x01);          /* 115200 baud */
    outb(0x3F9, 0x00);
    outb(0x3FB, 0x03);          /* 8N1 */
    outb(0x3FA, 0xC7);
    outb(0x3FC, 0x0B);
}

void kputc(char c) {
    if (c == '\n') kputc('\r');
    while (!(inb(0x3FD) & 0x20)) { }
    outb(0x3F8, (uint8_t)c);
}

/* ---- minik printf: %s %c %d %u %x %p, l/ll önekleri ---- */
static void put_num(uint64_t v, unsigned base, bool neg) {
    char buf[24]; int i = 0;
    if (v == 0) buf[i++] = '0';
    while (v) { buf[i++] = "0123456789abcdef"[v % base]; v /= base; }
    if (neg) kputc('-');
    while (i) kputc(buf[--i]);
}

void kvprintf(const char *f, va_list ap) {
    for (; *f; f++) {
        if (*f != '%') { kputc(*f); continue; }
        f++;
        int l = 0;
        while (*f == 'l') { l++; f++; }
        switch (*f) {
        case 's': { const char *s = va_arg(ap, const char *); if (!s) s = "(null)"; while (*s) kputc(*s++); break; }
        case 'c': kputc((char)va_arg(ap, int)); break;
        case 'd': {
            long long v = l ? va_arg(ap, long long) : va_arg(ap, int);
            if (v < 0) put_num(-(uint64_t)v, 10, true); else put_num((uint64_t)v, 10, false);
            break; }
        case 'u': put_num(l ? va_arg(ap, unsigned long long) : va_arg(ap, unsigned), 10, false); break;
        case 'x': put_num(l ? va_arg(ap, unsigned long long) : va_arg(ap, unsigned), 16, false); break;
        case 'p': kputc('0'); kputc('x'); put_num((uint64_t)va_arg(ap, void *), 16, false); break;
        case '%': kputc('%'); break;
        default:  kputc('%'); kputc(*f); break;
        }
    }
}

void kprintf(const char *fmt, ...) {
    va_list ap; va_start(ap, fmt); kvprintf(fmt, ap); va_end(ap);
}

__attribute__((noreturn)) void panic(const char *fmt, ...) {
    asm volatile("cli");
    kprintf("\n*** KERNEL PANIC: ");
    va_list ap; va_start(ap, fmt); kvprintf(fmt, ap); va_end(ap);
    kprintf("\n");
    for (;;) asm volatile("hlt");
}

/* ---- derleyicinin ihtiyaç duyduğu mem* fonksiyonları ---- */
void *memcpy(void *d, const void *s, size_t n) {
    void *r = d;
    asm volatile("rep movsb" : "+D"(d), "+S"(s), "+c"(n) :: "memory");
    return r;
}
void *memset(void *d, int c, size_t n) {
    void *r = d;
    asm volatile("rep stosb" : "+D"(d), "+c"(n) : "a"(c) : "memory");
    return r;
}
void *memmove(void *d, const void *s, size_t n) {
    uint8_t *dd = d; const uint8_t *ss = s;
    if (dd < ss) for (size_t i = 0; i < n; i++) dd[i] = ss[i];
    else if (dd > ss) for (size_t i = n; i > 0; i--) dd[i - 1] = ss[i - 1];
    return d;
}
int memcmp(const void *a, const void *b, size_t n) {
    const uint8_t *x = a, *y = b;
    for (size_t i = 0; i < n; i++) if (x[i] != y[i]) return x[i] - y[i];
    return 0;
}
