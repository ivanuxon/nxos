/* Minimal freestanding i386 ET_EXEC fixture. It is a format test, not yet runnable in-kernel. */
.section .text
.global _start
.type _start, @function
_start:
    jmp _start
.size _start, .-_start
