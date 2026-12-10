/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * File Name          : freertos.c
  * Description        : Code for freertos applications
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

/* Includes ------------------------------------------------------------------*/
#include "FreeRTOS.h"
#include "task.h"
#include "main.h"
#include "cmsis_os.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "SEGGER_RTT.h"
#include "lcd.h"
#include "touchpad.h"
#include "app_config.h"
#include "app_storage.h"
#include "app_demo.h"
#include "app_launcher.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
/* USER CODE BEGIN Variables */
osThreadId_t lvglTaskHandle;
const osThreadAttr_t lvglTask_attributes = {
  .name = "lvglTask",
  .stack_size = 512 * 16,  /* 8 KB stack for LVGL + app callbacks */
  .priority = (osPriority_t) osPriorityHigh,
};
/* USER CODE END Variables */
/* Definitions for defaultTask */
osThreadId_t defaultTaskHandle;
const osThreadAttr_t defaultTask_attributes = {
  .name = "defaultTask",
  .stack_size = 128 * 10,  /* 1280 B stack for FatFs mount & heartbeat */
  .priority = (osPriority_t) osPriorityNormal,
};

/* Private function prototypes -----------------------------------------------*/
/* USER CODE BEGIN FunctionPrototypes */
void StartLvglTask(void *argument);
static void my_print(lv_log_level_t level, const char *buf);
static void handle_b1_button(void);
/* USER CODE END FunctionPrototypes */

void StartDefaultTask(void *argument);

void MX_FREERTOS_Init(void); /* (MISRA C 2004 rule 8.1) */

/**
  * @brief  FreeRTOS initialization
  * @param  None
  * @retval None
  */
void MX_FREERTOS_Init(void) {
  /* USER CODE BEGIN Init */
  /* Initialize shared SPI2 / LCD DMA semaphores before starting tasks */
  DEV_SPI_SyncInit();
  /* USER CODE END Init */

  /* USER CODE BEGIN RTOS_MUTEX */
  /* add mutexes, ... */
  /* USER CODE END RTOS_MUTEX */

  /* USER CODE BEGIN RTOS_SEMAPHORES */
  /* add semaphores, ... */
  /* USER CODE END RTOS_SEMAPHORES */

  /* USER CODE BEGIN RTOS_TIMERS */
  /* start timers, add new ones, ... */
  /* USER CODE END RTOS_TIMERS */

  /* USER CODE BEGIN RTOS_QUEUES */
  /* add queues, ... */
  /* USER CODE END RTOS_QUEUES */

  /* Create the thread(s) */
  /* creation of defaultTask */
  defaultTaskHandle = osThreadNew(StartDefaultTask, NULL, &defaultTask_attributes);

  /* USER CODE BEGIN RTOS_THREADS */
  lvglTaskHandle = osThreadNew(StartLvglTask, NULL, &lvglTask_attributes);
  /* USER CODE END RTOS_THREADS */

  /* USER CODE BEGIN RTOS_EVENTS */
  /* add events, ... */
  /* USER CODE END RTOS_EVENTS */

}

/* USER CODE BEGIN Header_StartDefaultTask */
/**
  * @brief  Function implementing the defaultTask thread.
  * @param  argument: Not used
  * @retval None
  */
/* USER CODE END Header_StartDefaultTask */
void StartDefaultTask(void *argument)
{
  /* USER CODE BEGIN StartDefaultTask */
  (void)argument;

  /* Brief delay so LCD init completes before probing SPI SD card */
  osDelay(250);
  app_storage_init();

  /* Gentle LD2 heartbeat LED */
  for (;;)
  {
    HAL_GPIO_TogglePin(LD2_GPIO_Port, LD2_Pin);
    osDelay(1000);
  }
  /* USER CODE END StartDefaultTask */
}

/* Private application code --------------------------------------------------*/
/* USER CODE BEGIN Application */

static void handle_b1_button(void)
{
  if (!g_b1_pressed_flag) {
    return;
  }
  g_b1_pressed_flag = 0U;

  /* Cycle backlight 20 -> 40 -> 60 -> 80 -> 100 -> 20 (never black out) */
  uint8_t cur = DEV_GetBacklight();
  uint8_t next = (cur >= 100U) ? 20U : (uint8_t)(((cur / 20U) + 1U) * 20U);
  if (next > 100U) {
    next = 100U;
  }

  DEV_SetBacklight(next);
  SEGGER_RTT_printf(0, "[B1] Backlight -> %u%%\r\n", next);

#if (APP_ACTIVE_MODE == APP_MODE_DEMO)
  app_demo_on_brightness_changed(next);
#else
  app_launcher_on_brightness_changed(next);
#endif
}

void StartLvglTask(void *argument)
{
  (void)argument;

  if (DEV_ModuleInit() != 0)
  {
    SEGGER_RTT_printf(0, "[ERR] DEV_ModuleInit failed.\r\n");
    DEV_ModuleExit();
  }

  lv_init();
#if LV_USE_LOG
  lv_log_register_print_cb(my_print);
#endif
  lv_tick_set_cb(HAL_GetTick);
  lv_port_display_init();

#if APP_BOOT_COLOR_TEST
  st7789_clear(0xF800); /* Red */
  DEV_Delay_ms(300);
  st7789_clear(0x07E0); /* Green */
  DEV_Delay_ms(300);
  st7789_clear(0xFFFF); /* White */
#endif

  lv_port_indev_init();

#if (APP_ACTIVE_MODE == APP_MODE_DEMO)
  SEGGER_RTT_printf(0, "[APP] Starting Legacy Demo mode\r\n");
  app_demo_start();
#else
  SEGGER_RTT_printf(0, "[APP] Starting Mini Game & Tool Hub\r\n");
  app_launcher_start();
#endif

  for (;;)
  {
    handle_b1_button();

    uint32_t delay_ms = lv_timer_handler();
    if (delay_ms < 2U) {
      delay_ms = 2U;
    } else if (delay_ms > 20U) {
      delay_ms = 20U;
    }
    osDelay(delay_ms);
  }
}

static void my_print(lv_log_level_t level, const char *buf)
{
  if (__get_IPSR() != 0U) {
    return;
  }

  const char *color;
  const char *tag;

  switch (level) {
    case LV_LOG_LEVEL_TRACE: color = "\x1B[90m"; tag = "[TRACE]"; break;
    case LV_LOG_LEVEL_INFO:  color = "\x1B[32m"; tag = "[INFO]";  break;
    case LV_LOG_LEVEL_WARN:  color = "\x1B[33m"; tag = "[WARN]";  break;
    case LV_LOG_LEVEL_ERROR: color = "\x1B[31m"; tag = "[ERROR]"; break;
    case LV_LOG_LEVEL_USER:  color = "\x1B[36m"; tag = "[USER]";  break;
    default:                 color = "";         tag = "[UNK]";   break;
  }

  SEGGER_RTT_printf(0, "%s%s\x1B[0m %s", color, tag, buf);
}

void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName)
{
  (void)xTask;
  SEGGER_RTT_printf(0, RTT_CTRL_TEXT_RED "[FATAL] Stack overflow: %s\r\n" RTT_CTRL_RESET, pcTaskName);
  __disable_irq();
  for (;;) {}
}

void vApplicationMallocFailedHook(void)
{
  SEGGER_RTT_printf(0, RTT_CTRL_TEXT_RED "[FATAL] FreeRTOS malloc failed in task: %s\r\n" RTT_CTRL_RESET,
                    pcTaskGetName(NULL));
  __disable_irq();
  for (;;) {}
}

/* USER CODE END Application */
