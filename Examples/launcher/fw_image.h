// WYATT launcher - checks on firmware images (no hardware access)
#pragma once
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace fw {

static constexpr uint32_t kSramBase = 0x24000000;  // BOOT_SRAM programs run from here
static constexpr uint32_t kSramSize = 512 * 1024;
static constexpr uint32_t kMaxImage = 480 * 1024;  // limit of the Daisy bootloader
static constexpr uint32_t kMinImage = 1024;
static constexpr int      kNameLen  = 64;          // file name including the terminating zero

enum class Check { Ok, TooSmall, TooLarge, NotSram, BadStack };

// Looks at the first two words of the vector table: initial stack pointer and reset handler
inline Check CheckImage(uint32_t sp, uint32_t reset, uint32_t size)
{
    if (size < kMinImage) return Check::TooSmall;
    if (size > kMaxImage) return Check::TooLarge;
    // thumb address inside the image: programs for the internal flash or QSPI are rejected here
    if (!(reset & 1) || reset < kSramBase || reset >= kSramBase + size) return Check::NotSram;
    const bool dtcm = sp > 0x20000000 && sp <= 0x20020000;
    const bool axi  = sp > kSramBase && sp <= kSramBase + kSramSize;
    if ((sp & 3) || !(dtcm || axi)) return Check::BadStack;
    return Check::Ok;
}

inline const char* CheckText(Check c)
{
    switch (c) {
        case Check::Ok: return "OK";
        case Check::TooSmall: return "File too small";
        case Check::TooLarge: return "File too large (max. 480 KB)";
        case Check::NotSram: return "Not a BOOT_SRAM firmware";
        case Check::BadStack: return "Not a valid firmware";
    }
    return "";
}

// CRC-32 (zlib), continue with the previous result as crc
inline uint32_t Crc32(const uint8_t* p, size_t n, uint32_t crc = 0)
{
    static const uint32_t t[16] = {
        0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC, 0x76DC4190, 0x6B6B51F4, 0x4DB26158, 0x5005713C,
        0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C, 0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C };
    crc = ~crc;
    while (n--) {
        crc ^= *p++;
        crc = (crc >> 4) ^ t[crc & 15];
        crc = (crc >> 4) ^ t[crc & 15];
    }
    return ~crc;
}

// "x.bin", but no hidden files (macOS writes "._x.bin" next to every copied file)
inline bool IsBinName(const char* name)
{
    const size_t len = std::strlen(name);
    if (len < 5 || len >= (size_t)kNameLen || name[0] == '.') return false;
    const char* e = name + len - 4;
    return e[0] == '.' && std::tolower((unsigned char)e[1]) == 'b' && std::tolower((unsigned char)e[2]) == 'i'
           && std::tolower((unsigned char)e[3]) == 'n';
}

// Sort order: ignores case, numbers by value (0.9 before 0.10)
inline bool NameLess(const char* a, const char* b)
{
    while (*a && *b) {
        const unsigned char ca = (unsigned char)*a, cb = (unsigned char)*b;
        if (std::isdigit(ca) && std::isdigit(cb)) {
            while (*a == '0') a++;
            while (*b == '0') b++;
            size_t la = 0, lb = 0;
            while (std::isdigit((unsigned char)a[la])) la++;
            while (std::isdigit((unsigned char)b[lb])) lb++;
            if (la != lb) return la < lb;
            const int c = std::strncmp(a, b, la);
            if (c) return c < 0;
            a += la;
            b += lb;
            continue;
        }
        const int la = std::tolower(ca), lb = std::tolower(cb);
        if (la != lb) return la < lb;
        a++;
        b++;
    }
    return !*a && *b;
}

} // namespace fw
