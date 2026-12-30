// A thread's exception handler gets the registers of an access fault and gives back changed ones, with the unified
// ARM_THREAD_STATE as with ARM_THREAD_STATE64: the thread goes on where the handler points it (thread_set_exception_ports(3)).
// Prints PASS.
#include <mach/mach.h>
#include <pthread.h>
#include <signal.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#pragma pack(4)
typedef struct {
    mach_msg_header_t head;
    NDR_record_t ndr;
    exception_type_t exception;
    mach_msg_type_number_t code_count;
    int64_t code[2];
    int flavor;
    mach_msg_type_number_t state_count;
    natural_t state[THREAD_STATE_MAX];
    mach_msg_trailer_t trailer;
} request_t;
typedef struct {
    mach_msg_header_t head;
    NDR_record_t ndr;
    kern_return_t ret;
    int flavor;
    mach_msg_type_number_t state_count;
    natural_t state[THREAD_STATE_MAX];
} reply_t;
#pragma pack()

static mach_port_t port;
static char *page;
static int failures, seen;
static const char *name;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %s: ", name); printf(__VA_ARGS__); puts(""); failures++; } } while (0)

static void *server(void *unused) {
    for (;;) {
        request_t in;
        reply_t out;
        memset(&in, 0, sizeof(in));
        if (mach_msg(&in.head, MACH_RCV_MSG, 0, sizeof(in), port, 0, 0) != KERN_SUCCESS) { puts("FAIL receive"); exit(1); }
        seen++;
        memset(&out, 0, sizeof(out));
        out.head.msgh_bits = MACH_MSGH_BITS(MACH_MSGH_BITS_REMOTE(in.head.msgh_bits), 0);
        out.head.msgh_remote_port = in.head.msgh_remote_port;
        out.head.msgh_id = in.head.msgh_id + 100;
        out.ndr = NDR_record;
        out.flavor = in.flavor;
        out.state_count = in.state_count;
        memcpy(out.state, in.state, in.state_count * sizeof(natural_t));
        arm_thread_state64_t *r;
        if (in.flavor == ARM_THREAD_STATE) {
            arm_unified_thread_state_t *u = (void *)out.state;
            CHECK(in.state_count == ARM_UNIFIED_THREAD_STATE_COUNT, "count %u", in.state_count);
            CHECK(u->ash.flavor == ARM_THREAD_STATE64 && u->ash.count == ARM_THREAD_STATE64_COUNT, "header %u, %u", u->ash.flavor, u->ash.count);
            r = &u->ts_64;
        } else {
            CHECK(in.flavor == ARM_THREAD_STATE64 && in.state_count == ARM_THREAD_STATE64_COUNT, "flavor %d, count %u", in.flavor, in.state_count);
            r = (void *)out.state;
        }
        CHECK(in.exception == EXC_BAD_ACCESS && in.code[1] == (int64_t)page, "exception %d at %#llx", in.exception, in.code[1]);
        CHECK(r->__x[9] == (uint64_t)page, "x9 %#llx", r->__x[9]);
        r->__x[0] = 77;
        r->__pc += 4;
        out.head.msgh_size = (mach_msg_size_t)(offsetof(reply_t, state) + out.state_count * sizeof(natural_t));
        mach_msg(&out.head, MACH_SEND_MSG, out.head.msgh_size, 0, 0, 0, 0);
    }
    return unused;
}

__attribute__((noinline)) static uint64_t fault(void) {
    register uint64_t result __asm__("x0") = 0;
    register char *at __asm__("x9") = page;
    __asm__ volatile("ldr x0, [x9]" : "+r"(result) : "r"(at) : "memory");
    return result;
}

static void on_signal(int number) { printf("FAIL %s: signal %d\n", name, number); fflush(stdout); _exit(1); }

int main(void) {
    pthread_t thread;
    const struct { const char *name; int flavor; } kinds[] = {{"ARM_THREAD_STATE64", ARM_THREAD_STATE64}, {"ARM_THREAD_STATE", ARM_THREAD_STATE}};
    signal(SIGBUS, on_signal);
    signal(SIGSEGV, on_signal);
    page = mmap(NULL, 0x10000, PROT_NONE, MAP_PRIVATE | MAP_ANON, -1, 0);
    mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &port);
    mach_port_insert_right(mach_task_self(), port, port, MACH_MSG_TYPE_MAKE_SEND);
    pthread_create(&thread, NULL, server, NULL);
    for (int i = 0; i < 2; i++) {
        name = kinds[i].name;
        seen = 0;
        kern_return_t kr = thread_set_exception_ports(mach_thread_self(), EXC_MASK_BAD_ACCESS, port,
            (exception_behavior_t)(EXCEPTION_STATE | MACH_EXCEPTION_CODES), kinds[i].flavor);
        CHECK(kr == KERN_SUCCESS, "thread_set_exception_ports %d", kr);
        for (int j = 0; j < 100; j++) {
            uint64_t result = fault();
            if (result != 77) { CHECK(0, "x0 %llu", result); break; }
        }
        CHECK(seen == 100, "%d exceptions", seen);
    }
    puts(failures ? "FAIL" : "PASS");
    return failures != 0;
}
