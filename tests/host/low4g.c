/* Host probe (arm64 macOS, not a Windows program): can this process use the low 4GB that i386 Windows
 * code needs? Mirrors what ntdll's virtual_init() does: release PAGEZERO below 4GB, then map there.
 * Exit status: 0 mapped, 1 not mappable. A process killed at launch was refused by the kernel or AMFI.
 *
 *   clang -arch arm64 -mmacosx-version-min=15.0 low4g.c -o low4g
 *   codesign -f -s - --entitlements <plist with com.apple.developer.cross-architecture-support> low4g
 */
#include <errno.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

int main(void)
{
    mach_vm_address_t addr = 0;
    mach_vm_size_t size = 0;
    vm_region_basic_info_data_64_t info;
    mach_msg_type_number_t count = VM_REGION_BASIC_INFO_COUNT_64;
    mach_port_t object;
    kern_return_t kr;
    char *want = (char *)0x400000, *got;  /* the usual i386 image base */

    printf( "page size %d\n", getpagesize() );
    kr = mach_vm_region( mach_task_self(), &addr, &size, VM_REGION_BASIC_INFO_64, (vm_region_info_t)&info, &count, &object );
    if (!kr) printf( "first region %#llx-%#llx prot %d\n", addr, addr + size, info.protection );

    if (!kr && addr < 0x100000000ull)
    {
        mach_vm_address_t end = addr + size < 0x100000000ull ? addr + size : 0x100000000ull;
        if (munmap( (void *)addr, end - addr )) printf( "munmap: %s\n", strerror( errno ));
    }
    got = mmap( want, 0x10000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0 );  /* a hint, not MAP_FIXED */
    if (got == MAP_FAILED) printf( "mmap: %s\n", strerror( errno ));
    else printf( "asked for %p, got %p\n", (void *)want, (void *)got );
    if (got != want) { puts( "low 4GB: not available" ); return 1; }
    got[0] = 1;
    puts( "low 4GB: available" );
    return 0;
}
