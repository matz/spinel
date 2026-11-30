#if defined(__APPLE__)
#define SYMBOL(name) _##name
#else
#define SYMBOL(name) name
#endif
	.text
	.globl SYMBOL(assembly_answer)
SYMBOL(assembly_answer):
#if defined(__aarch64__)
	mov w0, #42
	ret
#elif defined(__x86_64__)
	movl $42, %eax
	ret
#else
#error "assembly_answer: no implementation for this architecture"
#endif
#if defined(__ELF__)
	.section .note.GNU-stack,"",%progbits
#endif
