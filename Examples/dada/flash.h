// WYATT dada - direct access to the QSPI flash
//
// dada uses 0x1E0000 to 0x1FCFFF. The other firmwares and the launcher have their own areas, see README
#pragma once

#include <stdint.h>
#include <cstring>
#include "app.h"

namespace app {
namespace flash {

static constexpr uint32_t kPresets = 0x1E0000; // 10 x 8 KB
static constexpr uint32_t kIndex   = 0x1F8000; // number of the last preset
static constexpr uint32_t kMidi    = 0x1FC000;
static constexpr uint32_t kSector  = 0x1000;

inline const void* Data(uint32_t offset) { return hw.seed.qspi.GetData(offset); }

// Erases as many sectors as needed. data must not be in the flash
inline bool Write(uint32_t offset, const void* data, uint32_t size)
{
    auto&          qspi = hw.seed.qspi;
    const uint32_t room = (size + kSector - 1) / kSector * kSector;
    if (qspi.Erase(offset, offset + room) != daisy::QSPIHandle::Result::OK) return false;
    if (qspi.Write(offset, size, static_cast<uint8_t*>(const_cast<void*>(data))) != daisy::QSPIHandle::Result::OK) return false;
    dsy_dma_invalidate_cache_for_buffer(static_cast<uint8_t*>(const_cast<void*>(Data(offset))), room);
    return std::memcmp(Data(offset), data, size) == 0;
}

} // namespace flash
} // namespace app
