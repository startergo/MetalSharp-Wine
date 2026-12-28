/* What macOS lets a process do with writable+executable pages, plain and MAP_JIT.
 * Build it, sign it with the entitlements to test, and run it. */
#include <errno.h>
#include <pthread.h>
#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include <libkern/OSCacheControl.h>

#define ANON (MAP_PRIVATE | MAP_ANON)
#define RW   (PROT_READ | PROT_WRITE)
#define RX   (PROT_READ | PROT_EXEC)
#define RWX  (RW | PROT_EXEC)

static sigjmp_buf env;
static void on_fault( int sig ) { siglongjmp( env, sig ); }

/* mov w0, #42 ; ret */
static const unsigned int code[2] = { 0x52800540, 0xd65f03c0 };

static const char *try_write( void *p )
{
    if (sigsetjmp( env, 1 )) return "fault";
    memcpy( p, code, sizeof(code) );
    return "ok";
}

static const char *try_exec( void *p )
{
    sys_icache_invalidate( p, sizeof(code) );
    if (sigsetjmp( env, 1 )) return "fault";
    return ((int (*)(void))p)() == 42 ? "ok" : "wrong";
}

static void protect( const char *what, void *p, size_t size, int prot )
{
    int ret = mprotect( p, size, prot );
    printf( "  mprotect %-4s %s", what, ret ? strerror( errno ) : "ok" );
    pthread_jit_write_protect_np( 0 );
    printf( " | jit writes on: write %s, exec %s", try_write( p ), try_exec( p ) );
    pthread_jit_write_protect_np( 1 );
    printf( " | off: write %s, exec %s\n", try_write( p ), try_exec( p ) );
}

static void test( const char *name, int prot, int flags )
{
    size_t page = getpagesize();
    char *p = mmap( NULL, 4 * page, prot, ANON | flags, -1, 0 );

    printf( "%s: mmap %s\n", name, p == MAP_FAILED ? strerror( errno ) : "ok" );
    if (p == MAP_FAILED) return;
    pthread_jit_write_protect_np( 0 );
    try_write( p );
    protect( "RWX", p, page, RWX );
    protect( "RX", p, page, RX );
    protect( "RW", p, page, RW );
    protect( "RX", p, page, RX );
    protect( "NONE", p, page, PROT_NONE );
    protect( "RWX", p, page, RWX );
    munmap( p, 4 * page );
}

int main(void)
{
    size_t page = getpagesize();
    char *p;

    signal( SIGBUS, on_fault );
    signal( SIGSEGV, on_fault );
    signal( SIGILL, on_fault );
    setvbuf( stdout, NULL, _IONBF, 0 );

    printf( "page size %zu\n", page );
    test( "plain RW", RW, 0 );
    test( "plain RWX", RWX, 0 );
    test( "MAP_JIT RWX", RWX, MAP_JIT );
    test( "MAP_JIT RW", RW, MAP_JIT );

    p = mmap( NULL, 4 * page, RW, ANON, -1, 0 );
    printf( "MAP_JIT|MAP_FIXED over a mapping: %s\n",
            mmap( p, page, RWX, ANON | MAP_FIXED | MAP_JIT, -1, 0 ) == MAP_FAILED ? strerror( errno ) : "ok" );
    munmap( p, 4 * page );
    printf( "MAP_JIT with a free address as hint: %s\n",
            mmap( p, page, RWX, ANON | MAP_JIT, -1, 0 ) == p ? "placed there" : "placed elsewhere or refused" );
    return 0;
}
