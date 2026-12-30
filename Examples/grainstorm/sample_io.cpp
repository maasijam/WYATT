// WYATT grainstorm - load samples from SD / save recordings to SD
//
// Load:   WAV from /samples, PCM 16/24/32 bit or 32 bit float, mono or stereo (mixed to mono).
//         At most 5 s (the rest is cut off).
// Save:   32 bit float mono 48 kHz
//
// Reading and writing happen in 16 KB chunks in the main loop, audio keeps running. After an error the card is started
// again (from the second time on with a slower clock) and the read or the whole save is repeated.
#include "sample_io.h"
#include "app.h"
#include "fatfs.h"
#include <algorithm>
#include <cstring>
#include <cstdio>
#include <cstdarg>
#include <iterator>

using namespace daisy;

extern SD_HandleTypeDef hsd1; // libDaisy, sdmmc.cpp

namespace app {
namespace sd {

// FatFS objects must not be in DTCM (SD DMA), so they go to .text (AXI SRAM) like in grainstorm
#define DSY_TEXT __attribute__((section(".text")))
DSY_TEXT static FIL            file;
DSY_TEXT static FatFSInterface fsi;
static SdmmcHandler            sdcard;

static constexpr size_t kChunk      = 16384;
static constexpr size_t kSectorSize = 512;
static constexpr size_t kMaxFiles   = 200;
// In the AXI SRAM: the grains and the reverb work in the SDRAM all the time, and the card controller has only a small
// buffer of its own. If the data comes too late, the transfer fails
static uint8_t __attribute__((aligned(32))) io_buf[kChunk];

// Bus clock of the card. 25 MHz works with every card and is fast enough by far, the slower one only after errors
static constexpr SdmmcHandler::Speed kSpeeds[] = { SdmmcHandler::Speed::STANDARD, SdmmcHandler::Speed::MEDIUM_SLOW };
static constexpr int                 kTries    = 4;       // restarts of the card per operation
static int                           speed_    = 0;
static int                           tries_    = 0;
static uint32_t                      hal_error_ = 0;      // of the first error
static FRESULT                       fat_error_ = FR_OK;

static std::vector<std::string> files;

static volatile State state_ = State::NoCard;
static char      msg_[48] = "";
static bool      msg_err_ = false;

// Load
struct WavFormat {
    uint16_t format;        // 1 = PCM, 3 = float
    uint16_t channels;
    uint32_t sample_rate;
    uint16_t block_align;
    uint16_t bits;
    uint32_t data_offset;
    uint32_t data_size;
};
static WavFormat fmt_;
static uint32_t  consumed_;     // bytes read in the data chunk
static size_t    frames_;       // frames read / to write

// Save
static size_t   save_total_;    // total bytes incl. header
static size_t   save_done_;
static bool     created_ = false;  // cur_path_ is our new file, it may be replaced and deleted
static char     save_name_[24];
static bool     save_ok_ = false;
static volatile bool save_dirty_; // recording started while saving

// origin of the buffer content: file on SD (empty = none / new recording)
static char          source_path_[kPathLen] = "";
static char          cur_path_[kPathLen];
static char          load_path_[300];
static volatile bool source_valid_ = false;
static volatile bool has_audio_    = false;

const char* SourcePath() { return source_valid_ ? source_path_ : ""; }
bool        HasAudio() { return has_audio_; }
void        ForgetSource()
{
    source_valid_ = false;
    has_audio_    = true;
    save_dirty_   = true;
}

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
    auto len = strlen(name);
    if (len < 5) return false;
    const char* ext = name + len - 4;
    return (ext[0] == '.') && (ext[1] == 'w' || ext[1] == 'W') && (ext[2] == 'a' || ext[2] == 'A')
           && (ext[3] == 'v' || ext[3] == 'V');
}

// ---------------------------------------------------------------------------
// Card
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

    return fsi.Init(FatFSInterface::Config::MEDIA_SD) == FatFSInterface::Result::OK
           && f_mount(&fsi.GetSDFileSystem(), "0:", 1) == FR_OK;
}

static void no_card()
{
    state_ = State::NoCard;
    files.clear();
    set_msg(true, "No SD card found");
}

static void note_error(FRESULT r)
{
    if (tries_ > 0) return; // the first one is the interesting one
    fat_error_ = r;
    hal_error_ = hsd1.ErrorCode;
}

// false: no attempts left
static bool recover()
{
    while (tries_ < kTries) {
        if (tries_++ > 0) speed_ = std::min<int>(speed_ + 1, std::size(kSpeeds) - 1);
        if (mount()) return true;
    }
    return false;
}

// Message with the cause that the card controller reported. Without one: result of FatFS
static void error_msg(const char* what)
{
    const char* why = "card";
    if (hal_error_ == 0) {
        set_msg(true, "%s: FAT %d", what, (int)fat_error_);
        return;
    }
    if (hal_error_ & HAL_SD_ERROR_DATA_CRC_FAIL) why = "CRC";
    else if (hal_error_ & HAL_SD_ERROR_TX_UNDERRUN) why = "underrun";
    else if (hal_error_ & HAL_SD_ERROR_RX_OVERRUN) why = "overrun";
    else if (hal_error_ & (HAL_SD_ERROR_DATA_TIMEOUT | HAL_SD_ERROR_CMD_RSP_TIMEOUT)) why = "timeout";
    set_msg(true, "%s: %s %lX", what, why, (unsigned long)hal_error_);
}

static void scan();

bool Init()
{
    Rescan();
    return state_ != State::NoCard;
}

void Rescan()
{
    if (state_ == State::Loading || state_ == State::Saving) return;
    speed_ = 0;
    if (!mount()) {
        no_card();
        return;
    }
    state_ = State::Idle;
    scan();
}

static void scan()
{
    files.clear();

    DIR     dir;
    FILINFO fno;
    if (f_opendir(&dir, kDir) != FR_OK) {
        set_msg(false, "Folder %s missing", kDir);
        return;
    }
    while (files.size() < kMaxFiles) {
        if (f_readdir(&dir, &fno) != FR_OK || fno.fname[0] == 0) break;
        if (fno.fname[0] == '.' || (fno.fattrib & AM_DIR)) continue;
        if (is_wav(fno.fname)) files.push_back(fno.fname);
    }
    f_closedir(&dir);
    std::sort(files.begin(), files.end());
    set_msg(false, "%u WAV files in %s", (unsigned)files.size(), kDir);
}

const std::vector<std::string>& Files() { return files; }

State       state() { return state_; }
const char* message() { return msg_; }
bool        message_is_error() { return msg_err_; }

float progress()
{
    switch (state_) {
        case State::Loading:
            return fmt_.data_size ? std::min(1.f, (float)consumed_ / (float)fmt_.data_size) : 0.f;
        case State::Saving:
            return save_total_ ? (float)save_done_ / (float)save_total_ : 0.f;
        default: return 0.f;
    }
}

// --- read WAV header -------------------------------------------------------
static bool parse_header(const uint8_t* b, uint32_t size, WavFormat& f)
{
    if (size < 12 || std::memcmp(b, "RIFF", 4) || std::memcmp(b + 8, "WAVE", 4)) return false;
    bool     have_fmt = false;
    uint32_t cur      = 12;
    while (cur + 8 <= size) {
        auto id   = b + cur;
        auto len  = rd<uint32_t>(b + cur + 4);
        auto body = cur + 8;
        if (!std::memcmp(id, "fmt ", 4) && len >= 16 && body + 16 <= size) {
            f.format      = rd<uint16_t>(b + body);
            f.channels    = rd<uint16_t>(b + body + 2);
            f.sample_rate = rd<uint32_t>(b + body + 4);
            f.block_align = rd<uint16_t>(b + body + 12);
            f.bits        = rd<uint16_t>(b + body + 14);
            // WAVE_FORMAT_EXTENSIBLE: actual format in the SubFormat GUID
            if (f.format == 0xFFFE && len >= 40 && body + 26 <= size) {
                f.format = rd<uint16_t>(b + body + 24);
            }
            have_fmt = true;
        }
        else if (!std::memcmp(id, "data", 4)) {
            f.data_offset = body;
            f.data_size   = len;
            return have_fmt;
        }
        uint64_t next = (uint64_t)body + len + (len & 1);
        if (next > size) break;
        cur = (uint32_t)next;
    }
    return false;
}

static void close_file() { f_close(&file); }

// --- Load -----------------------------------------------------------------
static bool missing_ = false;

// Reads from a position (start of a sector) into io_buf, repeats after errors
static bool read_at(uint32_t pos, UINT* br, bool is_open)
{
    tries_   = 0;
    missing_ = false;
    do {
        *br       = 0;
        FRESULT r = is_open ? FR_OK : f_open(&file, load_path_, FA_OPEN_EXISTING | FA_READ);
        missing_  = r == FR_NO_FILE || r == FR_NO_PATH || r == FR_INVALID_NAME;
        if (missing_) return false;
        if (r == FR_OK) r = f_lseek(&file, pos);
        if (r == FR_OK) r = f_read(&file, io_buf, kChunk, br);
        if (r == FR_OK) return true;
        note_error(r);
        is_open = false; // the restart of the card closes it
    } while (recover());
    return false;
}

bool StartLoad(int idx)
{
    if (state_ != State::Idle || idx < 0 || idx >= (int)files.size()) return false;
    char path[300];
    snprintf(path, sizeof(path), "%s/%s", kDir, files[idx].c_str());
    return StartLoadPath(path);
}

bool StartLoadPath(const char* path)
{
    if (state_ != State::Idle) return false;
    if (engine.Recording()) {
        set_msg(true, "Stop the recording first");
        return false;
    }
    snprintf(load_path_, sizeof(load_path_), "%s", path);
    UINT br = 0;
    if (!read_at(0, &br, false)) {
        const char* name = std::strrchr(path, '/');
        if (missing_) set_msg(true, "Missing: %.32s", name ? name + 1 : path);
        else error_msg("Read error");
        return false;
    }
    // remember the path (only if it fits into the preset storage)
    if (std::strlen(path) < kPathLen) std::strcpy(cur_path_, path);
    else cur_path_[0] = 0;

    if (!parse_header(io_buf, br, fmt_)) {
        set_msg(true, "Not a valid WAV");
        close_file();
        return false;
    }

    const bool pcm_ok   = fmt_.format == 1 && (fmt_.bits == 16 || fmt_.bits == 24 || fmt_.bits == 32);
    const bool float_ok = fmt_.format == 3 && fmt_.bits == 32;
    if ((!pcm_ok && !float_ok) || fmt_.channels == 0 || fmt_.block_align == 0) {
        set_msg(true, "Format not supported");
        close_file();
        return false;
    }

    consumed_ = 0;
    frames_   = 0;
    state_    = State::Loading; // from here on REC is ignored
    source_valid_ = false;
    has_audio_    = false;
    engine.Clear();
    set_msg(false, "Loading ...");
    return true;
}

static inline float read_sample(const uint8_t* p, uint16_t bits, uint16_t format)
{
    if (format == 3) {
        uint32_t u = rd<uint32_t>(p);
        if ((u & 0x7F800000u) == 0x7F800000u) return 0.f; // NaN/Inf
        float v;
        std::memcpy(&v, &u, 4);
        return v;
    }
    switch (bits) {
        case 16: return rd<int16_t>(p) * (1.f / 32768.f);
        case 24: {
            int32_t v = (int32_t)((uint32_t)p[0] << 8 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 24) >> 8;
            return v * (1.f / 8388608.f);
        }
        default: return rd<int32_t>(p) * (1.f / 2147483648.f);
    }
}

static void finish_load()
{
    close_file();
    has_audio_ = frames_ > 0;
    std::strcpy(source_path_, cur_path_);
    source_valid_ = cur_path_[0] != 0;
    state_ = State::Idle;
    const unsigned tenths = (unsigned)(frames_ / 4800); // tenths of a second (output without printf float)
    if (fmt_.sample_rate != 48000)
        set_msg(true, "%u.%u s loaded (%lu Hz!)", tenths / 10, tenths % 10, (unsigned long)fmt_.sample_rate);
    else set_msg(false, "%u.%u s loaded", tenths / 10, tenths % 10);
}

static bool load_step()
{
    uint32_t pos     = fmt_.data_offset + consumed_;
    uint32_t aligned = pos & ~(uint32_t)(kSectorSize - 1);
    uint32_t skip    = pos - aligned;
    UINT     br      = 0;
    if (!read_at(aligned, &br, true)) {
        state_ = State::Idle;
        error_msg("Read error");
        has_audio_ = frames_ > 0;
        return false;
    }

    uint32_t avail = br > skip ? br - skip : 0;
    avail          = std::min(avail, fmt_.data_size - consumed_);
    size_t n       = avail / fmt_.block_align;
    n              = std::min<size_t>(n, gs::kBufferSize - frames_);

    const uint8_t* p     = io_buf + skip;
    const uint16_t bytes = fmt_.bits / 8;
    for (size_t i = 0; i < n; i++, p += fmt_.block_align) {
        float v = read_sample(p, fmt_.bits, fmt_.format);
        if (fmt_.channels > 1) v = 0.5f * (v + read_sample(p + bytes, fmt_.bits, fmt_.format));
        engine.Write((uint32_t)(frames_ + i), v);
    }
    frames_ += n;
    consumed_ += n * fmt_.block_align;

    if (n == 0 || frames_ >= gs::kBufferSize || consumed_ >= fmt_.data_size) {
        finish_load();
        return false;
    }
    return true;
}

// --- Save -------------------------------------------------------------------
static void put16(uint8_t* p, uint16_t v) { std::memcpy(p, &v, 2); }
static void put32(uint8_t* p, uint32_t v) { std::memcpy(p, &v, 4); }

static size_t write_header(uint8_t* b, uint32_t data_bytes)
{
    std::memcpy(b, "RIFF", 4);
    put32(b + 4, 36 + data_bytes);
    std::memcpy(b + 8, "WAVEfmt ", 8);
    put32(b + 16, 16);
    put16(b + 20, 3);          // IEEE Float
    put16(b + 22, 1);          // Mono
    put32(b + 24, 48000);
    put32(b + 28, 48000 * 4);
    put16(b + 32, 4);
    put16(b + 34, 32);
    std::memcpy(b + 36, "data", 4);
    put32(b + 40, data_bytes);
    return 44;
}

const char* SavedName() { return save_name_; }
bool        SaveOk() { return save_ok_; }

// Is the name in use? An error of the connection must not look like a free name
static bool exists(const char* dir, const char* name)
{
    char    path[64];
    FILINFO fno;
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    tries_ = 0;
    while (true) {
        const FRESULT r = f_stat(path, &fno);
        if (r == FR_OK) return true;
        if (r == FR_NO_FILE || r == FR_NO_PATH || !recover()) return false;
    }
}

static bool in_list(const char* name)
{
    for (const auto& f : files)
        if (strcasecmp(f.c_str(), name) == 0) return true;
    return false;
}

// n = 0: without number
static void numbered(char* out, size_t size, const char* name, int n)
{
    if (n == 0) snprintf(out, size, "%.*s.WAV", kNameLen, name);
    else snprintf(out, size, "%.*s%d.WAV", kNameLen, name, n);
}

void FileNameFor(const char* name, char* out, size_t size)
{
    int n = 0;
    do numbered(out, size, name, n++);
    while (n < 1000 && in_list(out));
}

void DefaultName(char* out, size_t size)
{
    char file_name[24];
    for (int n = 1; n < 1000; n++) {
        snprintf(out, size, "GS_%03d", n);
        snprintf(file_name, sizeof(file_name), "GS_%03d.WAV", n);
        if (!in_list(file_name) && !exists(kDir, file_name)) return;
    }
}

static bool can_save()
{
    if (state_ == State::NoCard) Rescan(); // perhaps there is one now
    if (state_ != State::Idle) return false;
    if (!has_audio_) {
        set_msg(true, "Nothing recorded");
        return false;
    }
    if (engine.Recording()) {
        set_msg(true, "Stop the recording first");
        return false;
    }
    return true;
}

// Creates the file, after an error (first attempt = false) from the beginning
static bool open_save(bool first)
{
    while (first || recover()) {
        first           = false;
        save_done_      = 0;
        const FRESULT r = f_open(&file, cur_path_, (created_ ? FA_CREATE_ALWAYS : FA_CREATE_NEW) | FA_WRITE);
        if (r == FR_OK) {
            created_ = true;
            return true;
        }
        note_error(r);
        if (r == FR_EXIST || r == FR_DENIED) break; // not a problem of the connection, DENIED = folder is full
    }
    if (created_) f_unlink(cur_path_); // no incomplete file on the card
    error_msg("Write error");
    return false;
}

// save_name_ is set
static bool start_save(const char* dir)
{
    save_ok_ = created_ = false;
    tries_   = 0;
    snprintf(cur_path_, sizeof(cur_path_), "%s/%s", dir, save_name_);
    if (!open_save(true)) return false;

    frames_     = gs::kBufferSize;
    save_total_ = 44 + frames_ * sizeof(float);
    save_done_  = 0;
    save_dirty_ = false;
    state_      = State::Saving;
    set_msg(false, "Saving %s ...", save_name_);
    return true;
}

bool StartSave(const char* name)
{
    if (!can_save()) return false;
    f_mkdir(kDir); // may already exist
    int n = 0;
    do numbered(save_name_, sizeof(save_name_), name, n++);
    while (n < 1000 && exists(kDir, save_name_));
    return start_save(kDir);
}

bool StartSaveUnique(const char* dir, const char* prefix)
{
    if (!can_save()) return false;
    f_mkdir(dir); // may already exist
    int n = 1;
    do snprintf(save_name_, sizeof(save_name_), "%s%03d.WAV", prefix, n++);
    while (n < 1000 && exists(dir, save_name_));
    return start_save(dir);
}

static bool save_step()
{
    size_t fill = 0;
    if (save_done_ == 0) fill = write_header(io_buf, frames_ * sizeof(float));
    // audio data (bytes after the header)
    const size_t first = (save_done_ + fill - 44) / sizeof(float);
    const size_t n     = std::min((kChunk - fill) / sizeof(float), frames_ - first);
    for (size_t i = 0; i < n; i++, fill += sizeof(float)) {
        const float v = engine.Read((uint32_t)(first + i));
        std::memcpy(io_buf + fill, &v, sizeof(v));
    }

    UINT bw = 0;
    FRESULT r = f_write(&file, io_buf, fill, &bw);
    if (r == FR_OK && bw != fill) {
        close_file();
        f_unlink(cur_path_);
        state_ = State::Idle;
        set_msg(true, "The card is full");
        return false;
    }
    save_done_ += fill;
    const bool done = save_done_ >= save_total_;
    if (r == FR_OK && done) r = f_close(&file); // writes the rest and the directory entry
    if (r != FR_OK) {
        note_error(r);
        if (open_save(false)) return true; // again from the beginning
        state_ = State::Idle;
        return false;
    }
    if (done) {
        state_   = State::Idle;
        save_ok_ = true;
        if (!save_dirty_) {
            std::strcpy(source_path_, cur_path_);
            source_valid_ = true;
        }
        scan();
        set_msg(false, "Saved: %s", save_name_);
        return false;
    }
    return true;
}

void ClearBuffer()
{
    if (Busy() || engine.Recording()) return;
    engine.Clear();
    source_valid_ = false;
    has_audio_    = false;
    set_msg(false, "Buffer cleared");
}

void Process(uint32_t budget_ms)
{
    if (state_ != State::Loading && state_ != State::Saving) return;
    uint32_t start = System::GetNow();
    do {
        bool more = state_ == State::Loading ? load_step() : save_step();
        if (!more) return;
    } while (System::GetNow() - start < budget_ms);
}

} // namespace sd
} // namespace app
