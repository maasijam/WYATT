// WYATT launcher - starts a firmware image exactly like the Daisy bootloader does
//
// The Daisy bootloader (v6) starts a program in three steps: it copies the program to its place in the
// AXI SRAM, leaves a note in the backup SRAM (System::boot_info: status JUMP and the address of the vector
// table) and resets the chip. Right after the reset it finds the note, removes it and jumps to the program.
// The memory survives the reset, all peripherals are back in their reset state.
//
// The launcher does the first two steps itself with another program. So a firmware finds the same
// conditions as if it had been flashed directly, and the next reset or power-up shows the launcher again.
#include "launch.h"
#include "fw_image.h"
#include "daisy_seed.h"
#include <cstring>

using namespace daisy;

namespace launch {

bool Supported() { return System::GetBootloaderVersion() >= System::BootInfo::Version::v6_0; }

// Runs from the ITCM, because it overwrites the launcher in the AXI SRAM. Position independent, no calls.
//   r0 source, r1 start of the AXI SRAM, r2 end of the image, r3 end of the AXI SRAM (all 8-byte aligned)
//
// The SRAM behind the image is filled with 0xFF: firmwares linked with the daisy.lds of WYATT have their
// boot_info there, uninitialized. Zeros left behind by the launcher would read as "bootloader older than
// v6", and the firmware would skip the setup of clocks and SDRAM.
//
// Writing whole 64-bit words up to the end also matters for the ECC of the AXI SRAM, an incomplete word
// could get lost in the reset.
__attribute__((naked, noinline, used, aligned(8), section(".text.launch_stub"))) static void stub()
{
    __asm volatile(
        ".syntax unified          \n"
        "1: ldrd  r4, r5, [r0], #8\n"
        "   strd  r4, r5, [r1], #8\n"
        "   cmp   r1, r2          \n"
        "   blo   1b              \n"
        "   mov   r4, #0xFFFFFFFF \n"
        "   mov   r5, r4          \n"
        "2: cmp   r1, r3          \n"
        "   bhs   3f              \n"
        "   strd  r4, r5, [r1], #8\n"
        "   b     2b              \n"
        "3: dsb                   \n"
        "   ldr   r0, 5f          \n" // boot_info: status, data, version (stays as it is)
        "   ldr   r1, 6f          \n"
        "   ldr   r2, 7f          \n"
        "   str   r2, [r0, #4]    \n"
        "   str   r1, [r0, #0]    \n"
        "   dsb                   \n"
        "   ldr   r1, [r0, #8]    \n" // write the version again: the backup SRAM keeps the last word
        "   str   r1, [r0, #8]    \n" // in a buffer until the next access
        "   dsb                   \n"
        "   ldr   r1, [r0, #0]    \n"
        "   ldr   r0, 8f          \n" // SCB->AIRCR = SYSRESETREQ
        "   ldr   r1, 9f          \n"
        "   str   r1, [r0]        \n"
        "   dsb                   \n"
        "4: b     4b              \n"
        "   .balign 4             \n"
        "5: .word 0x38800000      \n"
        "6: .word 0xDEADBEEF      \n"
        "7: .word 0x24000000      \n"
        "8: .word 0xE000ED0C      \n"
        "9: .word 0x05FA0004      \n"
        "   .global launch_stub_end\n"
        "launch_stub_end:         \n");
}
extern "C" const uint8_t launch_stub_end[];

static_assert((uint32_t)System::BootInfo::Type::JUMP == 0xDEADBEEF, "boot_info changed in libDaisy");

[[noreturn]] void Start(const uint8_t* image, uint32_t size)
{
    __disable_irq();
    SysTick->CTRL = 0;
    // image and boot_info must be in the memory, not in the cache. The stack is in the DTCM (not cached).
    SCB_DisableDCache();
    SCB_DisableICache();

    const uint32_t code = reinterpret_cast<uint32_t>(&stub) & ~1u;
    const uint32_t len  = reinterpret_cast<uint32_t>(launch_stub_end) - code;
    const uint32_t dest = 0x00000100; // ITCM
    // the compiler must not see a write close to address 0
    volatile uint32_t* d;
    __asm volatile("mov %0, %1" : "=r"(d) : "r"(dest));
    const volatile uint32_t* s = reinterpret_cast<const volatile uint32_t*>(code);
    for (uint32_t i = 0; i < (len + 3) / 4; i++) d[i] = s[i];
    __DSB();
    __ISB();

    typedef void (*Stub)(uint32_t src, uint32_t dst, uint32_t image_end, uint32_t ram_end);
    reinterpret_cast<Stub>(dest | 1u)(reinterpret_cast<uint32_t>(image), fw::kSramBase,
                                      fw::kSramBase + ((size + 7) & ~7u), fw::kSramBase + fw::kSramSize);
    while (true) {}
}

} // namespace launch
