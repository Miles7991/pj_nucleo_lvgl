/*****************************************************************************
* | File        :   DEV_Config.h
* | Author      :   Waveshare team (Refactored for STM32F411 + FreeRTOS)
* | Function    :   Hardware underlying interface
******************************************************************************/
#ifndef _DEV_CONFIG_H_
#define _DEV_CONFIG_H_

#include "Debug.h"
#include "main.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/**
 * Data types kept for compatibility with Waveshare drivers
 **/
#define UBYTE   uint8_t
#define UWORD   uint16_t
#define UDOUBLE uint32_t

/* LCD control pins */
#define LCD_CS_0        HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_RESET)
#define LCD_CS_1        HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET)

#define LCD_RST_0       HAL_GPIO_WritePin(LCD_RST_GPIO_Port, LCD_RST_Pin, GPIO_PIN_RESET)
#define LCD_RST_1       HAL_GPIO_WritePin(LCD_RST_GPIO_Port, LCD_RST_Pin, GPIO_PIN_SET)

#define LCD_DC_0        HAL_GPIO_WritePin(LCD_DC_GPIO_Port, LCD_DC_Pin, GPIO_PIN_RESET)
#define LCD_DC_1        HAL_GPIO_WritePin(LCD_DC_GPIO_Port, LCD_DC_Pin, GPIO_PIN_SET)

#define TP_RST_0        HAL_GPIO_WritePin(TP_RST_GPIO_Port, TP_RST_Pin, GPIO_PIN_RESET)
#define TP_RST_1        HAL_GPIO_WritePin(TP_RST_GPIO_Port, TP_RST_Pin, GPIO_PIN_SET)

#define LCD_SetBacklight(Value) DEV_SetBacklight(Value)

/*------------------------------------------------------------------------------------------------------*/
UBYTE DEV_ModuleInit(void);
void  DEV_ModuleExit(void);

void  DEV_Delay_ms(UDOUBLE xms);

/* SPI2 shared bus synchronization (ISR-safe binary semaphore) */
void  DEV_SPI_SyncInit(void);
void  DEV_SPI_BusLock(void);
void  DEV_SPI_BusUnlock(void);

/* Synchronous SPI LCD helpers */
void  DEV_SPI_WriteByte(UBYTE Value);
void  DEV_SPI_Write_nByte(const uint8_t *pData, uint32_t Len);

/* Asynchronous SPI LCD DMA helpers (bus must be locked by caller before Start) */
bool  DEV_SPI_StartLcdDma(const uint8_t *pData, uint16_t Len);
void  DEV_SPI_WaitLcdDmaDone(void);

/* Separate async DMA completion channel for direct 3D/arcade strip blits */
bool  DEV_SPI_StartUserDma(const uint8_t *pData, uint16_t Len);
void  DEV_SPI_WaitUserDmaDone(void);

/* I2C touch helpers */
void  DEV_I2C_Init(uint8_t Add);
bool  I2C_Write_nByte(uint16_t Reg_addr, const uint8_t *value, uint32_t Length);
bool  I2C_Read_nByte(uint8_t Reg_addr, uint8_t *value, uint32_t Length);

/* PWM backlight control (0..100%) */
void    DEV_SetBacklight(UWORD Value);
uint8_t DEV_GetBacklight(void);

#endif /* _DEV_CONFIG_H_ */
