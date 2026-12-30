// What an arm64 handler gets and gives back when a signal lands in a tight loop: x0-x28, v0-v31, the flags,
// the alternate stack, thread-specific data, and a pc the handler changed (as Go's async preemption does).
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/ucontext.h>
#include <unistd.h>

static volatile int stop_, bad;
static volatile long handled, inside, moved;
static pthread_key_t key;
extern char loop_start[], loop_end[], detour[];
static char alt[4][65536] __attribute__((aligned(16)));
static __thread char* my_alt;

static void handler(int s, siginfo_t* si, void* c)
{
	(void)s; (void)si;
	ucontext_t* uc = c;
	uintptr_t pc = uc->uc_mcontext->__ss.__pc, here = (uintptr_t)__builtin_frame_address(0);
	char* a = pthread_getspecific(key);
	__atomic_add_fetch(&handled, 1, __ATOMIC_RELAXED);
	if (!a || here < (uintptr_t)a || here > (uintptr_t)a + sizeof(alt[0])) { bad = 1; return; }
	if (pc < (uintptr_t)loop_start || pc >= (uintptr_t)loop_end) return;
	__atomic_add_fetch(&inside, 1, __ATOMIC_RELAXED);
	for (int i = 1; i < 29; i++)
		if (i != 18 && uc->uc_mcontext->__ss.__x[i] != 0x1111000000000000ull + i) bad = 2;
	for (int i = 0; i < 32; i++)
		if ((uint64_t)uc->uc_mcontext->__ns.__v[i] != 0x2222000000000000ull + i) bad = 3;
	if ((uc->uc_mcontext->__ss.__cpsr >> 28) != 6) bad = 4;
	uc->uc_mcontext->__ss.__pc = (uintptr_t)detour; // the loop resumes from there
}

// returns nonzero if a register changed; counts detours in *moved
long spin(volatile int* stop, volatile long* moved);
__asm__(
".text\n.p2align 2\n.globl _spin\n_spin:\n"
"stp x29,x30,[sp,#-176]!\nmov x29,sp\n"
"stp x19,x20,[sp,#16]\nstp x21,x22,[sp,#32]\nstp x23,x24,[sp,#48]\nstp x25,x26,[sp,#64]\nstp x27,x28,[sp,#80]\n"
"stp d8,d9,[sp,#96]\nstp d10,d11,[sp,#112]\nstp d12,d13,[sp,#128]\nstp d14,d15,[sp,#144]\nstp x0,x1,[sp,#160]\n"
".macro K r\nmovz x\\r,#\\r\nmovk x\\r,#0x1111,lsl #48\n.endm\n"
".macro V r\nmovz x0,#\\r\nmovk x0,#0x2222,lsl #48\ndup v\\r\\().2d,x0\n.endm\n"
".irp r,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31\nV \\r\n.endr\n"
".irp r,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,19,20,21,22,23,24,25,26,27,28\nK \\r\n.endr\n"
"mov x0,xzr\ncmp x0,x0\n" // Z and C set: 6
".globl _loop_start\n_loop_start:\nldr x0,[sp,#160]\nldr w0,[x0]\ncbz w0,_loop_start\n.globl _loop_end\n_loop_end:\nb 2f\n"
".globl _detour\n_detour:\nldr x0,[sp,#168]\nldr x30,[x0]\nadd x30,x30,#1\nstr x30,[x0]\nb _loop_start\n"
"2:\nmov x0,xzr\ncset x30,ne\norr x0,x0,x30\ncset x30,cc\norr x0,x0,x30\n"
".irp r,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,19,20,21,22,23,24,25,26,27,28\n"
"movz x30,#\\r\nmovk x30,#0x1111,lsl #48\neor x30,x30,x\\r\norr x0,x0,x30\n.endr\n"
".irp r,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31\n"
"movz x30,#\\r\nmovk x30,#0x2222,lsl #48\numov x1,v\\r\\().d[1]\neor x30,x30,x1\norr x0,x0,x30\n.endr\n"
"ldp x19,x20,[sp,#16]\nldp x21,x22,[sp,#32]\nldp x23,x24,[sp,#48]\nldp x25,x26,[sp,#64]\nldp x27,x28,[sp,#80]\n"
"ldp d8,d9,[sp,#96]\nldp d10,d11,[sp,#112]\nldp d12,d13,[sp,#128]\nldp d14,d15,[sp,#144]\nldp x29,x30,[sp],#176\nret\n");

static void* run(void* p)
{
	stack_t ss = { .ss_sp = p, .ss_size = sizeof(alt[0]) };
	long mine = 0;
	pthread_setspecific(key, p);
	sigaltstack(&ss, NULL);
	if (spin(&stop_, &mine)) bad = 5;
	__atomic_add_fetch(&moved, mine, __ATOMIC_RELAXED);
	return NULL;
}

int main(void)
{
	struct sigaction sa = { .sa_sigaction = handler, .sa_flags = SA_SIGINFO | SA_ONSTACK | SA_RESTART };
	pthread_t t[4];
	sigfillset(&sa.sa_mask);
	pthread_key_create(&key, NULL);
	sigaction(SIGURG, &sa, NULL);
	for (long i = 0; i < 4; i++) pthread_create(&t[i], NULL, run, alt[i]);
	usleep(200000);
	for (int i = 0; i < 20000 && !bad; i++) pthread_kill(t[i % 4], SIGURG);
	usleep(100000);
	stop_ = 1;
	for (int i = 0; i < 4; i++) pthread_join(t[i], NULL);
	int ok = !bad && inside > 100 && moved == inside;
	printf("%s signal-registers: bad %d, handled %ld, in the loop %ld, detours %ld\n", ok ? "ok  " : "FAIL", bad, handled, inside, moved);
	return !ok;
}
