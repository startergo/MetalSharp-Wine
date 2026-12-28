/* archs: i686 x86_64 aarch64 */
/* A program that can't handle its exceptions any more must end, not hang. AquaMark3's copy protection frees its own
 * memory when the program closes, exception handler included, and Windows ends the process once the stack is used up.
 * A plain stack overflow must still reach the program's handler. Exit status 0 when both work. */
#include <windows.h>
#include <stdio.h>
#include <string.h>

#ifdef __i386__
/* every exception calls a handler that was freed, which raises the next exception */
static void freed_handler(void)
{
    void *frame[2];
    BYTE *code = VirtualAlloc( NULL, 4096, MEM_COMMIT, PAGE_EXECUTE_READWRITE );

    memcpy( code, "\xb8\x01\x00\x00\x00\xc3", 6 );  /* mov $1,%eax; ret */
    frame[1] = code;
    __asm__ __volatile__( "movl %%fs:0,%%eax\n\tmovl %%eax,(%0)\n\tmovl %0,%%fs:0" : : "r" (frame) : "eax", "memory" );
    VirtualFree( code, 0, MEM_RELEASE );
    *(volatile int *)0x10 = 0;
}
#endif

static LONG CALLBACK overflow_handler( EXCEPTION_POINTERS *ptrs )
{
    if (ptrs->ExceptionRecord->ExceptionCode == EXCEPTION_STACK_OVERFLOW) TerminateProcess( GetCurrentProcess(), 42 );
    return EXCEPTION_CONTINUE_SEARCH;
}

static int __attribute__((noinline)) recurse( volatile int *depth )
{
    volatile int buffer[64];
    if (*depth < 0) return 0;
    buffer[*depth & 63] = ++*depth;
    return recurse( depth ) + buffer[*depth & 63];
}

static int run( const char *name, DWORD expected )
{
    STARTUPINFOA si = { sizeof(si) };
    PROCESS_INFORMATION pi;
    char path[MAX_PATH], cmdline[MAX_PATH + 32];
    DWORD code = 0, start = GetTickCount();
    int ok;

    GetModuleFileNameA( NULL, path, sizeof(path) );
    snprintf( cmdline, sizeof(cmdline), "\"%s\" %s", path, name );
    if (!CreateProcessA( NULL, cmdline, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi ))
    {
        printf( "%s: can't start, error %lu\n", name, GetLastError() );
        return 1;
    }
    if (WaitForSingleObject( pi.hProcess, 20000 ))
    {
        printf( "%-10s FAILED: hangs\n", name );
        TerminateProcess( pi.hProcess, 1 );
        return 1;
    }
    GetExitCodeProcess( pi.hProcess, &code );
    ok = expected ? code == expected : code != 0;
    printf( "%-10s %s: ended after %lu ms, exit code %#lx\n", name, ok ? "ok" : "FAILED", GetTickCount() - start, code );
    return !ok;
}

int main( int argc, char **argv )
{
    int depth = 0, failures = 0;

    SetErrorMode( SEM_NOGPFAULTERRORBOX );
    if (argc > 1)
    {
#ifdef __i386__
        if (!strcmp( argv[1], "freed" )) freed_handler();
#endif
        AddVectoredExceptionHandler( 1, overflow_handler );
        return recurse( &depth );
    }
    setvbuf( stdout, NULL, _IONBF, 0 );
#ifdef __i386__
    failures += run( "freed", 0 );
#endif
    failures += run( "overflow", 42 );
    printf( "%d failed\n", failures );
    return failures != 0;
}
