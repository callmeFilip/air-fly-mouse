/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : usb_device.c
  * @version        : v1.0_Cube
  * @brief          : This file implements the USB Device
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

#include "usb_device.h"
#include "main.h"
#include "tusb.h"
#include "usb_descriptors.h"

/* USER CODE BEGIN Includes */
#include <stdbool.h>

/* USER CODE END Includes */

/* USER CODE BEGIN PV */
/* Private variables ---------------------------------------------------------*/

/* USER CODE END PV */

/* USER CODE BEGIN PFP */
/* Private function prototypes -----------------------------------------------*/

/* USER CODE END PFP */

/* USER CODE BEGIN 0 */
enum
{
  USB_MOUSE_TOTAL_STEPS = 100U,
  USB_MOUSE_STEP_X = 100,
  USB_MOUSE_STEP_PERIOD_MS = 1000U,
  USB_WINDOWS_KEY_PERIOD_MS = 1000U,
  USB_WINDOWS_KEY_HOLD_MS = 20U
};

typedef struct
{
  uint32_t next_mouse_step_ms;
  uint32_t next_windows_key_press_ms;
  uint32_t windows_key_release_ms;
  uint16_t mouse_steps_sent;
  bool windows_key_down;
} usb_demo_state_t;

static usb_demo_state_t s_demo_state;

static void USB_Device_PeripheralInit(void);
static void USB_InputDemo_Reset(void);
static void USB_InputDemo_Task(uint32_t now_ms);

/* USER CODE END 0 */

/*
 * -- Insert your external function declaration here --
 */
/* USER CODE BEGIN 1 */

/* USER CODE END 1 */

/**
  * Init USB device Library, add supported class and start the library
  * @retval None
  */
void MX_USB_DEVICE_Init(void)
{
  tusb_rhport_init_t dev_init = {
      .role = TUSB_ROLE_DEVICE,
      .speed = TUSB_SPEED_FULL};
  tud_configure_dwc2_t dwc2_cfg = CFG_TUD_CONFIGURE_DWC2_DEFAULT;

  USB_Device_PeripheralInit();

  dwc2_cfg.vbus_sensing = false;
  if (!tud_configure(0, TUD_CFGID_DWC2, &dwc2_cfg))
  {
    Error_Handler();
  }

  if (!tusb_init(0, &dev_init))
  {
    Error_Handler();
  }

  USB_InputDemo_Reset();
}

/**
  * @}
  */

/**
  * @}
  */

/* USER CODE BEGIN 1 */
static void USB_Device_PeripheralInit(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  GPIO_InitTypeDef GPIO_InitStruct = {0};
  RCC_PeriphCLKInitTypeDef PeriphClkInitStruct = {0};
  RCC_CRSInitTypeDef CRSInitStruct = {0};

  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI48;
  RCC_OscInitStruct.HSI48State = RCC_HSI48_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_NONE;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  PeriphClkInitStruct.PeriphClockSelection = RCC_PERIPHCLK_USB;
  PeriphClkInitStruct.UsbClockSelection = RCC_USBCLKSOURCE_HSI48;
  if (HAL_RCCEx_PeriphCLKConfig(&PeriphClkInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  HAL_PWREx_EnableUSBVoltageDetector();

  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_USB_OTG_FS_CLK_ENABLE();

  GPIO_InitStruct.Pin = GPIO_PIN_11 | GPIO_PIN_12;
  GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
  GPIO_InitStruct.Alternate = GPIO_AF10_OTG2_FS;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  __HAL_RCC_CRS_CLK_ENABLE();
  CRSInitStruct.Prescaler = RCC_CRS_SYNC_DIV1;
  CRSInitStruct.Source = RCC_CRS_SYNC_SOURCE_USB2;
  CRSInitStruct.Polarity = RCC_CRS_SYNC_POLARITY_RISING;
  CRSInitStruct.ReloadValue = __HAL_RCC_CRS_RELOADVALUE_CALCULATE(48000000U, 1000U);
  CRSInitStruct.ErrorLimitValue = RCC_CRS_ERRORLIMIT_DEFAULT;
  CRSInitStruct.HSI48CalibrationValue = RCC_CRS_HSI48CALIBRATION_DEFAULT;
  HAL_RCCEx_CRSConfig(&CRSInitStruct);

  HAL_NVIC_SetPriority(OTG_FS_IRQn, 0, 0);
  HAL_NVIC_EnableIRQ(OTG_FS_IRQn);
}

static void USB_InputDemo_Reset(void)
{
  uint32_t const now_ms = HAL_GetTick();

  s_demo_state.next_mouse_step_ms = now_ms + USB_MOUSE_STEP_PERIOD_MS;
  s_demo_state.next_windows_key_press_ms = now_ms + USB_WINDOWS_KEY_PERIOD_MS;
  s_demo_state.windows_key_release_ms = 0U;
  s_demo_state.mouse_steps_sent = 0U;
  s_demo_state.windows_key_down = false;
}

static void USB_InputDemo_Task(uint32_t now_ms)
{
  if (!tud_mounted() || tud_suspended() || !tud_hid_ready())
  {
    return;
  }

  if (s_demo_state.windows_key_down && (now_ms >= s_demo_state.windows_key_release_ms))
  {
    (void)tud_hid_keyboard_report(REPORT_ID_KEYBOARD, 0U, NULL);
    s_demo_state.windows_key_down = false;
    return;
  }

  if ((!s_demo_state.windows_key_down) && (now_ms >= s_demo_state.next_windows_key_press_ms))
  {
    (void)tud_hid_keyboard_report(REPORT_ID_KEYBOARD, KEYBOARD_MODIFIER_LEFTGUI, NULL);
    s_demo_state.windows_key_down = true;
    s_demo_state.windows_key_release_ms = now_ms + USB_WINDOWS_KEY_HOLD_MS;
    s_demo_state.next_windows_key_press_ms = now_ms + USB_WINDOWS_KEY_PERIOD_MS;
    return;
  }

  if ((s_demo_state.mouse_steps_sent < USB_MOUSE_TOTAL_STEPS) && (now_ms >= s_demo_state.next_mouse_step_ms))
  {
    (void)tud_hid_mouse_report(REPORT_ID_MOUSE, 0U, USB_MOUSE_STEP_X, 0, 0, 0);
    s_demo_state.mouse_steps_sent++;
    s_demo_state.next_mouse_step_ms = now_ms + USB_MOUSE_STEP_PERIOD_MS;
  }
}

void USB_Device_Task(void)
{
  tud_task();
  USB_InputDemo_Task(HAL_GetTick());
}

uint32_t tusb_time_millis_api(void)
{
  return HAL_GetTick();
}

void tud_mount_cb(void)
{
  USB_InputDemo_Reset();
}

void tud_umount_cb(void)
{
  s_demo_state.windows_key_down = false;
}

uint16_t tud_hid_get_report_cb(uint8_t instance, uint8_t report_id, hid_report_type_t report_type,
                               uint8_t *buffer, uint16_t reqlen)
{
  (void)instance;
  (void)report_id;
  (void)report_type;
  (void)buffer;
  (void)reqlen;

  return 0U;
}

void tud_hid_set_report_cb(uint8_t instance, uint8_t report_id, hid_report_type_t report_type,
                           uint8_t const *buffer, uint16_t bufsize)
{
  (void)instance;
  (void)report_id;
  (void)report_type;
  (void)buffer;
  (void)bufsize;
}
/* USER CODE END 1 */

