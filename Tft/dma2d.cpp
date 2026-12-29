// WYATT display - fills rectangles with the DMA2D unit of the STM32H7
//
// Copyright (c) 2026 maasijam, MIT License
// Registers: STM32H750 reference manual RM0433, chapter "Chrom-Art Accelerator controller (DMA2D)"
#include "dma2d.hpp"
#include "stm32h7xx_hal.h"

namespace dma2d
{
static constexpr uint32_t kRegisterToMemory = 3u << DMA2D_CR_MODE_Pos;
static constexpr uint32_t kRgb565           = 2u << DMA2D_OPFCCR_CM_Pos;
static constexpr int      kSmall            = 24; // up to this number of pixels the CPU is faster than the setup

// The CPU must see the same memory as DMA2D and the DMA of the SPI, so the frame buffer must not be cached. libDaisy only
// excludes the first 32 KB of its DMA memory. This sets the same region to 256 KB (SRAM1 and SRAM2)
static void UncacheDmaMemory()
{
    const uint32_t interrupts_off = __get_PRIMASK();
    __disable_irq();
    SCB_CleanInvalidateDCache(); // nothing of this memory may stay in the cache

    MPU_Region_InitTypeDef region = {};
    region.Enable           = MPU_REGION_ENABLE;
    region.Number           = MPU_REGION_NUMBER0;
    region.BaseAddress      = 0x30000000;
    region.Size             = MPU_REGION_SIZE_256KB;
    region.AccessPermission = MPU_REGION_FULL_ACCESS;
    region.TypeExtField     = MPU_TEX_LEVEL1;
    region.IsCacheable      = MPU_ACCESS_NOT_CACHEABLE;
    region.IsBufferable     = MPU_ACCESS_NOT_BUFFERABLE;
    region.IsShareable      = MPU_ACCESS_SHAREABLE;
    region.DisableExec      = MPU_INSTRUCTION_ACCESS_ENABLE;
    HAL_MPU_Disable();
    HAL_MPU_ConfigRegion(&region);
    HAL_MPU_Enable(MPU_PRIVILEGED_DEFAULT);

    if(!interrupts_off)
        __enable_irq();
}

void Init()
{
    UncacheDmaMemory();
    __HAL_RCC_DMA2D_CLK_ENABLE();
    DMA2D->OPFCCR = kRgb565;
}

void Fill(uint16_t* first, int width, int height, int stride, uint16_t value)
{
    if(width <= 0 || height <= 0)
        return;
    if(width * height <= kSmall)
    {
        for(; height > 0; height--, first += stride)
            for(int i = 0; i < width; i++)
                first[i] = value;
        return;
    }
    DMA2D->OCOLR = value;
    DMA2D->OMAR  = reinterpret_cast<uint32_t>(first);
    DMA2D->OOR   = static_cast<uint32_t>(stride - width);
    DMA2D->NLR   = (static_cast<uint32_t>(width) << DMA2D_NLR_PL_Pos) | static_cast<uint32_t>(height);
    __DSB(); // pixels written by the CPU have to arrive first
    DMA2D->CR = kRegisterToMemory | DMA2D_CR_START;
    while(DMA2D->CR & DMA2D_CR_START) {}
}
} // namespace dma2d
