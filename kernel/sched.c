#include "kernel.h"

#define MAX_THREADS   16
#define MAX_EPS       16
#define KSTACK_PAGES  4

enum { T_UNUSED, T_READY, T_RUNNING, T_BLOCKED, T_DEAD };

struct thread {
    uint64_t rsp;                /* kaydedilmiş çekirdek rsp'si */
    uint64_t kstack_top;
    uint64_t cr3;
    int tid, state;
    struct thread *next;         /* bekleme kuyruğu bağlantısı   */
    struct sys_frame *frame;     /* bu thread'in syscall çerçevesi */
    uint64_t msg[3];             /* send'de bekleyen mesaj        */
};

struct queue { struct thread *head, *tail; };
struct endpoint { struct queue senders, receivers; };

static struct thread threads[MAX_THREADS];
static struct endpoint eps[MAX_EPS];
static struct thread *current;

uint64_t syscall_kernel_rsp, syscall_user_rsp;   /* entry.S kullanır */
extern void switch_context(uint64_t *old_rsp, uint64_t new_rsp);
extern void thread_first_entry(void);

/* ---------------- kuyruk ---------------- */
static void q_push(struct queue *q, struct thread *t) {
    t->next = NULL;
    if (q->tail) q->tail->next = t; else q->head = t;
    q->tail = t;
}
static struct thread *q_pop(struct queue *q) {
    struct thread *t = q->head;
    if (t) { q->head = t->next; if (!q->head) q->tail = NULL; t->next = NULL; }
    return t;
}

/* ---------------- scheduler (round-robin, cooperative) ---------------- */
void sched_init(void) {
    struct thread *idle = &threads[0];       /* kmain'in kendisi = idle thread */
    idle->tid = 0; idle->state = T_RUNNING; idle->cr3 = read_cr3();
    current = idle;
}

void schedule(void) {
    struct thread *old = current, *next = NULL;
    for (int k = 1; k <= MAX_THREADS; k++) {
        int idx = (old->tid + k) % MAX_THREADS;
        if (idx != 0 && threads[idx].state == T_READY) { next = &threads[idx]; break; }
    }
    if (!next) next = &threads[0];
    if (next == old) { old->state = T_RUNNING; return; }

    if (old->state == T_RUNNING) old->state = T_READY;
    next->state = T_RUNNING;
    current = next;
    tss_set_rsp0(next->kstack_top);
    syscall_kernel_rsp = next->kstack_top;
    if (next->cr3 != old->cr3) write_cr3(next->cr3);
    switch_context(&old->rsp, next->rsp);
}

static void yield(void) { current->state = T_READY; schedule(); }

__attribute__((noreturn)) void thread_exit_current(void) {
    kprintf("[kernel] thread %d cikti\n", current->tid);
    current->state = T_DEAD;                 /* NOT: bellek henüz geri verilmiyor */
    schedule();
    panic("olu thread yeniden calistirildi");
}

/* ---------------- thread oluşturma ---------------- */
int thread_create_user(const uint8_t *image, size_t size) {
    uint64_t stack_bottom = USER_STACK_TOP - (uint64_t)USER_STACK_PAGES * PAGE_SIZE;
    if (!image || !size || USER_BASE >= stack_bottom ||
        size > stack_bottom - USER_BASE)
        return -1;

    int i;
    for (i = 1; i < MAX_THREADS; i++) if (threads[i].state == T_UNUSED) break;
    if (i == MAX_THREADS) return -1;
    struct thread *t = &threads[i];

    uint64_t cr3 = vmm_new_space();
    size_t pages = size / PAGE_SIZE + (size % PAGE_SIZE != 0);
    for (size_t p = 0; p < pages; p++) {
        uint64_t phys = pmm_alloc();
        size_t off = p * PAGE_SIZE, n = size - off;
        if (n > PAGE_SIZE) n = PAGE_SIZE;
        memcpy(P2V(phys), image + off, n);
        vmm_map(cr3, USER_BASE + off, phys, VMM_USER | VMM_WRITE);
    }
    for (int p = 0; p < USER_STACK_PAGES; p++)
        vmm_map(cr3, USER_STACK_TOP - (uint64_t)(p + 1) * PAGE_SIZE, pmm_alloc(), VMM_USER | VMM_WRITE);

    uint64_t kst = pmm_alloc_n(KSTACK_PAGES);
    uint64_t top = (uint64_t)P2V(kst) + KSTACK_PAGES * PAGE_SIZE;
    uint64_t *sp = (uint64_t *)top;
    *--sp = 0x1B;                       /* ss  = user data | 3 */
    *--sp = USER_STACK_TOP - 8;         /* rsp (call sonrası hizalama) */
    *--sp = 0x2;                        /* rflags (IF=0: henüz timer yok) */
    *--sp = 0x23;                       /* cs  = user code | 3 */
    *--sp = USER_BASE;                  /* rip */
    *--sp = (uint64_t)thread_first_entry;
    for (int k = 0; k < 6; k++) *--sp = 0;   /* rbp rbx r12 r13 r14 r15 */

    t->tid = i; t->cr3 = cr3; t->kstack_top = top; t->rsp = (uint64_t)sp;
    t->state = T_READY;
    return i;
}

/* ---------------- IPC: senkron rendezvous ---------------- */
static void deliver(struct thread *r, int from, const uint64_t m[3]) {
    r->frame->rax = 0;
    r->frame->rdi = (uint64_t)from;
    r->frame->rsi = m[0]; r->frame->rdx = m[1]; r->frame->r10 = m[2];
}

static void ipc_send(struct sys_frame *f) {
    uint64_t ep = f->rdi;
    if (ep >= MAX_EPS) { f->rax = (uint64_t)-1; return; }
    uint64_t m[3] = { f->rsi, f->rdx, f->r10 };
    struct thread *r = q_pop(&eps[ep].receivers);
    if (r) { deliver(r, current->tid, m); r->state = T_READY; f->rax = 0; return; }
    memcpy(current->msg, m, sizeof m);
    current->state = T_BLOCKED;
    q_push(&eps[ep].senders, current);
    schedule();                          /* alıcı mesajı alınca uyanırız */
    f->rax = 0;
}

static void ipc_recv(struct sys_frame *f) {
    uint64_t ep = f->rdi;
    if (ep >= MAX_EPS) { f->rax = (uint64_t)-1; return; }
    struct thread *s = q_pop(&eps[ep].senders);
    if (s) { deliver(current, s->tid, s->msg); s->state = T_READY; return; }
    current->state = T_BLOCKED;
    q_push(&eps[ep].receivers, current);
    schedule();                          /* gönderici deliver() ile çerçeveyi doldurur */
}

/* ---------------- syscall dispatch ---------------- */
void syscall_dispatch(struct sys_frame *f) {
    struct thread *t = current;
    t->frame = f;
    switch (f->rax) {
    case SYS_EXIT:  thread_exit_current();
    case SYS_YIELD: yield(); f->rax = 0; break;
    case SYS_PUTC:  kputc((char)f->rdi); f->rax = 0; break;
    case SYS_SEND:  ipc_send(f); break;
    case SYS_RECV:  ipc_recv(f); break;
    case SYS_SELF:  f->rax = (uint64_t)t->tid; break;
    default:        f->rax = (uint64_t)-1; break;
    }
}
