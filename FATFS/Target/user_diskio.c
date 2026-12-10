/* USER CODE BEGIN Header */
/**
 ******************************************************************************
  * @file    user_diskio.c
  * @brief   SPI SD Card DiskIO driver for FatFs (STM32F411 + FreeRTOS)
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
 /* USER CODE END Header */

/* USER CODE BEGIN DECL */

/* Includes ------------------------------------------------------------------*/
#include <string.h>
#include "ff_gen_drv.h"
#include "main.h"
#include "spi.h"
#include "DEV_Config.h"

/* Private define ------------------------------------------------------------*/
#define SD_CS_LOW()             HAL_GPIO_WritePin(SD_CS_GPIO_Port, SD_CS_Pin, GPIO_PIN_RESET)
#define SD_CS_HIGH()            HAL_GPIO_WritePin(SD_CS_GPIO_Port, SD_CS_Pin, GPIO_PIN_SET)

#define SD_SPI_TIMEOUT_MS       100U
#define SD_WAIT_READY_MS        200U
#define SD_DATA_TOKEN_MS        200U
#define SD_INIT_ACMD41_MS       500U
#define SD_CMD0_MAX_RETRY       5U
#define SD_BULK_CHUNK_SIZE      64U

/* SD Card Commands */
#define CMD0    0   /* GO_IDLE_STATE */
#define CMD1    1   /* SEND_OP_COND */
#define CMD8    8   /* SEND_IF_COND */
#define CMD9    9   /* SEND_CSD */
#define CMD10   10  /* SEND_CID */
#define CMD12   12  /* STOP_TRANSMISSION */
#define CMD16   16  /* SET_BLOCKLEN */
#define CMD17   17  /* READ_SINGLE_BLOCK */
#define CMD18   18  /* READ_MULTIPLE_BLOCK */
#define CMD23   23  /* SET_BLOCK_COUNT */
#define CMD24   24  /* WRITE_BLOCK */
#define CMD25   25  /* WRITE_MULTIPLE_BLOCK */
#define CMD41   41  /* SEND_OP_COND (ACMD) */
#define CMD55   55  /* APP_CMD */
#define CMD58   58  /* READ_OCR */

/* SD Card Types */
#define SD_TYPE_V1      0x01
#define SD_TYPE_V2      0x02
#define SD_TYPE_V2HC    0x04

/* Private variables ---------------------------------------------------------*/
static volatile DSTATUS Stat = STA_NOINIT;
static uint8_t CardType = 0;

/* Constant 0xFF buffer in Flash for fast bulk SPI reads */
static const uint8_t s_spi_dummy_ff[SD_BULK_CHUNK_SIZE] = {
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF
};

/* USER CODE END DECL */

/* Private function prototypes -----------------------------------------------*/
DSTATUS USER_initialize (BYTE pdrv);
DSTATUS USER_status (BYTE pdrv);
DRESULT USER_read (BYTE pdrv, BYTE *buff, DWORD sector, UINT count);
#if _USE_WRITE == 1
  DRESULT USER_write (BYTE pdrv, const BYTE *buff, DWORD sector, UINT count);
#endif /* _USE_WRITE == 1 */
#if _USE_IOCTL == 1
  DRESULT USER_ioctl (BYTE pdrv, BYTE cmd, void *buff);
#endif /* _USE_IOCTL == 1 */

Diskio_drvTypeDef  USER_Driver =
{
  USER_initialize,
  USER_status,
  USER_read,
#if  _USE_WRITE
  USER_write,
#endif  /* _USE_WRITE == 1 */
#if  _USE_IOCTL == 1
  USER_ioctl,
#endif /* _USE_IOCTL == 1 */
};

/* Private functions ---------------------------------------------------------*/

static uint8_t SPI_ReadWriteByte(uint8_t data)
{
    uint8_t rx_data = 0xFF;
    HAL_SPI_TransmitReceive(&hspi2, &data, &rx_data, 1U, SD_SPI_TIMEOUT_MS);
    return rx_data;
}

static uint8_t SD_WaitReady(uint32_t timeout_ms)
{
    uint32_t start = HAL_GetTick();
    while (SPI_ReadWriteByte(0xFF) != 0xFF) {
        if ((HAL_GetTick() - start) >= timeout_ms) {
            return 1;
        }
    }
    return 0;
}

static void SD_Deselect(void)
{
    SD_CS_HIGH();
    SPI_ReadWriteByte(0xFF);
    DEV_SPI_BusUnlock();
}

static uint8_t SD_Select(void)
{
    DEV_SPI_BusLock();
    SD_CS_LOW();
    if (SD_WaitReady(SD_WAIT_READY_MS) != 0) {
        SD_Deselect();
        return 1;
    }
    return 0;
}

static uint8_t SD_SendCmd(uint8_t cmd, uint32_t arg, uint8_t crc)
{
    uint8_t frame[6];
    uint8_t res;
    uint8_t n;

    if (cmd != CMD12 && cmd != CMD0) {
        if (SD_WaitReady(SD_WAIT_READY_MS) != 0) {
            return 0xFF;
        }
    }

    frame[0] = (uint8_t)(cmd | 0x40U);
    frame[1] = (uint8_t)(arg >> 24);
    frame[2] = (uint8_t)(arg >> 16);
    frame[3] = (uint8_t)(arg >> 8);
    frame[4] = (uint8_t)(arg);
    frame[5] = crc;
    HAL_SPI_Transmit(&hspi2, frame, 6U, SD_SPI_TIMEOUT_MS);

    if (cmd == CMD12) {
        SPI_ReadWriteByte(0xFF);
    }

    n = 10U;
    do {
        res = SPI_ReadWriteByte(0xFF);
    } while ((res & 0x80U) && --n);

    return res;
}

static uint8_t SD_ReceiveData(uint8_t *buff, uint32_t len)
{
    uint8_t res;
    uint32_t start = HAL_GetTick();

    do {
        res = SPI_ReadWriteByte(0xFF);
        if (res == 0xFE) {
            break;
        }
    } while ((HAL_GetTick() - start) < SD_DATA_TOKEN_MS);

    if (res != 0xFE) {
        return 1;
    }

    /* Fast chunked SPI receive instead of byte-by-byte HAL overhead */
    while (len > 0U) {
        uint16_t chunk = (len > SD_BULK_CHUNK_SIZE) ? SD_BULK_CHUNK_SIZE : (uint16_t)len;
        if (HAL_SPI_TransmitReceive(&hspi2, (uint8_t *)s_spi_dummy_ff, buff, chunk, SD_SPI_TIMEOUT_MS) != HAL_OK) {
            return 1;
        }
        buff += chunk;
        len -= chunk;
    }

    SPI_ReadWriteByte(0xFF); /* Discard 16-bit CRC */
    SPI_ReadWriteByte(0xFF);

    return 0;
}

#if _USE_WRITE == 1
static uint8_t SD_SendBlock(const uint8_t *buff, uint8_t token)
{
    uint8_t res;

    if (SD_WaitReady(SD_WAIT_READY_MS) != 0) {
        return 1;
    }

    SPI_ReadWriteByte(token);
    if (token != 0xFD) {
        if (HAL_SPI_Transmit(&hspi2, (uint8_t *)buff, 512U, SD_SPI_TIMEOUT_MS) != HAL_OK) {
            return 1;
        }
        SPI_ReadWriteByte(0xFF); /* Dummy CRC */
        SPI_ReadWriteByte(0xFF);
        res = SPI_ReadWriteByte(0xFF);
        if ((res & 0x1FU) != 0x05U) {
            return 1;
        }
    }
    return 0;
}
#endif

/**
  * @brief  Initializes a Drive
  * @param  pdrv: Physical drive number (0..)
  * @retval DSTATUS: Operation status
  */
DSTATUS USER_initialize (
    BYTE pdrv           /* Physical drive number to identify the drive */
)
{
  /* USER CODE BEGIN INIT */
    uint8_t n, cmd, ty, ocr[4];
    uint32_t saved_prescaler;

    if (pdrv) return STA_NOINIT;

    DEV_SPI_BusLock();

    saved_prescaler = hspi2.Init.BaudRatePrescaler;

    /* Slow clock (~164 kHz from 42 MHz PCLK1) for SD card identification */
    hspi2.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_256;
    HAL_SPI_Init(&hspi2);

    SD_CS_HIGH();
    for (n = 10U; n > 0U; n--) {
        SPI_ReadWriteByte(0xFF);
    }

    SD_CS_LOW();
    ty = 0;

    /* Quick CMD0 probe: fail fast (<10ms) if no SD card is inserted */
    uint8_t cmd0_res = 0xFF;
    for (n = 0; n < SD_CMD0_MAX_RETRY; n++) {
        cmd0_res = SD_SendCmd(CMD0, 0, 0x95);
        if (cmd0_res == 1U) {
            break;
        }
    }

    if (cmd0_res == 1U) {
        uint32_t init_start = HAL_GetTick();
        if (SD_SendCmd(CMD8, 0x1AA, 0x87) == 1U) {
            /* SDv2 */
            for (n = 0; n < 4U; n++) ocr[n] = SPI_ReadWriteByte(0xFF);
            if (ocr[2] == 0x01 && ocr[3] == 0xAA) {
                while ((HAL_GetTick() - init_start) < SD_INIT_ACMD41_MS) {
                    if (SD_SendCmd(CMD55, 0, 0) <= 1U && SD_SendCmd(CMD41, 1UL << 30, 0) == 0U) {
                        if (SD_SendCmd(CMD58, 0, 0) == 0U) {
                            for (n = 0; n < 4U; n++) ocr[n] = SPI_ReadWriteByte(0xFF);
                            ty = (ocr[0] & 0x40U) ? SD_TYPE_V2HC : SD_TYPE_V2;
                        }
                        break;
                    }
                }
            }
        } else {
            /* SDv1 or MMCv3 */
            if (SD_SendCmd(CMD55, 0, 0) <= 1U && SD_SendCmd(CMD41, 0, 0) <= 1U) {
                ty = SD_TYPE_V1;
                cmd = CMD41;
            } else {
                ty = SD_TYPE_V1;
                cmd = CMD1;
            }
            uint8_t ready = 0;
            while ((HAL_GetTick() - init_start) < SD_INIT_ACMD41_MS) {
                if (cmd == CMD41) {
                    if (SD_SendCmd(CMD55, 0, 0) <= 1U && SD_SendCmd(CMD41, 0, 0) == 0U) {
                        ready = 1;
                        break;
                    }
                } else {
                    if (SD_SendCmd(CMD1, 0, 0) == 0U) {
                        ready = 1;
                        break;
                    }
                }
            }
            if (!ready || SD_SendCmd(CMD16, 512, 0) != 0U) {
                ty = 0;
            }
        }
    }
    CardType = ty;

    SD_CS_HIGH();
    SPI_ReadWriteByte(0xFF);

    /* Restore original high-speed SPI2 clock (21 MHz at PCLK1=42MHz with PRESCALER_2) */
    hspi2.Init.BaudRatePrescaler = saved_prescaler;
    HAL_SPI_Init(&hspi2);

    if (ty) {
        Stat &= ~STA_NOINIT;
    } else {
        Stat |= STA_NOINIT;
    }

    DEV_SPI_BusUnlock();

    return Stat;
  /* USER CODE END INIT */
}

/**
  * @brief  Gets Disk Status
  * @param  pdrv: Physical drive number (0..)
  * @retval DSTATUS: Operation status
  */
DSTATUS USER_status (
    BYTE pdrv       /* Physical drive number to identify the drive */
)
{
  /* USER CODE BEGIN STATUS */
    if (pdrv) return STA_NOINIT;
    return Stat;
  /* USER CODE END STATUS */
}

/**
  * @brief  Reads Sector(s)
  */
DRESULT USER_read (
    BYTE pdrv,
    BYTE *buff,
    DWORD sector,
    UINT count
)
{
  /* USER CODE BEGIN READ */
    if (pdrv || !count) return RES_PARERR;
    if (Stat & STA_NOINIT) return RES_NOTRDY;

    if (SD_Select() != 0) return RES_NOTRDY;

    if (!(CardType & SD_TYPE_V2HC)) sector *= 512;

    if (count == 1) {
        if ((SD_SendCmd(CMD17, sector, 0) == 0) && (SD_ReceiveData(buff, 512) == 0)) {
            count = 0;
        }
    } else {
        if (SD_SendCmd(CMD18, sector, 0) == 0) {
            do {
                if (SD_ReceiveData(buff, 512)) break;
                buff += 512;
            } while (--count);
            SD_SendCmd(CMD12, 0, 0);
        }
    }

    SD_Deselect();

    return count ? RES_ERROR : RES_OK;
  /* USER CODE END READ */
}

/**
  * @brief  Writes Sector(s)
  */
#if _USE_WRITE == 1
DRESULT USER_write (
    BYTE pdrv,
    const BYTE *buff,
    DWORD sector,
    UINT count
)
{
  /* USER CODE BEGIN WRITE */
    if (pdrv || !count) return RES_PARERR;
    if (Stat & STA_NOINIT) return RES_NOTRDY;

    if (SD_Select() != 0) return RES_NOTRDY;

    if (!(CardType & SD_TYPE_V2HC)) sector *= 512;

    if (count == 1) {
        if ((SD_SendCmd(CMD24, sector, 0) == 0) && (SD_SendBlock(buff, 0xFE) == 0)) {
            count = 0;
        }
    } else {
        /* ACMD23 pre-erase for all SD card versions (V1, V2, V2HC) */
        if (CardType & (SD_TYPE_V1 | SD_TYPE_V2 | SD_TYPE_V2HC)) {
            SD_SendCmd(CMD55, 0, 0);
            SD_SendCmd(CMD23, count, 0);
        }
        if (SD_SendCmd(CMD25, sector, 0) == 0) {
            do {
                if (SD_SendBlock(buff, 0xFC)) break;
                buff += 512;
            } while (--count);
            if (SD_SendBlock(0, 0xFD)) count = 1;
        }
    }

    SD_Deselect();

    return count ? RES_ERROR : RES_OK;
  /* USER CODE END WRITE */
}
#endif /* _USE_WRITE == 1 */

/**
  * @brief  I/O control operation
  */
#if _USE_IOCTL == 1
DRESULT USER_ioctl (
    BYTE pdrv,
    BYTE cmd,
    void *buff
)
{
  /* USER CODE BEGIN IOCTL */
    DRESULT res;
    uint8_t n, csd[16];
    uint32_t csize;

    if (pdrv) return RES_PARERR;
    if (Stat & STA_NOINIT) return RES_NOTRDY;

    if (SD_Select() != 0) return RES_NOTRDY;

    res = RES_ERROR;
    switch (cmd) {
        case CTRL_SYNC:
            if (SD_WaitReady(SD_WAIT_READY_MS) == 0) res = RES_OK;
            break;

        case GET_SECTOR_COUNT:
            if ((SD_SendCmd(CMD9, 0, 0) == 0) && (SD_ReceiveData(csd, 16) == 0)) {
                if ((csd[0] >> 6) == 1) { /* SDHC */
                    csize = csd[9] + ((uint32_t)csd[8] << 8) + ((uint32_t)(csd[7] & 63) << 16) + 1;
                    *(DWORD*)buff = csize << 10;
                } else { /* SDV1 or SDV2 */
                    n = (csd[5] & 15) + ((csd[10] & 128) >> 7) + ((csd[9] & 3) << 1) + 2;
                    csize = (csd[8] >> 6) + ((uint16_t)csd[7] << 2) + ((uint16_t)(csd[6] & 3) << 10) + 1;
                    *(DWORD*)buff = csize << (n - 9);
                }
                res = RES_OK;
            }
            break;

        case GET_SECTOR_SIZE:
            *(WORD*)buff = 512;
            res = RES_OK;
            break;

        case GET_BLOCK_SIZE:
            *(DWORD*)buff = 128;
            res = RES_OK;
            break;

        default:
            res = RES_PARERR;
            break;
    }

    SD_Deselect();

    return res;
  /* USER CODE END IOCTL */
}
#endif /* _USE_IOCTL == 1 */
