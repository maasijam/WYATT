// WYATT hwtest - memory of the Daisy Seed: SDRAM (64 MB) and QSPI flash (8 MB)
#include "memory.h"
#include <cstdio>
#include <cstring>

using namespace daisy;

namespace app {
namespace memory {

// ---------------------------------------------------------------------------
// SDRAM: every word gets a value that depends on its address, then the same with all bits inverted
// ---------------------------------------------------------------------------
static constexpr uint32_t kWords = 64 * 1024 * 1024 / 4;
static constexpr uint32_t kStep  = 1024 * 1024 / 4; // much larger than the cache
static uint32_t DSY_SDRAM_BSS sdram[kWords];

static Result   result_ = { Run::IDLE, 0, 0, 0, "", "" };
static uint32_t word_   = 0;
static int      pass_   = 0; // 0 write, 1 read, 2 write inverted, 3 read inverted

const Result& TestResult() { return result_; }

static void sdram_step()
{
    volatile uint32_t* p      = sdram;
    const uint32_t     invert = pass_ >= 2 ? 0xFFFFFFFFu : 0u;
    if (pass_ % 2 == 0)
        for (uint32_t i = word_; i < word_ + kStep; i++) p[i] = (i * 2654435761u) ^ invert;
    else
        for (uint32_t i = word_; i < word_ + kStep; i++)
            if (p[i] != ((i * 2654435761u) ^ invert)) {
                if (result_.sdram_errors == 0) result_.first_error = i * 4;
                result_.sdram_errors++;
            }
    word_ += kStep;
    if (word_ >= kWords) {
        word_ = 0;
        pass_++;
    }
    result_.progress = pass_ * 25 + (int)(word_ / (kWords / 25));
}

// ---------------------------------------------------------------------------
// QSPI flash: 4 KB at the start of the last 64 KB. No WYATT firmware uses them, and the old content is written back anyway.
// Not the very end: the STM32H7 cannot read the last bytes of the memory-mapped flash reliably (ST errata sheet ES0392,
// "Memory-mapped read of last memory byte fails")
// ---------------------------------------------------------------------------
static constexpr uint32_t kFlashOffset = 0x7F0000;
static constexpr uint32_t kSector      = 0x1000;
static uint8_t            backup[kSector], work[kSector];
static char               details[48]; // of the last failed comparison, "" = none

static bool erase()
{
    return hw.seed.qspi.Erase(kFlashOffset, kFlashOffset + kSector) == QSPIHandle::Result::OK;
}
static bool is_equal(const uint8_t* data)
{
    uint8_t* flash = static_cast<uint8_t*>(hw.seed.qspi.GetData(kFlashOffset));
    dsy_dma_invalidate_cache_for_buffer(flash, kSector);
    int errors = 0, first = 0;
    uint8_t value = 0;
    for (uint32_t i = 0; i < kSector; i++) {
        const uint8_t v = flash[i];
        if (v != data[i] && errors++ == 0) {
            first = (int)i;
            value = v;
        }
    }
    // For a report: number of wrong bytes, position of the first one, value read and expected
    if (errors) snprintf(details, sizeof(details), "%d wrong, 0x%03X: %02X not %02X", errors, first, value, data[first]);
    return errors == 0;
}
static bool write(uint8_t* data)
{
    return hw.seed.qspi.Write(kFlashOffset, kSector, data) == QSPIHandle::Result::OK && is_equal(data);
}

static const char* flash_test()
{
    dsy_dma_invalidate_cache_for_buffer(static_cast<uint8_t*>(hw.seed.qspi.GetData(kFlashOffset)), kSector);
    std::memcpy(backup, hw.seed.qspi.GetData(kFlashOffset), kSector);

    const char* message = "OK";
    details[0] = 0;
    std::memset(work, 0xFF, kSector);
    if (!erase() || !is_equal(work)) message = "cannot be erased";
    else {
        for (uint32_t i = 0; i < kSector; i++) work[i] = (uint8_t)(i * 167 + (i >> 8) * 59 + 13);
        if (!write(work)) message = "wrong data";
    }
    std::memset(work, 0xFF, kSector);
    const bool blank = std::memcmp(backup, work, kSector) == 0;
    if (!erase() || !(blank ? is_equal(work) : write(backup))) message = "cannot be restored";
    result_.flash_details = details;
    return message;
}

// ---------------------------------------------------------------------------
void StartTest()
{
    if (result_.run == Run::RUNNING) return;
    result_ = { Run::RUNNING, 0, 0, 0, "", "" };
    word_   = 0;
    pass_   = 0;
}

void Process()
{
    if (result_.run != Run::RUNNING) return;
    if (pass_ < 4) {
        sdram_step();
        return;
    }
    SetState(IT_SDRAM, result_.sdram_errors == 0 ? OK : FAIL);
    result_.flash_message = flash_test();
    SetState(IT_FLASH, std::strcmp(result_.flash_message, "OK") == 0 ? OK : FAIL);
    result_.run = Run::DONE;
}

} // namespace memory
} // namespace app
