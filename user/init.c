/* Userspace "init": tek ikili, iki kopya çalışır.
 * tid 1 -> echo*2 sunucusu (ep 0'ı dinler, ep 1'e cevap verir)
 * tid 2 -> istemci */
#include "../include/abi.h"

typedef unsigned long u64;
struct msg { u64 from, w0, w1, w2; };

static inline long sc(long nr, long a0, long a1, long a2, long a3, u64 out[4]) {
    register long r10 asm("r10") = a3;
    long rax = nr, rdi = a0, rsi = a1, rdx = a2;
    asm volatile("syscall" : "+a"(rax), "+D"(rdi), "+S"(rsi), "+d"(rdx), "+r"(r10) :: "rcx", "r11", "memory");
    if (out) { out[0] = rdi; out[1] = rsi; out[2] = rdx; out[3] = r10; }
    return rax;
}

static void putc_(char c)            { sc(SYS_PUTC, c, 0, 0, 0, 0); }
static void puts_(const char *s)     { while (*s) putc_(*s++); }
static long self(void)               { return sc(SYS_SELF, 0, 0, 0, 0, 0); }
static void send(long ep, u64 a, u64 b, u64 c) { sc(SYS_SEND, ep, a, b, c, 0); }
static void recv(long ep, struct msg *m) {
    u64 o[4]; sc(SYS_RECV, ep, 0, 0, 0, o);
    m->from = o[0]; m->w0 = o[1]; m->w1 = o[2]; m->w2 = o[3];
}
static void exit_(void) { sc(SYS_EXIT, 0, 0, 0, 0, 0); for (;;) {} }

static void putnum(u64 v) {
    char b[24]; int i = 0;
    if (!v) b[i++] = '0';
    while (v) { b[i++] = '0' + v % 10; v /= 10; }
    while (i) putc_(b[--i]);
}

__attribute__((section(".text.entry"), noreturn))
void _start(void) {
    if (self() == 1) {
        puts_("[server] hazir, ep0 dinleniyor\n");
        for (;;) {
            struct msg m;
            recv(0, &m);
            puts_("[server] tid "); putnum(m.from); puts_(" gonderdi: "); putnum(m.w0); puts_("\n");
            send(1, m.w0 * 2, 0, 0);
        }
    } else {
        for (u64 i = 1; i <= 3; i++) {
            send(0, i, 0, 0);
            struct msg r;
            recv(1, &r);
            puts_("[client] cevap: "); putnum(r.w0); puts_("\n");
        }
        puts_("[client] bitti\n");
        exit_();
    }
    for (;;) {}
}
