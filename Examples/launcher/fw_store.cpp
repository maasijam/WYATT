// WYATT launcher - firmware files: folder /firmware on the SD card and the internal copy of the last one used
#include "fw_store.h"
#include "fatfs.h"
#include <algorithm>
#include <cstring>

using namespace daisy;

namespace store {

// QSPI layout. The launcher itself is at 256 KB, everything below belongs to the presets of the firmwares.
static constexpr uint32_t kImageOffset  = 0x100000;                 // 1 MB
static constexpr uint32_t kHeaderOffset = kImageOffset + 0x7F000;   // last 4 KB sector of the 512 KB area
static constexpr uint32_t kMagic        = 0x59574C31;               // "1LWY"
static constexpr uint32_t kBlock        = 64 * 1024;
static_assert(kImageOffset + fw::kMaxImage <= kHeaderOffset, "image overlaps the header");

struct Header {
    uint32_t magic;
    uint32_t size;
    uint32_t crc;                // of the image
    char     name[fw::kNameLen];
    uint32_t header_crc;         // of the fields above
};

static uint8_t DSY_SDRAM_BSS __attribute__((aligned(32))) image_[fw::kMaxImage];
static uint32_t image_size_ = 0;
static uint32_t image_crc_  = 0;

// The SD card controller cannot reach the DTCM, so these stay in the AXI SRAM (.bss)
static uint8_t __attribute__((aligned(32))) buf_[16 * 1024];
static FIL            file_;
static FatFSInterface fsi_;
static SdmmcHandler   sdmmc_;

static QSPIHandle* qspi_ = nullptr;
static Header      header_;
static bool        header_ok_ = false;
static Entry       list_[kMaxFiles + 1];
static int         count_    = 0;
static const char* card_msg_ = "";

static uint32_t header_crc(const Header& h)
{
    return fw::Crc32(reinterpret_cast<const uint8_t*>(&h), offsetof(Header, header_crc));
}

static const uint8_t* flash(uint32_t offset, uint32_t size)
{
    uint8_t* p = static_cast<uint8_t*>(qspi_->GetData(offset));
    dsy_dma_invalidate_cache_for_buffer(p, size);
    return p;
}

static void read_header()
{
    std::memcpy(&header_, flash(kHeaderOffset, sizeof(Header)), sizeof(Header));
    header_ok_ = header_.magic == kMagic && header_.header_crc == header_crc(header_)
                 && header_.size >= fw::kMinImage && header_.size <= fw::kMaxImage;
}

void Init(QSPIHandle& qspi)
{
    qspi_ = &qspi;
    read_header();
}

static bool mount()
{
    SdmmcHandler::Config cfg;
    cfg.Defaults();
    cfg.speed = SdmmcHandler::Speed::STANDARD; // 25 MHz, like the firmwares
    cfg.width = SdmmcHandler::BusWidth::BITS_4;
    sdmmc_.Init(cfg);
    if (fsi_.Initialized()) fsi_.DeInit();
    if (fsi_.Init(FatFSInterface::Config::MEDIA_SD) != FatFSInterface::Result::OK) return false;
    return f_mount(&fsi_.GetSDFileSystem(), "0:", 1) == FR_OK;
}

void Scan()
{
    count_    = 0;
    card_msg_ = "";
    if (!mount()) {
        card_msg_ = "No SD card";
    }
    else {
        static DIR     dir;
        static FILINFO fno;
        if (f_opendir(&dir, kDir) != FR_OK) {
            card_msg_ = "Folder /firmware missing";
        }
        else {
            while (count_ < kMaxFiles && f_readdir(&dir, &fno) == FR_OK && fno.fname[0]) {
                if ((fno.fattrib & AM_DIR) || !fw::IsBinName(fno.fname)) continue;
                Entry& e = list_[count_++];
                std::strcpy(e.name, fno.fname); // length checked by IsBinName
                e.size     = (uint32_t)fno.fsize;
                e.internal = false;
            }
            f_closedir(&dir);
            if (count_ == 0) card_msg_ = "No .bin files in /firmware";
            std::sort(list_, list_ + count_, [](const Entry& a, const Entry& b) { return fw::NameLess(a.name, b.name); });
        }
    }
    // the last firmware used is always available, even without its file on the card
    if (header_ok_ && LastUsed() < 0) {
        Entry& e = list_[count_++];
        std::strcpy(e.name, header_.name);
        e.size     = header_.size;
        e.internal = true;
    }
}

int          Count() { return count_; }
const Entry& Get(int i) { return list_[i]; }
const char*  CardMessage() { return card_msg_; }

int LastUsed()
{
    if (!header_ok_) return -1;
    for (int i = 0; i < count_; i++)
        if (std::strcmp(list_[i].name, header_.name) == 0) return i;
    return -1;
}

static const char* load_card(const Entry& e, Progress progress)
{
    static char path[sizeof("/firmware/") + fw::kNameLen];
    std::strcpy(path, kDir);
    std::strcat(path, "/");
    std::strcat(path, e.name);
    if (f_open(&file_, path, FA_READ) != FR_OK) return "Cannot open the file";
    const uint32_t size = (uint32_t)f_size(&file_);
    if (size > fw::kMaxImage) {
        f_close(&file_);
        return fw::CheckText(fw::Check::TooLarge);
    }
    uint32_t pos = 0;
    while (pos < size) {
        UINT       got  = 0;
        const UINT want = std::min<uint32_t>(sizeof(buf_), size - pos);
        if (f_read(&file_, buf_, want, &got) != FR_OK || got != want) {
            f_close(&file_);
            return "Read error";
        }
        std::memcpy(image_ + pos, buf_, got);
        pos += got;
        progress("Loading", (int)(pos * 100 / size));
    }
    f_close(&file_);
    image_size_ = size;
    image_crc_  = fw::Crc32(image_, size);
    return nullptr;
}

static const char* load_internal()
{
    std::memcpy(image_, flash(kImageOffset, header_.size), header_.size);
    image_size_ = header_.size;
    image_crc_  = fw::Crc32(image_, image_size_);
    return image_crc_ == header_.crc ? nullptr : "Internal copy is damaged";
}

const char* Load(int i, Progress progress)
{
    image_size_ = 0;
    const char* err = list_[i].internal ? load_internal() : load_card(list_[i], progress);
    if (err) return err;
    if (image_size_ < fw::kMinImage) return fw::CheckText(fw::Check::TooSmall);
    uint32_t vec[2];
    std::memcpy(vec, image_, sizeof(vec));
    const fw::Check c = fw::CheckImage(vec[0], vec[1], image_size_);
    return c == fw::Check::Ok ? nullptr : fw::CheckText(c);
}

const uint8_t* Image() { return image_; }
uint32_t       ImageSize() { return image_size_; }

bool Remember(int i, Progress progress)
{
    const Entry& e = list_[i];
    if (e.internal) return true;
    const bool same_image = header_ok_ && header_.size == image_size_ && header_.crc == image_crc_
                            && std::memcmp(flash(kImageOffset, image_size_), image_, image_size_) == 0;
    if (same_image && std::strcmp(header_.name, e.name) == 0) return true;

    // The header goes first and comes back last: after a power loss in between there is
    // no internal copy, but never a broken one.
    const auto ok = QSPIHandle::Result::OK;
    header_ok_    = false;
    if (qspi_->Erase(kHeaderOffset, kHeaderOffset + sizeof(Header)) != ok) return false;

    if (!same_image) {
        for (uint32_t pos = 0; pos < image_size_; pos += kBlock) {
            const uint32_t n = std::min(kBlock, image_size_ - pos);
            progress("Saving", (int)(pos * 100 / image_size_));
            // always whole 64 KB blocks, that is much faster than single sectors
            if (qspi_->Erase(kImageOffset + pos, kImageOffset + pos + kBlock) != ok) return false;
            if (qspi_->Write(kImageOffset + pos, n, image_ + pos) != ok) return false;
        }
        progress("Saving", 100);
        if (std::memcmp(flash(kImageOffset, image_size_), image_, image_size_) != 0) return false;
    }

    Header h;
    std::memset(&h, 0, sizeof(h));
    h.magic = kMagic;
    h.size  = image_size_;
    h.crc   = image_crc_;
    std::strcpy(h.name, e.name);
    h.header_crc = header_crc(h);
    if (qspi_->Write(kHeaderOffset, sizeof(h), reinterpret_cast<uint8_t*>(&h)) != ok) return false;
    read_header();
    return header_ok_;
}

} // namespace store
