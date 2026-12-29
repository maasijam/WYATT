// WYATT display - fills rectangles with the DMA2D unit of the STM32H7
//
// Copyright (c) 2026 maasijam, MIT License
#pragma once

#include <stdint.h>

namespace dma2d
{
// Starts the unit and excludes the DMA memory (256 KB from 0x30000000) from the cache
void Init();

// Fills width * height pixels of 16 bit with the same value and waits until it is done.
// stride: pixels from one row to the next. The memory must not be cached.
void Fill(uint16_t* first, int width, int height, int stride, uint16_t value);
} // namespace dma2d
