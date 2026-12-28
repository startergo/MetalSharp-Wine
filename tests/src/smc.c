/* archs: i686 */
/* Programs that run without DEP execute code in memory that isn't marked executable, and copy protections
 * (AquaMark3's, for one) rewrite such code all the time without telling anyone. Every rewrite must take effect on the
 * next run. Exit status 0 when all do. */
#include <windows.h>
#include <stdio.h>
#include <string.h>

typedef int (__cdecl *func)(void);
typedef int (__cdecl *func2)( int, int );

static int failures;

static void check( const char *mem, const char *name, int ok, int got, int expected )
{
    printf( "%-18s %-26s %s", mem, name, ok ? "ok" : "FAILED" );
    if (!ok) printf( ": got %d, expected %d", got, expected );
    printf( "\n" );
    fflush( stdout );
    if (!ok) failures++;
}

/* code in an image section that isn't executable, next to data */
__attribute__((section(".rwcode"), aligned(4096))) static BYTE image_page[4096] = { 1 };
__attribute__((section(".rwcode"), aligned(4096))) static BYTE image_page2[4096] = { 1 };

static void put_mov_ret( BYTE *p, int value )
{
    p[0] = 0xb8; memcpy( p + 1, &value, 4 ); p[5] = 0xc3;  /* mov $value,%eax; ret */
}

static void put_jmp( BYTE *p, BYTE *target )
{
    int rel = target - (p + 5);
    p[0] = 0xe9; memcpy( p + 1, &rel, 4 );
}

static void test_memory( const char *mem, BYTE *page, DWORD prot )
{
    int i, got, expected;
    DWORD *old_prot = (DWORD *)(page + 0x800);
    static const BYTE self_patch[] =
    {
        0x8b,0x44,0x24,0x04,            /* mov 4(%esp),%eax */
        0xe8,0,0,0,0,                   /* call 1f */
        0x59,                           /* 1: pop %ecx */
        0x89,0x41,0x04,                 /* mov %eax,4(%ecx), the immediate below */
        0xb8,0,0,0,0,                   /* mov $0,%eax */
        0xc3                            /* ret */
    };
    static const BYTE counter[] =
    {
        0x8b,0x4c,0x24,0x04,            /* mov 4(%esp),%ecx */
        0x8b,0x54,0x24,0x08,            /* mov 8(%esp),%edx */
        0xff,0x02,                      /* 1: incl (%edx) */
        0x49,                           /* dec %ecx */
        0x75,0xfb,                      /* jnz 1b */
        0x8b,0x02,                      /* mov (%edx),%eax */
        0xc3                            /* ret */
    };

    /* rewritten by code elsewhere */
    for (i = 1, got = expected = 0; i <= 100 && got == expected; i++)
    {
        put_mov_ret( page, expected = i );
        got = ((func)page)();
    }
    check( mem, "rewritten immediate", got == expected, got, expected );

    /* a dispatcher that jumps to another function each time */
    put_mov_ret( page + 0x100, 1000 );
    put_mov_ret( page + 0x120, 2000 );
    for (i = 0, got = expected = 0; i < 100 && got == expected; i++)
    {
        put_jmp( page + 0x140, page + (i & 1 ? 0x120 : 0x100) );
        expected = i & 1 ? 2000 : 1000;
        got = ((func)(page + 0x140))();
    }
    check( mem, "rewritten jump", got == expected, got, expected );

    /* rewrites its own next instruction */
    memcpy( page + 0x200, self_patch, sizeof(self_patch) );
    /* the pop is at +9, the immediate at +14 */
    page[0x200 + 12] = 14 - 9;
    for (i = 1, got = expected = 0; i <= 100 && got == expected; i++)
        got = ((func2)(page + 0x200))( expected = i * 3, 0 );
    check( mem, "rewrites itself", got == expected, got, expected );

    /* writes data in its own page, often: must also make progress */
    memcpy( page + 0x300, counter, sizeof(counter) );
    *(int *)(page + 0x900) = 0;
    got = ((func2)(page + 0x300))( 2000, (int)(ULONG_PTR)(page + 0x900) );
    check( mem, "data next to code", got == 2000, got, 2000 );

    /* system call that writes next to code that just ran */
    for (i = 1, got = 1; i <= 100 && got; i++)
    {
        put_mov_ret( page, i );
        if (((func)page)() != i) got = 0;
        *old_prot = 0xdeadbeef;
        put_mov_ret( page + 0x20, i );
        if (((func)(page + 0x20))() != i) got = 0;
        if (!VirtualProtect( page, 1, prot, old_prot ) || *old_prot == 0xdeadbeef) got = 0;
    }
    check( mem, "VirtualProtect result", got == 1, got, 1 );

    for (i = 1, got = expected = 0; i <= 100 && got == expected; i++)
    {
        put_mov_ret( page, expected = -i );
        got = ((func)page)();
    }
    check( mem, "rewritten after protect", got == expected, got, expected );
}

int main(void)
{
    LONG (WINAPI *set_info)( HANDLE, ULONG, void *, ULONG ) =
        (void *)GetProcAddress( GetModuleHandleA( "ntdll" ), "NtSetInformationProcess" );
    ULONG flags = 2; /* MEM_EXECUTE_OPTION_ENABLE: turn DEP off */
    BYTE stack[8192];
    BYTE *mem;
    LONG status;

    mem = VirtualAlloc( NULL, 8192, MEM_COMMIT, PAGE_EXECUTE_READWRITE );
    test_memory( "RWX, DEP on", mem, PAGE_EXECUTE_READWRITE );

    if ((status = set_info( GetCurrentProcess(), 34 /* ProcessExecuteFlags */, &flags, sizeof(flags) )))
    {
        printf( "can't turn DEP off: %08lx\n", status );
        return 1;
    }
    mem = VirtualAlloc( NULL, 8192, MEM_COMMIT, PAGE_EXECUTE_READWRITE );
    test_memory( "RWX", mem, PAGE_EXECUTE_READWRITE );
    mem = VirtualAlloc( NULL, 8192, MEM_COMMIT, PAGE_READWRITE );
    test_memory( "RW", mem, PAGE_READWRITE );
    mem = HeapAlloc( GetProcessHeap(), 0, 8192 );
    test_memory( "heap", (BYTE *)(((ULONG_PTR)mem + 4095) & ~4095), PAGE_READWRITE );
    test_memory( "stack", (BYTE *)(((ULONG_PTR)stack + 4095) & ~4095), PAGE_READWRITE );
    test_memory( "image", image_page, PAGE_READWRITE );
    test_memory( "image, 2nd page", image_page2, PAGE_READWRITE );

    printf( "%d failed\n", failures );
    return failures != 0;
}
