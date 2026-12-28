/* archs: i686 */
/* The exceptions behind instructions that copy protections (AquaMark3's, for one) execute on purpose: BOUND out of
 * range and "int 1" must raise what Windows raises, at the instruction's own address. Exit status 0 when all match. */
#include <windows.h>
#include <stdio.h>

static EXCEPTION_RECORD rec;
static DWORD rec_eip, resume_eip;
static int count;

static LONG CALLBACK handler( EXCEPTION_POINTERS *ptrs )
{
    rec = *ptrs->ExceptionRecord;
    rec_eip = ptrs->ContextRecord->Eip;
    count++;
    ptrs->ContextRecord->Eip = resume_eip;
    return EXCEPTION_CONTINUE_EXECUTION;
}

static int failures;

static void check( const char *name, DWORD insn, DWORD code, DWORD params )
{
    int ok = count == (code != 0);
    if (ok && code)
        ok = rec.ExceptionCode == code && (DWORD)(ULONG_PTR)rec.ExceptionAddress == insn && rec_eip == insn &&
             rec.NumberParameters == params &&
             (params != 2 || (!rec.ExceptionInformation[0] && rec.ExceptionInformation[1] == 0xffffffff));
    printf( "%-14s %s: exceptions=%d", name, ok ? "ok" : "FAILED", count );
    if (count)
        printf( " code=%08lx address=insn%+ld eip=insn%+ld params=%lu", rec.ExceptionCode,
                (LONG)((DWORD)(ULONG_PTR)rec.ExceptionAddress - insn), (LONG)(rec_eip - insn), rec.NumberParameters );
    printf( "\n" );
    if (!ok) failures++;
    count = 0;
}

#define BOUND ".byte 0x62,0x01"  /* boundl %eax,(%ecx), which clang's assembler doesn't accept in AT&T syntax */

#define RUN( name, code, params, insn_text, ... ) do { \
        DWORD insn; \
        __asm__ volatile( "movl $2f,%1\n\tmovl $1f,%0\n1:\t" insn_text "\n2:" : "=m" (insn), "=m" (resume_eip) : __VA_ARGS__ ); \
        check( name, insn, code, params ); \
    } while (0)

int main(void)
{
    static const LONG bounds[2] = { -5, 8 };
    static const SHORT bounds16[2] = { -5, 8 };

    AddVectoredExceptionHandler( 1, handler );
    RUN( "bound inside", 0, 0, BOUND, "c" (bounds), "m" (bounds), "a" (8) );
    RUN( "bound above", EXCEPTION_ARRAY_BOUNDS_EXCEEDED, 0, BOUND, "c" (bounds), "m" (bounds), "a" (9) );
    RUN( "bound below", EXCEPTION_ARRAY_BOUNDS_EXCEEDED, 0, BOUND, "c" (bounds), "m" (bounds), "a" (-6) );
    RUN( "bound 16-bit", EXCEPTION_ARRAY_BOUNDS_EXCEEDED, 0, ".byte 0x66;" BOUND, "c" (bounds16), "m" (bounds16), "a" (0x10009) );
    RUN( "int 1", EXCEPTION_ACCESS_VIOLATION, 2, ".byte 0xcd,0x01", "a" (0) );
    printf( "%d failed\n", failures );
    return failures != 0;
}
