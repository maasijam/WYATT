// WYATT dada - samples from the SD card (WAV reader from WYATT dira / spock)
//
// Files are read in small pieces in the main loop while the audio keeps running. Each slot has two buffers: a new sample
// is loaded into the one that is not playing.
#include "sample_io.h"
#include "app.h"
#include "fatfs.h"
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <iterator>

using namespace daisy;

extern SD_HandleTypeDef hsd1; // libDaisy, sdmmc.cpp

namespace app {
namespace sd {

// FatFS objects must not be in the DTCM (SD DMA), so they go to .text (AXI SRAM)
#ifndef DSY_TEXT // empty in the simulation on a PC
#define DSY_TEXT __attribute__((section(".text")))
#endif
DSY_TEXT static FIL            file;
DSY_TEXT static FatFSInterface fsi;
static SdmmcHandler            sdcard;

static constexpr size_t   kChunk      = 16384;
static constexpr size_t   kSectorSize = 512;
static constexpr uint32_t kMaxFrames  = 48000 * 12;
// In the AXI SRAM: the audio works in the SDRAM all the time, and the card controller has only a small buffer of its own
static uint8_t __attribute__((aligned(32))) io_buf[kChunk];
static int16_t DSY_SDRAM_BSS sample_buf[kSlots][2][kMaxFrames];
static char DSY_SDRAM_BSS    names[kMaxFiles][kPathLen];
static uint16_t DSY_SDRAM_BSS order[kMaxFiles];
static int                    count_ = 0;

struct SlotState {
    char     path[kPathLen];      // playing
    char     request[kPathLen];   // to be loaded, "" = nothing
    int      active;              // buffer that is playing
    uint32_t frames;
    float    seconds;
    uint32_t changed_at;          // ms, the old buffer may still fade out
    uint8_t  overview[kOverview];
};
static SlotState slot_[kSlots];

struct WavFormat {
    uint16_t format, channels, block_align, bits; // format: 1 = PCM, 3 = float
    uint32_t sample_rate, data_offset, data_size;
};
static WavFormat fmt_;
static int       loading_ = -1; // slot
static char      load_path_[kPathLen];
static uint32_t  consumed_, frames_;

// Bus clock of the card. 25 MHz works with every card and is fast enough by far, slower ones only after errors
static constexpr SdmmcHandler::Speed kSpeeds[] = { SdmmcHandler::Speed::STANDARD, SdmmcHandler::Speed::MEDIUM_SLOW };
static constexpr int                 kTries    = 5;
static int                           speed_    = 0;
static uint32_t                      error_    = 0; // HAL code of the first error

static bool card_    = false;
static char msg_[48] = "";
static bool msg_err_ = false;

static void set_msg(bool err, const char* fmt, ...)
{
    va_list va;
    va_start(va, fmt);
    vsnprintf(msg_, sizeof(msg_), fmt, va);
    va_end(va);
    msg_err_ = err;
}

template <typename T>
static T rd(const uint8_t* p)
{
    T v;
    std::memcpy(&v, p, sizeof(T));
    return v;
}

static bool is_wav(const char* name)
{
    const size_t len = std::strlen(name);
    if (len < 5) return false;
    const char* e = name + len - 4;
    return e[0] == '.' && (e[1] | 32) == 'w' && (e[2] | 32) == 'a' && (e[3] | 32) == 'v';
}

// ---------------------------------------------------------------------------
// Files
// ---------------------------------------------------------------------------
// Starts the card from scratch, also one that was inserted later
static bool mount()
{
    if (fsi.Initialized()) fsi.DeInit(); // otherwise FatFS does not initialize the card again
    if (hsd1.State != HAL_SD_STATE_RESET) HAL_SD_DeInit(&hsd1);
    SdmmcHandler::Config cfg;
    cfg.Defaults();
    cfg.speed = kSpeeds[speed_];
    cfg.width = SdmmcHandler::BusWidth::BITS_4;
    sdcard.Init(cfg);
    card_ = fsi.Init(FatFSInterface::Config::MEDIA_SD) == FatFSInterface::Result::OK
            && f_mount(&fsi.GetSDFileSystem(), "0:", 1) == FR_OK;
    return card_;
}

bool Init()
{
    for (auto& s : slot_) {
        std::memset(&s, 0, sizeof(s));
    }
    Rescan();
    return card_;
}

static void scan(const char* folder, bool subfolders)
{
    DIR     dir;
    FILINFO fno;
    char    path[300];
    if (folder[0]) snprintf(path, sizeof(path), "%s/%s", kDir, folder);
    else snprintf(path, sizeof(path), "%s", kDir);
    if (f_opendir(&dir, path) != FR_OK) return;
    while (count_ < kMaxFiles && f_readdir(&dir, &fno) == FR_OK && fno.fname[0]) {
        if (fno.fname[0] == '.' || (fno.fattrib & (AM_HID | AM_SYS))) continue;
        if (fno.fattrib & AM_DIR) continue;
        const size_t len = std::strlen(folder) + (folder[0] ? 1 : 0) + std::strlen(fno.fname);
        if (!is_wav(fno.fname) || len >= (size_t)kPathLen) continue;
        std::strcpy(names[count_], folder);
        if (folder[0]) std::strcat(names[count_], "/");
        std::strcat(names[count_], fno.fname);
        order[count_] = (uint16_t)count_;
        count_++;
    }
    f_closedir(&dir);
    if (!subfolders) return;

    // one level of folders. By index, because only one directory is open at a time
    for (int n = 0; count_ < kMaxFiles && n < 100; n++) {
        char name[kPathLen] = "";
        int  i              = 0;
        if (f_opendir(&dir, path) != FR_OK) return;
        while (f_readdir(&dir, &fno) == FR_OK && fno.fname[0]) {
            if (!(fno.fattrib & AM_DIR) || fno.fname[0] == '.' || (fno.fattrib & (AM_HID | AM_SYS))) continue;
            if (std::strlen(fno.fname) > (size_t)kPathLen - 6) continue;
            if (i++ == n) {
                std::strcpy(name, fno.fname); // length: see above
                break;
            }
        }
        f_closedir(&dir);
        if (!name[0]) break;
        scan(name, false);
    }
}

static int compare(const char* a, const char* b) // ignores upper and lower case
{
    for (; *a && *b; a++, b++) {
        const int x = *a >= 'A' && *a <= 'Z' ? *a + 32 : (uint8_t)*a, y = *b >= 'A' && *b <= 'Z' ? *b + 32 : (uint8_t)*b;
        if (x != y) return x - y;
    }
    return (uint8_t)*a - (uint8_t)*b;
}

void Rescan()
{
    if (loading_ >= 0) return;
    count_ = 0;
    speed_ = 0;
    if (!mount()) {
        set_msg(true, "No SD card");
        return;
    }
    scan("", true);
    std::sort(order, order + count_, [](uint16_t a, uint16_t b) { return compare(names[a], names[b]) < 0; });
    if (count_ == 0) set_msg(true, "No WAV files in %s", kDir);
    else set_msg(false, "%d files", count_);
}

int         Count() { return count_; }
const char* File(int i) { return i >= 0 && i < count_ ? names[order[i]] : ""; }
int         Find(const char* path)
{
    if (!path[0]) return -1;
    for (int i = 0; i < count_; i++)
        if (compare(File(i), path) == 0) return i;
    return -1;
}

const char*    message() { return msg_; }
bool           message_is_error() { return msg_err_; }
const char*    Path(int slot) { return slot_[slot].path; }
const uint8_t* Overview(int slot) { return slot_[slot].overview; }
float          Seconds(int slot) { return slot_[slot].seconds; }
bool           Loading(int slot) { return loading_ == slot || slot_[slot].request[0]; }
bool           Busy()
{
    for (int i = 0; i < kSlots; i++)
        if (Loading(i)) return true;
    return false;
}

void Load(int slot, const char* path)
{
    if (!path[0]) return;
    SlotState& s = slot_[slot];
    snprintf(s.request, sizeof(s.request), "%s", path);
}

void Clear(int slot)
{
    SlotState& s  = slot_[slot];
    s.request[0] = 0;
    if (loading_ == slot) {
        f_close(&file);
        loading_ = -1;
    }
    s.path[0] = 0;
    s.frames  = 0;
    s.seconds = 0.f;
    std::memset(s.overview, 0, sizeof(s.overview));
    SetSlotSample(slot, nullptr, 0, 1.f);
    s.changed_at = System::GetNow();
}

// ---------------------------------------------------------------------------
// WAV
// ---------------------------------------------------------------------------
static FRESULT open_file()
{
    char path[kPathLen + 16];
    snprintf(path, sizeof(path), "%s/%s", kDir, load_path_);
    return f_open(&file, path, FA_OPEN_EXISTING | FA_READ);
}

// After an error: start the card again, from the second time on with a slower clock
static bool recover(int attempt)
{
    if (attempt == 0) error_ = hsd1.ErrorCode;
    else speed_ = std::min<int>(speed_ + 1, std::size(kSpeeds) - 1);
    return mount();
}

// Reads from a position (start of a sector) into io_buf. Repeats after errors
static bool read_at(uint32_t pos, uint32_t len, UINT* br)
{
    for (int i = 0; i < kTries; i++) {
        *br = 0;
        if (f_lseek(&file, pos) == FR_OK && f_read(&file, io_buf, len, br) == FR_OK) return true;
        f_close(&file);
        if (i < kTries - 1 && recover(i)) open_file(); // if this fails, the next attempt fails as well
    }
    return false;
}

static void read_error()
{
    const char* why = "card";
    if (error_ & HAL_SD_ERROR_DATA_CRC_FAIL) why = "CRC";
    else if (error_ & HAL_SD_ERROR_RX_OVERRUN) why = "overrun";
    else if (error_ & (HAL_SD_ERROR_DATA_TIMEOUT | HAL_SD_ERROR_CMD_RSP_TIMEOUT)) why = "timeout";
    set_msg(true, "Read error: %s %lX", why, (unsigned long)error_);
}

enum class Header { Ok, Bad, Error };

// The chunks before the audio data can be larger than one read (pictures, comments), so each header is read on its own
static Header read_header()
{
    UINT br = 0;
    if (!read_at(0, 512, &br)) return Header::Error;
    if (br < 12) return Header::Bad;
    if (std::memcmp(io_buf, "RIFF", 4) || std::memcmp(io_buf + 8, "WAVE", 4)) return Header::Bad;
    const uint32_t size     = (uint32_t)f_size(&file);
    bool           have_fmt = false;
    uint32_t       cur      = 12;
    for (int guard = 0; guard < 64 && cur + 8 <= size; guard++) {
        const uint32_t base = cur & ~(uint32_t)(kSectorSize - 1), at = cur - base;
        if (!read_at(base, 1024, &br)) return Header::Error;
        if (at + 8 > br) return Header::Bad;
        const uint8_t* b    = io_buf + at;
        const uint32_t len  = rd<uint32_t>(b + 4), body = cur + 8;
        if (!std::memcmp(b, "fmt ", 4) && len >= 16 && at + 8 + 16 <= br) {
            fmt_.format      = rd<uint16_t>(b + 8);
            fmt_.channels    = rd<uint16_t>(b + 10);
            fmt_.sample_rate = rd<uint32_t>(b + 12);
            fmt_.block_align = rd<uint16_t>(b + 20);
            fmt_.bits        = rd<uint16_t>(b + 22);
            // WAVE_FORMAT_EXTENSIBLE: the actual format is in the SubFormat GUID
            if (fmt_.format == 0xFFFE && len >= 40 && at + 34 <= br) fmt_.format = rd<uint16_t>(b + 32);
            have_fmt = true;
        }
        else if (!std::memcmp(b, "data", 4)) {
            fmt_.data_offset = body;
            fmt_.data_size   = std::min(len, size - body); // some programs leave a wrong length
            return have_fmt ? Header::Ok : Header::Bad;
        }
        const uint64_t next = (uint64_t)body + len + (len & 1);
        if (next >= size) return Header::Bad;
        cur = (uint32_t)next;
    }
    return Header::Bad;
}

static void start(int slot)
{
    SlotState& s = slot_[slot];
    std::strcpy(load_path_, s.request);
    s.request[0] = 0;
    const char* name = std::strrchr(load_path_, '/');
    name             = name ? name + 1 : load_path_;
    FRESULT res = card_ ? open_file() : FR_NOT_READY;
    if (card_ && res != FR_OK && res != FR_NO_FILE && res != FR_NO_PATH && recover(0)) res = open_file();
    if (res != FR_OK) {
        set_msg(true, card_ ? "Missing: %s" : "No SD card", name);
        return;
    }
    fmt_              = {};
    const Header head = read_header();
    if (head == Header::Error) {
        read_error();
        return;
    }
    const bool ok  = head == Header::Ok;
    const bool pcm = fmt_.format == 1 && (fmt_.bits == 16 || fmt_.bits == 24 || fmt_.bits == 32);
    const bool flt = fmt_.format == 3 && fmt_.bits == 32;
    if (!ok || !(pcm || flt) || fmt_.channels == 0 || fmt_.channels > 8 || fmt_.block_align != fmt_.channels * fmt_.bits / 8
        || fmt_.sample_rate < 4000 || fmt_.sample_rate > 192000) {
        set_msg(true, "%s: not supported", name);
        f_close(&file);
        return;
    }
    consumed_ = 0;
    frames_   = 0;
    loading_  = slot;
}

static inline float read_sample(const uint8_t* p)
{
    if (fmt_.format == 3) {
        const uint32_t u = rd<uint32_t>(p);
        if ((u & 0x7F800000u) == 0x7F800000u) return 0.f; // NaN, Inf
        return rd<float>(p);
    }
    switch (fmt_.bits) {
        case 16: return rd<int16_t>(p) * (1.f / 32768.f);
        case 24: return (float)((int32_t)((uint32_t)p[0] << 8 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 24) >> 8) * (1.f / 8388608.f);
        default: return (float)rd<int32_t>(p) * (1.f / 2147483648.f);
    }
}

static void finish()
{
    f_close(&file);
    const int  slot = loading_;
    SlotState& s    = slot_[slot];
    loading_        = -1;
    if (frames_ < 16) {
        set_msg(true, "Empty file");
        return;
    }
    const int16_t* data = sample_buf[slot][1 - s.active];
    for (int i = 0; i < kOverview; i++) {
        const uint32_t a = (uint64_t)frames_ * i / kOverview, b = std::max<uint32_t>(a + 1, (uint64_t)frames_ * (i + 1) / kOverview);
        int            peak = 0;
        for (uint32_t k = a; k < b && k < frames_; k++) peak = std::max(peak, std::abs((int)data[k]));
        s.overview[i] = (uint8_t)std::min(127, peak >> 8);
    }
    s.active  = 1 - s.active;
    s.frames  = frames_;
    s.seconds = (float)frames_ / (float)fmt_.sample_rate;
    std::strcpy(s.path, load_path_);
    SetSlotSample(slot, data, frames_, (float)fmt_.sample_rate / 48000.f);
    s.changed_at = System::GetNow();
    const int t  = (int)(s.seconds * 100.f);
    set_msg(false, "%d.%02d s loaded", t / 100, t % 100);
}

static void step()
{
    const int      slot    = loading_;
    const uint32_t pos     = fmt_.data_offset + consumed_;
    const uint32_t aligned = pos & ~(uint32_t)(kSectorSize - 1);
    const uint32_t skip    = pos - aligned;
    UINT           br      = 0;
    if (!read_at(aligned, kChunk, &br)) {
        loading_ = -1;
        read_error();
        return;
    }
    const uint32_t avail = std::min(br > skip ? br - skip : 0u, fmt_.data_size - consumed_);
    const uint32_t n     = std::min(avail / fmt_.block_align, kMaxFrames - frames_);
    int16_t*       dst   = sample_buf[slot][1 - slot_[slot].active] + frames_;
    const uint8_t* p     = io_buf + skip;
    const uint32_t bytes = fmt_.bits / 8;
    for (uint32_t i = 0; i < n; i++, p += fmt_.block_align) {
        float v = read_sample(p);
        if (fmt_.channels > 1) v = 0.5f * (v + read_sample(p + bytes));
        dst[i] = (int16_t)std::lround(std::clamp(v, -1.f, 1.f) * 32767.f);
    }
    frames_ += n;
    consumed_ += n * fmt_.block_align;
    if (n == 0 || frames_ >= kMaxFrames || fmt_.data_size - consumed_ < fmt_.block_align) finish();
}

void Process(uint32_t budget_ms)
{
    const uint32_t begin = System::GetNow();
    do {
        if (loading_ >= 0) {
            // a newer request for the same slot
            if (slot_[loading_].request[0]) {
                f_close(&file);
                loading_ = -1;
            }
            else step();
            continue;
        }
        int next = -1;
        for (int i = 0; i < kSlots && next < 0; i++)
            // the buffer to be filled may still fade out
            if (slot_[i].request[0] && System::GetNow() - slot_[i].changed_at >= 20) next = i;
        if (next < 0) return;
        start(next);
    } while (System::GetNow() - begin < budget_ms);
}

} // namespace sd
} // namespace app
