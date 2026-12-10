/*****************************************************************************
* | File        :   DEV_Config.c
* | Author      :   Waveshare team (Refactored for STM32F411 + FreeRTOS)
* | Function    :   Hardware underlying interface
******************************************************************************/
#include "DEV_Config.h"
#include "SEGGER_RTT.h"
#include "i2c.h"
#include "spi.h"
#include "tim.h"
#include "cmsis_os.h"

#define DEV_SPI_TIMEOUT_MS   100U
#define DEV_I2C_TIMEOUT_MS   50U

typedef enum {
    DMA_OWNER_NONE = 0,
    DMA_OWNER_LVGL,
    DMA_OWNER_USER,
} dma_owner_t;

/* ISR-safe binary semaphores for SPI2 sharing & async LCD DMA completion */
static osSemaphoreId_t      s_spi2_bus_sem = NULL;
static osSemaphoreId_t      s_lcd_dma_done_sem = NULL;
static osSemaphoreId_t      s_user_dma_done_sem = NULL;
static volatile dma_owner_t s_dma_owner = DMA_OWNER_NONE;
static uint8_t              s_backlight_pct = 50U;

void DEV_SPI_SyncInit(void)
{
    if (s_spi2_bus_sem == NULL) {
        s_spi2_bus_sem = osSemaphoreNew(1U, 1U, NULL);
    }
    if (s_lcd_dma_done_sem == NULL) {
        s_lcd_dma_done_sem = osSemaphoreNew(1U, 0U, NULL);
    }
    if (s_user_dma_done_sem == NULL) {
        s_user_dma_done_sem = osSemaphoreNew(1U, 0U, NULL);
    }
}

void DEV_SPI_BusLock(void)
{
    if (s_spi2_bus_sem != NULL) {
        osSemaphoreAcquire(s_spi2_bus_sem, osWaitForever);
    }
}

void DEV_SPI_BusUnlock(void)
{
    if (s_spi2_bus_sem != NULL) {
        osSemaphoreRelease(s_spi2_bus_sem);
    }
}

/**
 * @brief Set backlight brightness (0..100%)
 */
void DEV_SetBacklight(UWORD Value)
{
    if (Value > 100U) {
        Value = 100U;
    }
    s_backlight_pct = (uint8_t)Value;

    uint32_t compare_value = ((uint32_t)Value * CYCLE_MAX) / 100U;
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_4, compare_value);
}

uint8_t DEV_GetBacklight(void)
{
    return s_backlight_pct;
}

void DEV_Delay_ms(UDOUBLE xms)
{
    if (osKernelGetState() == osKernelRunning) {
        osDelay(xms);
    } else {
        HAL_Delay(xms);
    }
}

static void DEV_GPIO_Init(void)
{
    LCD_CS_1;
    HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_4);
    DEV_SetBacklight(s_backlight_pct);
}

UBYTE DEV_ModuleInit(void)
{
    DEV_SPI_SyncInit();
    DEV_GPIO_Init();
    return 0;
}

void DEV_SPI_WriteByte(uint8_t Value)
{
    DEV_SPI_BusLock();
    LCD_CS_0;
    HAL_SPI_Transmit(&hspi2, &Value, 1U, DEV_SPI_TIMEOUT_MS);
    LCD_CS_1;
    DEV_SPI_BusUnlock();
}

void DEV_SPI_Write_nByte(const uint8_t *pData, uint32_t Len)
{
    if (pData == NULL || Len == 0U) {
        return;
    }

    DEV_SPI_BusLock();
    LCD_CS_0;

    while (Len > 0U) {
        uint16_t chunk = (Len > 65535U) ? 65535U : (uint16_t)Len;
        HAL_SPI_Transmit(&hspi2, (uint8_t *)pData, chunk, DEV_SPI_TIMEOUT_MS);
        pData += chunk;
        Len -= chunk;
    }

    LCD_CS_1;
    DEV_SPI_BusUnlock();
}

static bool dev_spi_start_dma_with_owner(const uint8_t *pData, uint16_t Len, dma_owner_t owner)
{
    if (pData == NULL || Len == 0U) {
        return false;
    }

    s_dma_owner = owner;
    if (HAL_SPI_Transmit_DMA(&hspi2, (uint8_t *)pData, Len) != HAL_OK) {
        s_dma_owner = DMA_OWNER_NONE;
        return false;
    }
    return true;
}

bool DEV_SPI_StartLcdDma(const uint8_t *pData, uint16_t Len)
{
    return dev_spi_start_dma_with_owner(pData, Len, DMA_OWNER_LVGL);
}

void DEV_SPI_WaitLcdDmaDone(void)
{
    if (s_lcd_dma_done_sem != NULL) {
        osSemaphoreAcquire(s_lcd_dma_done_sem, osWaitForever);
    } else {
        while (s_dma_owner == DMA_OWNER_LVGL) {
            /* Fallback before RTOS init */
        }
    }
}

bool DEV_SPI_StartUserDma(const uint8_t *pData, uint16_t Len)
{
    return dev_spi_start_dma_with_owner(pData, Len, DMA_OWNER_USER);
}

void DEV_SPI_WaitUserDmaDone(void)
{
    if (s_user_dma_done_sem != NULL) {
        osSemaphoreAcquire(s_user_dma_done_sem, osWaitForever);
    } else {
        while (s_dma_owner == DMA_OWNER_USER) {
            /* Fallback before RTOS init */
        }
    }
}

static void dev_spi_dma_finish_isr(void)
{
    dma_owner_t owner = s_dma_owner;
    if (owner == DMA_OWNER_NONE) {
        return;
    }

    s_dma_owner = DMA_OWNER_NONE;
    LCD_CS_1;

    if (s_spi2_bus_sem != NULL) {
        osSemaphoreRelease(s_spi2_bus_sem);
    }
    if (owner == DMA_OWNER_LVGL && s_lcd_dma_done_sem != NULL) {
        osSemaphoreRelease(s_lcd_dma_done_sem);
    } else if (owner == DMA_OWNER_USER && s_user_dma_done_sem != NULL) {
        osSemaphoreRelease(s_user_dma_done_sem);
    }
}

void HAL_SPI_TxCpltCallback(SPI_HandleTypeDef *hspi)
{
    if (hspi == &hspi2) {
        dev_spi_dma_finish_isr();
    }
}

void HAL_SPI_ErrorCallback(SPI_HandleTypeDef *hspi)
{
    if (hspi == &hspi2) {
        dev_spi_dma_finish_isr();
    }
}

void DEV_I2C_Init(uint8_t Add)
{
    (void)Add;
}

bool I2C_Write_nByte(uint16_t Reg_addr, const uint8_t *value, uint32_t Length)
{
    return (HAL_I2C_Mem_Write(&hi2c3, ADDR_I2C_TOUCH_WRITE, Reg_addr,
                              I2C_MEMADD_SIZE_8BIT, (uint8_t *)value,
                              (uint16_t)Length, DEV_I2C_TIMEOUT_MS) == HAL_OK);
}

bool I2C_Read_nByte(uint8_t Reg_addr, uint8_t *value, uint32_t Length)
{
    return (HAL_I2C_Mem_Read(&hi2c3, ADDR_I2C_TOUCH_READ, Reg_addr,
                             I2C_MEMADD_SIZE_8BIT, value,
                             (uint16_t)Length, DEV_I2C_TIMEOUT_MS) == HAL_OK);
}

void DEV_ModuleExit(void)
{
    HAL_I2C_DeInit(&hi2c3);
    HAL_SPI_DeInit(&hspi2);
}
