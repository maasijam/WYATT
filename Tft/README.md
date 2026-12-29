# WYATT display driver

Driver for the 320 x 240 TFT (ILI9341) of WYATT: frame buffer, transfer with SPI and DMA, lines, rectangles, circles, triangles and text.

| File | Contents |
| --- | --- |
| `ili9341_ui_driver.hpp/.cpp` | the display |
| `ui_driver.hpp` | names of the colors |
| `dma2d.hpp/.cpp` | fast rectangles with the DMA2D unit |

```cpp
static uint8_t DMA_BUFFER_MEM_SECTION alignas(4) frame_buffer[ILI9341UiDriver::kBufferSize];
ILI9341UiDriver tft;

tft.Init(frame_buffer);
while(true)
    if(tft.IsRender()) {
        tft.Fill(COLOR_BLACK);
        tft.WriteString("WYATT", 10, 10, Font_11x18, COLOR_YELLOW);
        tft.Update();
    }
```

Call `Init()` after the `Init()` of the Daisy and before starting audio, ADC or SD card: it also excludes the DMA memory of libDaisy
(256 KB from 0x30000000) from the cache, because the picture needs 150 KB of it. libDaisy itself needs no change.

## License
MIT, Copyright (c) 2026 maasijam. The values of the power and gamma settings come from
[STM32-ILI9341](https://github.com/martnak/STM32-ILI9341), Copyright (c) 2017 martnak, MIT License, see [LICENSE-martnak](LICENSE-martnak).
