/* Runs the game's processes on this machine. The original did this in assembly:
 * a process with a stack can sleep in the middle of a function, one without
 * returns how many ticks to sleep. Zero means run again now, negative means die. */
#include "runtime/mk_proc.h"
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#ifdef __SANITIZE_ADDRESS__
#define ASAN 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define ASAN 1
#endif
#endif
#ifdef ASAN
#include <sanitizer/common_interface_defs.h>
#include <sanitizer/asan_interface.h>
#endif

enum { RETURNED = 1, SLEPT, DIED };

jmp_buf native_dispatch_exit;      /* set by dispatch_proc_list around each process */
static jmp_buf nostack_exit;
static int in_nostack;
static int on_stack;               /* a process with its own stack is running */
static int outcome;
static float result;
static void* scheduler_sp;

static void* aproc_stack_low;
#if defined(__aarch64__) && defined(__APPLE__)
void native_switch(void** save, void* to);
__asm__(".text\n.p2align 2\n.globl _native_switch\n_native_switch:\n"
        "sub sp, sp, #160\n"
        "stp x19, x20, [sp]\nstp x21, x22, [sp, #16]\nstp x23, x24, [sp, #32]\nstp x25, x26, [sp, #48]\n"
        "stp x27, x28, [sp, #64]\nstp x29, x30, [sp, #80]\n"
        "stp d8, d9, [sp, #96]\nstp d10, d11, [sp, #112]\nstp d12, d13, [sp, #128]\nstp d14, d15, [sp, #144]\n"
        "mov x9, sp\nstr x9, [x0]\nmov sp, x1\n"
        "ldp x19, x20, [sp]\nldp x21, x22, [sp, #16]\nldp x23, x24, [sp, #32]\nldp x25, x26, [sp, #48]\n"
        "ldp x27, x28, [sp, #64]\nldp x29, x30, [sp, #80]\n"
        "ldp d8, d9, [sp, #96]\nldp d10, d11, [sp, #112]\nldp d12, d13, [sp, #128]\nldp d14, d15, [sp, #144]\n"
        "add sp, sp, #160\nret\n");
static void* fresh_stack(unsigned char* top, void (*entry)(void)) {
    void** f = (void**)(((size_t)top & ~(size_t)15) - 160);
    for (int i = 0; i < 20; i++) f[i] = 0;
    f[11] = (void*)entry;
    return f;
}
#elif defined(__x86_64__) && defined(_WIN32)
/* Windows also keeps where the stack begins and ends, and looks at it. */
void native_switch(void** save, void* to);
__asm__(".text\n.p2align 4\n.globl native_switch\nnative_switch:\n"
        "pushq %rbx\npushq %rbp\npushq %rdi\npushq %rsi\npushq %r12\npushq %r13\npushq %r14\npushq %r15\n"
        "pushq %gs:0x08\npushq %gs:0x10\npushq %gs:0x1478\n"
        "subq $160, %rsp\n"
        "movaps %xmm6, (%rsp)\nmovaps %xmm7, 16(%rsp)\nmovaps %xmm8, 32(%rsp)\nmovaps %xmm9, 48(%rsp)\nmovaps %xmm10, 64(%rsp)\n"
        "movaps %xmm11, 80(%rsp)\nmovaps %xmm12, 96(%rsp)\nmovaps %xmm13, 112(%rsp)\nmovaps %xmm14, 128(%rsp)\nmovaps %xmm15, 144(%rsp)\n"
        "movq %rsp, (%rcx)\nmovq %rdx, %rsp\n"
        "movaps (%rsp), %xmm6\nmovaps 16(%rsp), %xmm7\nmovaps 32(%rsp), %xmm8\nmovaps 48(%rsp), %xmm9\nmovaps 64(%rsp), %xmm10\n"
        "movaps 80(%rsp), %xmm11\nmovaps 96(%rsp), %xmm12\nmovaps 112(%rsp), %xmm13\nmovaps 128(%rsp), %xmm14\nmovaps 144(%rsp), %xmm15\n"
        "addq $160, %rsp\n"
        "popq %gs:0x1478\npopq %gs:0x10\npopq %gs:0x08\n"
        "popq %r15\npopq %r14\npopq %r13\npopq %r12\npopq %rsi\npopq %rdi\npopq %rbp\npopq %rbx\nret\n"
        ".globl native_begin\nnative_begin:\nsubq $32, %rsp\ncallq *%rbx\nud2\n");
void native_begin(void);
static void* fresh_stack(unsigned char* top, void (*entry)(void)) {
    unsigned char* end = (unsigned char*)((size_t)top & ~(size_t)15);
    void** f = (void**)(end - 48 - 12 * 8 - 160);       /* 48: what a function may use above its return address */
    for (int i = 0; i < 38; i++) f[i] = 0;
    f[20] = f[21] = aproc_stack_low; f[22] = end;
    f[30] = (void*)entry; f[31] = (void*)native_begin;
    return f;
}
#else
#error "stack switching is only written for Apple silicon and for 64-bit Windows so far"
#endif

#ifdef ASAN
static const void* home_low; static size_t home_size; static void* home_fake;
#endif

static void leave_stack(int why, int for_good) {
    void* fake = 0;
    outcome = why;
#ifdef ASAN
    __sanitizer_start_switch_fiber(for_good ? 0 : &fake, home_low, home_size);
#endif
    native_switch((void**)&aproc->stack_ptr, scheduler_sp);
#ifdef ASAN
    __sanitizer_finish_switch_fiber(fake, &home_low, &home_size);
#endif
}

static void stack_entry(void) {
#ifdef ASAN
    __sanitizer_finish_switch_fiber(0, &home_low, &home_size);
#endif
    result = aproc->entry();
    leave_stack(RETURNED, 1);
    abort();
}

static void kill_current(void) {
    if (aproc->instance == 0) return;
    aproc_nodestroy = 0;
    aproc->vtbl->destroy(aproc);
}

static void finish(float ticks) {
    aproc->sleep_ticks = ticks;
    if (aproc->destroy_cb) aproc->destroy_cb();
    if (aproc->instance != 0 && aproc->sleep_ticks < 0.0f) kill_current();
}

static void die_now(void) {
    if (aproc->destroy_cb) aproc->destroy_cb();
    kill_current();
}

static void dispatch_on_stack(int size) {
    for (;;) {
        void* to = aproc->stack_ptr;
        if (aproc->stack_ptr == aproc->stack_top) {
#ifdef ASAN
            __asan_unpoison_memory_region(aproc->stack_top - size, size);
#endif
            aproc_stack_low = aproc->stack_top - size;
            to = fresh_stack(aproc->stack_top, stack_entry);
        }
        on_stack = 1;
#ifdef ASAN
        __sanitizer_start_switch_fiber(&home_fake, aproc->stack_top - size, size);
#endif
        native_switch(&scheduler_sp, to);
#ifdef ASAN
        __sanitizer_finish_switch_fiber(home_fake, 0, 0);
#endif
        on_stack = 0;
#ifdef ASAN
        if (outcome != SLEPT) __asan_unpoison_memory_region(aproc->stack_top - size, size);     /* its calls were left unfinished */
#endif
        if (outcome == DIED) { die_now(); return; }
        if (outcome == SLEPT) {
            aproc->sleep_ticks = _mkproc_sleep_ticks;
            if (aproc->destroy_cb) aproc->destroy_cb();
            return;
        }
        aproc->stack_ptr = aproc->stack_top;
        if (result != 0.0f) { finish(result); return; }
    }
}

void dispatch_nostack(void) {
    volatile float ticks = 0.0f;
    in_nostack = 1;
    do {
        if (_setjmp(nostack_exit) == 0) ticks = aproc->entry();
        else ticks = result;
    } while (ticks == 0.0f);
    in_nostack = 0;
    finish(ticks);
}
void dispatch_tinystack(void) { dispatch_on_stack(NATIVE_TINYSTACK); }
void dispatch_bigstack(void) { dispatch_on_stack(NATIVE_BIGSTACK); }

void mkproc_die(void) {
    if (on_stack) { leave_stack(DIED, 1); abort(); }
    in_nostack = 0;
    die_now();
    _longjmp(native_dispatch_exit, 1);
}

void jump_sleep_nostack(MkProcEntryFn entry, float ticks) {
    aproc->entry = entry; result = ticks;
    if (!in_nostack) { fprintf(stderr, "jump_sleep outside a process\n"); abort(); }
    _longjmp(nostack_exit, 1);
}
static void jump_sleep_stack(MkProcEntryFn entry, float ticks) {
    aproc->entry = entry; result = ticks;
    if (!on_stack) { fprintf(stderr, "jump_sleep outside a process\n"); abort(); }
    leave_stack(RETURNED, 1);
    abort();
}
void jump_sleep_tinystack(MkProcEntryFn entry, float ticks) { jump_sleep_stack(entry, ticks); }
void jump_sleep_bigstack(MkProcEntryFn entry, float ticks) { jump_sleep_stack(entry, ticks); }
void sleep_tinystack(void) { leave_stack(SLEPT, 0); }
void sleep_bigstack(void) { leave_stack(SLEPT, 0); }

/* The originals moved to the roomier main stack for deep calls. These stacks are roomy already. */
void system_stack_bigstack(void) {}
void local_stack_bigstack(void) {}

void native_dispatch_procs(MkPtr** list);
void mkproc_dispatch(void) {
    native_dispatch_procs(&active_proc_list);
    aproc = 0;
    apdata = 0;
}

/* A sleeping process that is destroyed leaves its calls unfinished too. */
void native_stack_freed(void* bottom, int size) {
#ifdef ASAN
    __asan_unpoison_memory_region(bottom, size);
#endif
}
