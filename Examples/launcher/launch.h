// WYATT launcher - starts a firmware image exactly like the Daisy bootloader does
#pragma once
#include <cstdint>

namespace launch {

// The method needs the Daisy bootloader v6.0 or newer
bool Supported();

// image: 8-byte aligned, outside of the AXI SRAM. Does not return.
[[noreturn]] void Start(const uint8_t* image, uint32_t size);

} // namespace launch
