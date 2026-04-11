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
  USB_DEMO_START_MENU_DELAY_MS = 500U,
  USB_DEMO_PRE_ENTER_DELAY_MS = 500U,
  USB_DEMO_APP_LAUNCH_DELAY_MS = 1000U,
  USB_DEMO_MOUSE_STEP_PERIOD_MS = 1000U,
  USB_DEMO_MOUSE_STEP_X = 100
};

typedef enum
{
  USB_KEYBOARD_TX_IDLE = 0,
  USB_KEYBOARD_TX_PRESS_PENDING,
  USB_KEYBOARD_TX_RELEASE_PENDING
} usb_keyboard_tx_state_t;

typedef enum
{
  USB_DEMO_STAGE_WAIT_BUTTON_PRESS = 0,
  USB_DEMO_STAGE_PRESS_WINDOWS_KEY,
  USB_DEMO_STAGE_WAIT_START_MENU,
  USB_DEMO_STAGE_TYPE_NOTEPAD,
  USB_DEMO_STAGE_WAIT_BEFORE_ENTER,
  USB_DEMO_STAGE_PRESS_ENTER,
  USB_DEMO_STAGE_WAIT_NOTEPAD,
  USB_DEMO_STAGE_TYPE_HELLO_WORLD,
  USB_DEMO_STAGE_MOVE_MOUSE
} usb_demo_stage_t;

typedef struct
{
  hid_keyboard_report_t report;
  usb_keyboard_tx_state_t state;
} usb_keyboard_tx_t;

typedef struct
{
  usb_demo_stage_t stage;
  uint32_t deadline_ms;
  uint32_t next_mouse_step_ms;
  uint8_t text_index;
} usb_demo_state_t;

static usb_keyboard_tx_t s_keyboard_tx;
static usb_demo_state_t s_demo_state;

static uint8_t const s_ascii_to_keycode[128][2] = {HID_ASCII_TO_KEYCODE};
static char const s_demo_launch_text[] = "notepad";
static char const s_demo_message_text[] = "hello world";

static void USB_Device_PeripheralInit(void);
static void USB_KeyboardTx_Reset(void);
static void USB_KeyboardTx_Task(void);
static bool USB_KeyboardTx_Ready(void);
static void USB_InputDemo_Reset(void);
static void USB_InputDemo_Task(uint32_t now_ms);
static bool USB_InputDemo_TypeText(char const *text);
static bool USB_InputDemo_SendAscii(char ch);
static bool USB_InputDemo_ButtonPressed(void);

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

  USB_KeyboardTx_Reset();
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

static void USB_KeyboardTx_Reset(void)
{
  s_keyboard_tx.report = (hid_keyboard_report_t){0};
  s_keyboard_tx.state = USB_KEYBOARD_TX_IDLE;
}

static bool USB_KeyboardTx_Ready(void)
{
  return tud_mounted() && !tud_suspended() && tud_hid_ready();
}

static void USB_InputDemo_Reset(void)
{
  s_demo_state.stage = USB_DEMO_STAGE_WAIT_BUTTON_PRESS;
  s_demo_state.deadline_ms = 0U;
  s_demo_state.next_mouse_step_ms = 0U;
  s_demo_state.text_index = 0U;
}

static bool USB_InputDemo_ButtonPressed(void)
{
  return (HAL_GPIO_ReadPin(USER_BTN_GPIO_Port, USER_BTN_Pin) == GPIO_PIN_SET);
}

static bool USB_InputDemo_SendAscii(char ch)
{
  uint8_t const ascii = (uint8_t)ch;
  uint8_t modifier = 0U;
  uint8_t keycode = HID_KEY_NONE;

  if (ascii >= 128U)
  {
    return false;
  }

  keycode = s_ascii_to_keycode[ascii][1];
  if (keycode == HID_KEY_NONE)
  {
    return false;
  }

  if (s_ascii_to_keycode[ascii][0] != 0U)
  {
    modifier = KEYBOARD_MODIFIER_LEFTSHIFT;
  }

  return USB_Device_SendKeyWithModifier(modifier, keycode);
}

static bool USB_InputDemo_TypeText(char const *text)
{
  char const next_char = text[s_demo_state.text_index];

  if (next_char == '\0')
  {
    return !USB_Device_KeyboardBusy();
  }

  if (USB_Device_KeyboardBusy())
  {
    return false;
  }

  if (USB_InputDemo_SendAscii(next_char))
  {
    s_demo_state.text_index++;
  }

  return false;
}

static void USB_InputDemo_Task(uint32_t now_ms)
{
  if (!tud_mounted() || tud_suspended())
  {
    return;
  }

  switch (s_demo_state.stage)
  {
    case USB_DEMO_STAGE_WAIT_BUTTON_PRESS:
      if (USB_InputDemo_ButtonPressed())
      {
        s_demo_state.stage = USB_DEMO_STAGE_PRESS_WINDOWS_KEY;
      }
      break;

    case USB_DEMO_STAGE_PRESS_WINDOWS_KEY:
      if (USB_Device_SendKeyWithModifier(KEYBOARD_MODIFIER_LEFTGUI, HID_KEY_NONE))
      {
        s_demo_state.stage = USB_DEMO_STAGE_WAIT_START_MENU;
        s_demo_state.deadline_ms = now_ms + USB_DEMO_START_MENU_DELAY_MS;
      }
      break;

    case USB_DEMO_STAGE_WAIT_START_MENU:
      if (now_ms >= s_demo_state.deadline_ms)
      {
        s_demo_state.stage = USB_DEMO_STAGE_TYPE_NOTEPAD;
        s_demo_state.text_index = 0U;
      }
      break;

    case USB_DEMO_STAGE_TYPE_NOTEPAD:
      if (USB_InputDemo_TypeText(s_demo_launch_text))
      {
        s_demo_state.stage = USB_DEMO_STAGE_WAIT_BEFORE_ENTER;
        s_demo_state.deadline_ms = now_ms + USB_DEMO_PRE_ENTER_DELAY_MS;
      }
      break;

    case USB_DEMO_STAGE_WAIT_BEFORE_ENTER:
      if (now_ms >= s_demo_state.deadline_ms)
      {
        s_demo_state.stage = USB_DEMO_STAGE_PRESS_ENTER;
      }
      break;

    case USB_DEMO_STAGE_PRESS_ENTER:
      if (USB_Device_SendKey(HID_KEY_ENTER))
      {
        s_demo_state.stage = USB_DEMO_STAGE_WAIT_NOTEPAD;
        s_demo_state.deadline_ms = now_ms + USB_DEMO_APP_LAUNCH_DELAY_MS;
      }
      break;

    case USB_DEMO_STAGE_WAIT_NOTEPAD:
      if (now_ms >= s_demo_state.deadline_ms)
      {
        s_demo_state.stage = USB_DEMO_STAGE_TYPE_HELLO_WORLD;
        s_demo_state.text_index = 0U;
      }
      break;

    case USB_DEMO_STAGE_TYPE_HELLO_WORLD:
      if (USB_InputDemo_TypeText(s_demo_message_text))
      {
        s_demo_state.stage = USB_DEMO_STAGE_MOVE_MOUSE;
        s_demo_state.next_mouse_step_ms = now_ms + USB_DEMO_MOUSE_STEP_PERIOD_MS;
      }
      break;

    case USB_DEMO_STAGE_MOVE_MOUSE:
      if ((now_ms >= s_demo_state.next_mouse_step_ms) && tud_hid_ready())
      {
        if (tud_hid_mouse_report(REPORT_ID_MOUSE, 0U, USB_DEMO_MOUSE_STEP_X, 0, 0, 0))
        {
          s_demo_state.next_mouse_step_ms = now_ms + USB_DEMO_MOUSE_STEP_PERIOD_MS;
        }
      }
      break;

    default:
      USB_InputDemo_Reset();
      break;
  }
}

static void USB_KeyboardTx_Task(void)
{
  if ((s_keyboard_tx.state == USB_KEYBOARD_TX_IDLE) || !USB_KeyboardTx_Ready())
  {
    return;
  }

  if (s_keyboard_tx.state == USB_KEYBOARD_TX_PRESS_PENDING)
  {
    if (tud_hid_keyboard_report(REPORT_ID_KEYBOARD,
                                s_keyboard_tx.report.modifier,
                                s_keyboard_tx.report.keycode))
    {
      s_keyboard_tx.state = USB_KEYBOARD_TX_RELEASE_PENDING;
    }
    return;
  }

  if (tud_hid_keyboard_report(REPORT_ID_KEYBOARD, 0U, NULL))
  {
    USB_KeyboardTx_Reset();
  }
}

void USB_Device_Task(void)
{
  tud_task();
  USB_KeyboardTx_Task();
  USB_InputDemo_Task(HAL_GetTick());
}

bool USB_Device_SendKey(uint8_t keycode)
{
  return USB_Device_SendKeyWithModifier(0U, keycode);
}

bool USB_Device_SendKeyWithModifier(uint8_t modifier, uint8_t keycode)
{
  if (((modifier == 0U) && (keycode == HID_KEY_NONE)) ||
      !tud_mounted() ||
      tud_suspended() ||
      USB_Device_KeyboardBusy())
  {
    return false;
  }

  s_keyboard_tx.report = (hid_keyboard_report_t){0};
  s_keyboard_tx.report.modifier = modifier;
  s_keyboard_tx.report.keycode[0] = keycode;
  s_keyboard_tx.state = USB_KEYBOARD_TX_PRESS_PENDING;

  USB_KeyboardTx_Task();
  return true;
}

bool USB_Device_KeyboardBusy(void)
{
  return (s_keyboard_tx.state != USB_KEYBOARD_TX_IDLE);
}

uint32_t tusb_time_millis_api(void)
{
  return HAL_GetTick();
}

void tud_mount_cb(void)
{
  USB_KeyboardTx_Reset();
  USB_InputDemo_Reset();
}

void tud_umount_cb(void)
{
  USB_KeyboardTx_Reset();
  USB_InputDemo_Reset();
}

void tud_hid_report_complete_cb(uint8_t instance, uint8_t const *report, uint16_t len)
{
  (void)instance;
  (void)report;
  (void)len;

  USB_KeyboardTx_Task();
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
