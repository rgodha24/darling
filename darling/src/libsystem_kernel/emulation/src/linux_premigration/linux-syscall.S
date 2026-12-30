.text

#if defined(__ppc__)
// linux_syscall() converts some arguments first (common/linux_abi.c)
#define _linux_syscall _linux_syscall_direct
#endif

.globl _linux_syscall
.private_extern _linux_syscall

#if defined(__aarch64__) || defined(__arm64__)
.p2align 2
#endif
_linux_syscall:

#if defined(__x86_64__)

	movl	8(%rsp), %eax
	movq	%rcx, %r10
	syscall
	ret

#elif defined(__i386__)

	// The syscalls that change how signals are handled may belong to the loader, which then keeps
	// the handlers itself (see __linux_signal_syscall).
	mov		28(%esp), %eax
	cmp		$174, %eax	// rt_sigaction
	je		1f
	cmp		$175, %eax	// rt_sigprocmask
	je		1f
	cmp		$186, %eax	// sigaltstack
	jne		___linux_syscall_kernel
1:
	jmp		___linux_signal_syscall

// The same, always to the kernel.
.globl ___linux_syscall_kernel
.private_extern ___linux_syscall_kernel
___linux_syscall_kernel:

	// With 32in64, we cannot use sysenter, because our process doesn't have a 32-bit VDSO mapped
	// and sysenter needs that for returning to user space.

	// eax, ecx and edx are caller saved, the rest is calee saved
	push	%ebx
	push	%esi
	push	%edi
	push	%ebp

	mov		20(%esp), %ebx
	mov		24(%esp), %ecx
	mov		28(%esp), %edx
	mov		32(%esp), %esi
	mov		36(%esp), %edi
	mov		40(%esp), %ebp
	mov		44(%esp), %eax

	int		$0x80

	pop		%ebp
	pop		%edi
	pop		%esi
	pop		%ebx
	ret

#elif 0 //defined(__i386__)

	push	%ebp
	push	%ebx
	push	%esi
	push	%edi
	call	1f
1:
	pop		%ebp
	addl	$(2f-1b), %ebp
	push	%ebp
	push	%ecx
	push	%edx
	movl	28+28(%esp), %eax
	movl	4+28(%esp), %ebx
	movl	8+28(%esp), %ecx
	movl	12+28(%esp), %edx
	movl	16+28(%esp), %esi
	movl	20+28(%esp), %edi
	push	%ebp
	movl	24+28(%esp), %ebp
	movl	%ebp, -4(%esp)
	movl	%esp, %ebp
	sysenter
2:
	pop %edi
	pop %esi
	pop %ebx
	pop %ebp
	ret

#elif defined(__aarch64__)

	// ARM64 Linux syscall convention:
	// syscall number in x8, arguments in x0-x5, return value in x0
	// In the C calling convention, the 7th argument (syscall number) is in x6
	mov  x8, x6
	svc  #0
	ret

#elif defined(__ppc__)

	// mldr's ppc backend takes the i386 Linux system calls (in little-endian) through "sc 1", the Darling-private
	// system call: the number in r0 and the arguments in r3-r8. In the C calling convention, the arguments are in
	// r3-r8 already, and the number (the 7th argument) is in r9.
	mr r0, r9
	.long 0x44000022
	blr

#else

#	error Missing assembly!

#endif

// int linux_bind_in_directory(int directory, int fd, const void* addr, int len, int* result)
//
// Binds `fd` with `directory` as the working directory. That belongs to the whole process, so it takes a thread that does
// not share it (clone without CLONE_FS), and which lives for these two calls. It runs on the stack of its creator, which
// waits (CLONE_VFORK), so it must not touch the stack, and signals have to be blocked. Returns a negative error if there
// is no such thread.
// CLONE_VM | CLONE_FILES | CLONE_SIGHAND | CLONE_VFORK | CLONE_THREAD | CLONE_SYSVSEM
#define BIND_CLONE_FLAGS 0x54d00

.globl _linux_bind_in_directory
.private_extern _linux_bind_in_directory

#if defined(__aarch64__) || defined(__arm64__)
.p2align 2
#endif
_linux_bind_in_directory:

#if defined(__x86_64__)

	push	%rbx
	push	%rbp
	push	%r12
	push	%r13
	push	%r14
	movl	%edi, %ebx
	movl	%esi, %ebp
	movq	%rdx, %r12
	movl	%ecx, %r13d
	movq	%r8, %r14
	movl	$56, %eax	// clone
	movl	$BIND_CLONE_FLAGS, %edi
	xorl	%esi, %esi
	xorl	%edx, %edx
	xorl	%r10d, %r10d
	xorl	%r8d, %r8d
	syscall
	testl	%eax, %eax
	jz		1f
	pop		%r14
	pop		%r13
	pop		%r12
	pop		%rbp
	pop		%rbx
	ret
1:
	movl	$81, %eax	// fchdir
	movl	%ebx, %edi
	syscall
	testl	%eax, %eax
	jnz		2f
	movl	$49, %eax	// bind
	movl	%ebp, %edi
	movq	%r12, %rsi
	movl	%r13d, %edx
	syscall
2:
	movl	%eax, (%r14)
	movl	$60, %eax	// exit
	xorl	%edi, %edi
	syscall
	ud2

#elif defined(__i386__)

	push	%ebx
	push	%esi
	push	%edi
	push	%ebp
	movl	$120, %eax	// clone
	movl	$BIND_CLONE_FLAGS, %ebx
	xorl	%ecx, %ecx
	xorl	%edx, %edx
	xorl	%esi, %esi
	xorl	%edi, %edi
	int		$0x80
	testl	%eax, %eax
	jz		1f
	pop		%ebp
	pop		%edi
	pop		%esi
	pop		%ebx
	ret
1:
	movl	$133, %eax	// fchdir
	movl	20(%esp), %ebx
	int		$0x80
	testl	%eax, %eax
	jnz		2f
	movl	$361, %eax	// bind
	movl	24(%esp), %ebx
	movl	28(%esp), %ecx
	movl	32(%esp), %edx
	int		$0x80
2:
	movl	36(%esp), %ebx
	movl	%eax, (%ebx)
	movl	$1, %eax	// exit
	xorl	%ebx, %ebx
	int		$0x80
	ud2

#elif defined(__aarch64__)

	mov		w9, w0
	mov		w10, w1
	mov		x11, x2
	mov		w12, w3
	mov		x13, x4
	mov		w0, #(BIND_CLONE_FLAGS & 0xffff)
	movk	w0, #(BIND_CLONE_FLAGS >> 16), lsl #16
	mov		x1, #0
	mov		x2, #0
	mov		x3, #0
	mov		x4, #0
	mov		x8, #220	// clone
	svc		#0
	cbz		x0, 1f
	ret
1:
	mov		w0, w9
	mov		x8, #50		// fchdir
	svc		#0
	cbnz	x0, 2f
	mov		w0, w10
	mov		x1, x11
	mov		w2, w12
	mov		x8, #200	// bind
	svc		#0
2:
	str		w0, [x13]
	mov		x0, #0
	mov		x8, #93		// exit
	svc		#0
	brk		#0

#elif defined(__ppc__)

	li		r3, -38		// ENOSYS: mldr's ppc backend has no clone that shares the stack
	blr

#endif
