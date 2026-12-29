// WYATT hwtest - SD card
//
// The test writes 1 MB to HWTEST.TMP, reads it back and deletes the file. Other files are not touched. The fast clock is
// only used for reading, so a card or a board that cannot do 50 MHz does not get damaged data.
#include "card.h"
#include "fatfs.h"
#include <cstdarg>
#include <cstdio>
#include <cstring>

extern SD_HandleTypeDef hsd1; // libDaisy, sdmmc.cpp

using namespace daisy;

namespace app {
namespace card {

// FatFS objects must not be in the DTCM (DMA of the card), so they go to .text (AXI SRAM)
#ifndef DSY_TEXT // empty in the simulation on a PC
#define DSY_TEXT __attribute__((section(".text")))
#endif
DSY_TEXT static FIL            file;
DSY_TEXT static FatFSInterface fsi;
static SdmmcHandler            sdcard;

static constexpr const char* kTestFile   = "0:/HWTEST.TMP";
static constexpr const char* kReportFile = "0:/HWTEST.TXT";
static constexpr uint32_t    kSize       = 1024 * 1024;
static constexpr uint32_t    kChunk      = 16384;
static uint8_t __attribute__((aligned(32))) buffer[kChunk];

static Info     info_     = {};
static Result   result_   = {};
static bool     open_     = false;
static uint32_t position_ = 0, seed_ = 0, time_us_ = 0;
static char     report_message_[40] = "";

const Info&   CardInfo() { return info_; }
const Result& TestResult() { return result_; }
int           Progress() { return position_ / (kSize / 100); }
const char*   ReportMessage() { return report_message_; }

static bool mount(SdmmcHandler::Speed speed)
{
    if (fsi.Initialized()) fsi.DeInit(); // otherwise FatFS does not initialize the card again
    if (hsd1.State != HAL_SD_STATE_RESET) HAL_SD_DeInit(&hsd1);
    SdmmcHandler::Config cfg;
    cfg.Defaults();
    cfg.speed = speed;
    cfg.width = SdmmcHandler::BusWidth::BITS_4;
    sdcard.Init(cfg);
    return fsi.Init(FatFSInterface::Config::MEDIA_SD) == FatFSInterface::Result::OK
           && f_mount(&fsi.GetSDFileSystem(), "0:", 1) == FR_OK;
}

bool Mount()
{
    info_       = {};
    info_.found = mount(SdmmcHandler::Speed::STANDARD);
    if (!info_.found) return false;
    HAL_SD_CardInfoTypeDef c;
    HAL_SD_GetCardInfo(&hsd1, &c);
    info_.gigabyte = (float)c.LogBlockNbr * (float)c.LogBlockSize / 1e9f;
    switch (fsi.GetSDFileSystem().fs_type) {
        case FS_FAT12: info_.format = "FAT12"; break;
        case FS_FAT16: info_.format = "FAT16"; break;
        case FS_FAT32: info_.format = "FAT32"; break;
        case FS_EXFAT: info_.format = "exFAT"; break;
        default: info_.format = "?"; break;
    }
    return true;
}

static void set_error(const char* fmt, ...)
{
    va_list va;
    va_start(va, fmt);
    vsnprintf(result_.error, sizeof(result_.error), fmt, va);
    va_end(va);
}

static uint32_t pattern(uint32_t i) { return (i + seed_) * 2654435761u ^ (i >> 7); }

static bool begin_step()
{
    if (result_.step == READ_FAST && !mount(SdmmcHandler::Speed::FAST)) {
        set_error("no answer at 50 MHz");
        return false;
    }
    position_ = time_us_ = 0;
    const FRESULT r = f_open(&file, kTestFile, result_.step == WRITE ? FA_CREATE_ALWAYS | FA_WRITE : FA_OPEN_EXISTING | FA_READ);
    if (r != FR_OK) {
        set_error("cannot open the test file (%d)", (int)r);
        return false;
    }
    open_ = true;
    return true;
}

static bool end_step() // closing the file writes the rest
{
    open_ = false;
    const uint32_t us = System::GetUs();
    const bool     ok = f_close(&file) == FR_OK;
    time_us_ += System::GetUs() - us;
    if (!ok) set_error("cannot close the test file");
    return ok;
}

static bool step_chunk()
{
    uint32_t* words = reinterpret_cast<uint32_t*>(buffer);
    UINT      done  = 0;
    if (result_.step == WRITE)
        for (uint32_t i = 0; i < kChunk / 4; i++) words[i] = pattern(position_ / 4 + i);

    const uint32_t us = System::GetUs();
    const FRESULT  r  = result_.step == WRITE ? f_write(&file, buffer, kChunk, &done) : f_read(&file, buffer, kChunk, &done);
    time_us_ += System::GetUs() - us;
    if (r != FR_OK || done != kChunk) {
        if (r == FR_OK) set_error(result_.step == WRITE ? "card is full" : "file is too short");
        else set_error("%s error, HAL code 0x%lX", result_.step == WRITE ? "write" : "read", (unsigned long)hsd1.ErrorCode);
        return false;
    }
    if (result_.step != WRITE) {
        for (uint32_t i = 0; i < kChunk / 4; i++)
            if (words[i] != pattern(position_ / 4 + i)) {
                set_error("wrong data at %lu", (unsigned long)(position_ + i * 4));
                return false;
            }
    }
    position_ += kChunk;
    return true;
}

static void finish()
{
    if (open_) f_close(&file);
    open_ = false;
    if (Mount()) f_unlink(kTestFile); // also back to 25 MHz
    // The firmwares use 25 MHz, therefore 50 MHz is only an information
    SetState(IT_SD, result_.outcome[WRITE] == PASSED && result_.outcome[READ] == PASSED ? OK : FAIL);
    result_.run = Run::DONE;
}

void StartTest()
{
    if (result_.run == Run::RUNNING) return;
    result_ = {};
    if (!Mount()) {
        set_error("no card or no FAT file system");
        SetState(IT_SD, FAIL);
        result_.run = Run::DONE;
        return;
    }
    seed_       = System::GetUs();
    result_.run = Run::RUNNING;
    position_   = 0;
}

void Process()
{
    if (result_.run != Run::RUNNING) return;
    bool ok = open_ || begin_step();
    if (ok && position_ < kSize) ok = step_chunk();
    if (ok && position_ < kSize) return;
    if (ok) ok = end_step();
    result_.outcome[result_.step] = ok ? PASSED : ERROR;
    if (ok) result_.speed[result_.step] = (float)kSize / (float)(time_us_ ? time_us_ : 1);
    if (!ok || result_.step == READ_FAST) finish();
    else result_.step++;
}

bool SaveReport()
{
    bool ok = Mount() && f_open(&file, kReportFile, FA_CREATE_ALWAYS | FA_WRITE) == FR_OK;
    if (ok) {
        // built in the buffer of the test, which is not in the DTCM
        char*  text = reinterpret_cast<char*>(buffer);
        size_t n    = snprintf(text, kChunk, "WYATT hwtest %s\r\n\r\n", kVersion);
        for (int i = 0; i < IT_COUNT; i++) n += snprintf(text + n, kChunk - n, "%-10s %s\r\n", kItemNames[i], kStateNames[GetState(i)]);
        UINT done = 0;
        ok        = f_write(&file, text, n, &done) == FR_OK && done == n;
        ok        = f_close(&file) == FR_OK && ok;
    }
    snprintf(report_message_, sizeof(report_message_), ok ? "Saved: HWTEST.TXT" : "Could not write to the SD card");
    return ok;
}

} // namespace card
} // namespace app
