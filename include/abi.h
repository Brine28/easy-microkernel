#pragma once
/* Kernel <-> userspace ABI (paylaşılan başlık) */

#define SYS_EXIT   0   /* exit()                                          */
#define SYS_YIELD  1   /* yield()                                         */
#define SYS_PUTC   2   /* putc(c)            -> debug seri çıktı          */
#define SYS_SEND   3   /* send(ep, w0, w1, w2)  (rendezvous, bloklar)     */
#define SYS_RECV   4   /* recv(ep) -> rdi=gönderen tid, rsi/rdx/r10=w0..w2 */
#define SYS_SELF   5   /* self()  -> kendi tid'in                         */

#define USER_BASE       0x400000ULL
#define USER_STACK_TOP  0x80000000ULL
#define USER_STACK_PAGES 4
