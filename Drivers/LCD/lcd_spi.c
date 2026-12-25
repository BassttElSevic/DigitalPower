#include "lcd_spi.h"
#include "bsp.h"
#include "pins.h"
#if WITH_LCD
#include "FreeRTOS.h"
#include "task.h"
#endif

enum { SPI_HZ = BSP_APB1_HZ / 2, PIXELS_PER_MS = SPI_HZ / 16000 };
_Static_assert(SPI_HZ == 12000000U, "Check SPI2 divider for display");

/* U15 on 2026-12-22. BL (pin 8) is tied to 3V3, not a GPIO. */
enum { RESET_PIN = 6, DC_PIN = 7, CS_PIN = 8, SCK_PIN = 13, MOSI_PIN = 15 };

#if WITH_LCD
enum { LCD_DMA_PRIORITY = 7 };
_Static_assert((LCD_DMA_PRIORITY << (8 - __NVIC_PRIO_BITS)) >= configMAX_SYSCALL_INTERRUPT_PRIORITY,
               "LCD DMA interrupt must be allowed to call FreeRTOS");
static TaskHandle_t lcd_owner;
#endif

static void control(unsigned pin, bool high)
{
    GPIOC->BSRR = 1UL << (pin + (high ? 0U : 16U));
}

void LCD_WaitMs(unsigned ms)
{
    /* The first tick may be imminent. Allow a full reset/sleep-out interval. */
    BSP_SleepMs(ms + 1U);
}

static void spi_pin(unsigned n)
{
    GPIOB->OSPEEDR = (GPIOB->OSPEEDR & ~(3UL << (2*n))) | (2UL << (2*n));
    BSP_PinAF(GPIOB, n, 5U, false);
}

void LCD_BusInit(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOBEN | RCC_AHB1ENR_GPIOCEN;
#if WITH_LCD
    RCC->AHB1ENR |= RCC_AHB1ENR_DMA1EN;
    NVIC_DisableIRQ(DMA1_Stream4_IRQn);
    NVIC_SetPriority(DMA1_Stream4_IRQn, LCD_DMA_PRIORITY);
    lcd_owner = xTaskGetCurrentTaskHandle();
#endif
    RCC->APB1ENR |= RCC_APB1ENR_SPI2EN;
    (void)RCC->APB1ENR;
    RCC->APB1RSTR |= RCC_APB1RSTR_SPI2RST;
    RCC->APB1RSTR &= ~RCC_APB1RSTR_SPI2RST;
    control(CS_PIN, true);
    control(DC_PIN, true);
    control(RESET_PIN, false);
    for (unsigned n = RESET_PIN; n <= CS_PIN; ++n) {
        GPIOC->OTYPER &= ~(1UL << n);
        GPIOC->PUPDR &= ~(3UL << (2*n));
        GPIOC->MODER = (GPIOC->MODER & ~(3UL << (2*n))) | (1UL << (2*n));
    }
    spi_pin(SCK_PIN);
    spi_pin(MOSI_PIN);
    /* Keep mode 0 idle level while SPE is cleared to change frame size. */
    GPIOB->PUPDR |= 2UL << (2*SCK_PIN);
    /* SPI2 TX only. Mode 0, MSB first, BR=000 gives PCLK1 / 2. */
    SPI2->CR1 = SPI_CR1_BIDIMODE | SPI_CR1_BIDIOE | SPI_CR1_MSTR |
                SPI_CR1_SSM | SPI_CR1_SSI;
    SPI2->CR1 |= SPI_CR1_SPE;
    LCD_WaitMs(100);
    control(RESET_PIN, true);
    LCD_WaitMs(100);
}

static bool wait_for(uint32_t mask, uint32_t value)
{
    uint32_t start = BSP_Micros();
    while ((SPI2->SR & mask) != value) {
        if (BSP_Micros() - start >= 1000U)
            return (SPI2->SR & mask) == value;
    }
    return true;
}

static bool drain(void)
{
    /* RM0402 26.3.10: BSY can lag a write to DR. Check TXE first. */
    return wait_for(SPI_SR_TXE, SPI_SR_TXE) && wait_for(SPI_SR_BSY, 0);
}

bool LCD_BusWrite(bool data, const uint8_t *bytes, size_t length)
{
    control(DC_PIN, data);
    control(CS_PIN, false);
    bool ok = true;
    for (size_t i = 0; i < length; ++i) {
        if (!wait_for(SPI_SR_TXE, SPI_SR_TXE)) {
            ok = false;
            break;
        }
        SPI2->DR = bytes[i];
    }
    /* Keep DC and CS stable until the shift register has drained. */
    ok = drain() && ok;
    control(CS_PIN, true);
    return ok;
}

#if WITH_LCD
/* Only Stream4 belongs to SPI2 TX. Stream1 drives the LEDs independently. */
enum { DMA_EVENTS = DMA_HISR_TCIF4 | DMA_HISR_TEIF4 | DMA_HISR_DMEIF4 };

void DMA1_Stream4_IRQHandler(void)
{
    if (!(DMA1->HISR & DMA_EVENTS)) return;
    /* Keep the result latched in HISR until the task inspects it. */
    NVIC_DisableIRQ(DMA1_Stream4_IRQn);
    BaseType_t wake = pdFALSE;
    vTaskNotifyGiveFromISR(lcd_owner, &wake);
    portYIELD_FROM_ISR(wake);
}

static bool stop_stream(void)
{
    NVIC_DisableIRQ(DMA1_Stream4_IRQn);
    DMA1_Stream4->CR &= ~DMA_SxCR_EN;
    uint32_t start = BSP_Micros();
    while (DMA1_Stream4->CR & DMA_SxCR_EN) {
        if (BSP_Micros() - start >= 1000U)
            return !(DMA1_Stream4->CR & DMA_SxCR_EN);
    }
    return true;
}

static void clear_events(void)
{
    DMA1->HIFCR = DMA_HIFCR_CTCIF4 | DMA_HIFCR_CHTIF4 | DMA_HIFCR_CTEIF4 |
                  DMA_HIFCR_CDMEIF4 | DMA_HIFCR_CFEIF4;
    __DSB();
    NVIC_ClearPendingIRQ(DMA1_Stream4_IRQn);
    /* A completion IRQ can race the return from a timed-out wait. */
    (void)ulTaskNotifyTake(pdTRUE, 0);
}

static bool dma_pixels(const uint16_t *pixels, size_t count, bool repeat)
{
    if (!stop_stream()) return false;
    clear_events();
    DMA_Stream_TypeDef *stream = DMA1_Stream4;
    stream->PAR = (uint32_t)&SPI2->DR;
    stream->M0AR = (uint32_t)pixels;
    stream->NDTR = count;
    stream->FCR = 0; /* Direct mode. Channel 0, normal, halfword to halfword. */
    stream->CR = DMA_SxCR_DIR_0 | DMA_SxCR_MSIZE_0 | DMA_SxCR_PSIZE_0 |
                 (repeat ? 0U : DMA_SxCR_MINC) | DMA_SxCR_TCIE |
                 DMA_SxCR_TEIE | DMA_SxCR_DMEIE;
    NVIC_EnableIRQ(DMA1_Stream4_IRQn);
    __DMB();
    /* RM0402 26.3.11: enable the stream before TXDMAEN, then enable SPI. */
    stream->CR |= DMA_SxCR_EN;
    SPI2->CR2 |= SPI_CR2_TXDMAEN;
    SPI2->CR1 |= SPI_CR1_SPE;

    /* Allow for bus contention and scheduling after the last pixel. */
    TickType_t timeout = pdMS_TO_TICKS((count + PIXELS_PER_MS - 1) / PIXELS_PER_MS + 20U);
    bool notified = ulTaskNotifyTake(pdTRUE, timeout) != 0;
    bool stopped = stop_stream();
    /* A manual stop can also raise TCIF, so check the remaining count. */
    bool ok = notified && stopped && (DMA1->HISR & DMA_EVENTS) == DMA_HISR_TCIF4 &&
              stream->NDTR == 0;
    clear_events();
    return ok;
}
#endif

bool LCD_BusPixels(const uint16_t *pixels, size_t count, bool repeat)
{
    if (!pixels || ((uintptr_t)pixels & 1U) || !count || count > UINT16_MAX || !drain())
        return false;
    SPI2->CR1 &= ~SPI_CR1_SPE;
    SPI2->CR1 |= SPI_CR1_DFF;
    control(DC_PIN, true);
    control(CS_PIN, false);
#if WITH_LCD
    bool ok = dma_pixels(pixels, count, repeat);
#else
    /* Keep the dormant Flash API small when the LCD task is not built. */
    SPI2->CR1 |= SPI_CR1_SPE;
    bool ok = true;
    for (size_t i = 0; i < count; ++i) {
        if (!wait_for(SPI_SR_TXE, SPI_SR_TXE)) {
            ok = false;
            break;
        }
        SPI2->DR = pixels[repeat ? 0 : i];
    }
#endif
    /* TC only means the final pixel reached DR. Keep CS low until shifted. */
    ok = drain() && ok;
    control(CS_PIN, true);
    SPI2->CR1 &= ~SPI_CR1_SPE;
    SPI2->CR2 &= ~SPI_CR2_TXDMAEN;
    SPI2->CR1 &= ~SPI_CR1_DFF;
    SPI2->CR1 |= SPI_CR1_SPE;
    return ok;
}
