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

/* USER CODE BEGIN Includes */
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#include "main.h"
#include "tusb.h"
#include "usb_descriptors.h"

/* USER CODE END Includes */

/* USER CODE BEGIN PV */
/* Private variables ---------------------------------------------------------*/

/* USER CODE END PV */

/* USER CODE BEGIN PFP */
/* Private function prototypes -----------------------------------------------*/

/* USER CODE END PFP */

/*
 * -- Insert your variables declaration here --
 */
/* USER CODE BEGIN 0 */
enum
{
  USB_DEVICE_RHPORT = 0U,
  USB_COMMAND_QUEUE_DEPTH = 8U,
  USB_COMMAND_TEXT_MAX_LENGTH = 96U
};

typedef enum
{
  USB_COMMAND_TYPE_NONE = 0,
  USB_COMMAND_TYPE_KEY,
  USB_COMMAND_TYPE_TEXT,
  USB_COMMAND_TYPE_MOUSE
} usb_command_type_t;

typedef struct
{
  uint8_t modifier;
  uint8_t keycode;
  bool release_pending;
} usb_key_command_t;

typedef struct
{
  char text[USB_COMMAND_TEXT_MAX_LENGTH];
  uint16_t length;
  uint16_t index;
  bool release_pending;
} usb_text_command_t;

typedef struct
{
  uint8_t buttons;
  int8_t x;
  int8_t y;
  int8_t vertical;
  int8_t horizontal;
} usb_mouse_command_t;

typedef struct
{
  usb_command_type_t type;
  union
  {
    usb_key_command_t key;
    usb_text_command_t text;
    usb_mouse_command_t mouse;
  } payload;
} usb_command_t;

static usb_command_t s_command_queue[USB_COMMAND_QUEUE_DEPTH];
static uint8_t s_command_head;
static uint8_t s_command_count;
static uint8_t const s_ascii_to_keycode[128][2] = {HID_ASCII_TO_KEYCODE};

static void USB_Device_PeripheralInit(void);
static void USB_Device_ProcessQueue(void);
static bool USB_Device_TextIsValid(char const *text, size_t *length);
static bool USB_Device_SendKeyboardReport(uint8_t modifier, uint8_t keycode);
static usb_command_t *USB_Device_QueueTail(void);
static void USB_Device_PopCommand(void);
static bool USB_Device_EnqueueKey(uint8_t modifier, uint8_t keycode);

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
  /* USER CODE BEGIN USB_DEVICE_Init_PreTreatment */
  USB_Device_PeripheralInit();

  /* USER CODE END USB_DEVICE_Init_PreTreatment */

  /* USER CODE BEGIN USB_DEVICE_Init_PostTreatment */
  {
    tud_configure_dwc2_t dwc2_config = CFG_TUD_CONFIGURE_DWC2_DEFAULT;
    tusb_rhport_init_t device_init = {0};

    dwc2_config.vbus_sensing = false;
    if (!tud_configure(USB_DEVICE_RHPORT, TUD_CFGID_DWC2, &dwc2_config))
    {
      Error_Handler();
    }

    device_init.role = TUSB_ROLE_DEVICE;
    device_init.speed = TUSB_SPEED_FULL;
    if (!tusb_init(USB_DEVICE_RHPORT, &device_init))
    {
      Error_Handler();
    }
  }

  /* USER CODE END USB_DEVICE_Init_PostTreatment */
}

void USB_Device_Task(void)
{
  tud_task();
  USB_Device_ProcessQueue();
}

bool USB_Device_TypeText(char const *text)
{
  usb_command_t *command = NULL;
  size_t text_length = 0U;

  if (!USB_Device_TextIsValid(text, &text_length) || (s_command_count >= USB_COMMAND_QUEUE_DEPTH))
  {
    return false;
  }

  command = USB_Device_QueueTail();
  memset(command, 0, sizeof(*command));
  command->type = USB_COMMAND_TYPE_TEXT;
  memcpy(command->payload.text.text, text, text_length);
  command->payload.text.length = (uint16_t)text_length;
  s_command_count++;
  return true;
}

bool USB_Device_SendMouseReport(uint8_t buttons, int8_t x, int8_t y, int8_t vertical, int8_t horizontal)
{
  usb_command_t *command = NULL;

  if (s_command_count >= USB_COMMAND_QUEUE_DEPTH)
  {
    return false;
  }

  command = USB_Device_QueueTail();
  memset(command, 0, sizeof(*command));
  command->type = USB_COMMAND_TYPE_MOUSE;
  command->payload.mouse.buttons = buttons;
  command->payload.mouse.x = x;
  command->payload.mouse.y = y;
  command->payload.mouse.vertical = vertical;
  command->payload.mouse.horizontal = horizontal;
  s_command_count++;
  return true;
}

bool USB_Device_SendKey(uint8_t keycode)
{
  return USB_Device_EnqueueKey(0U, keycode);
}

bool USB_Device_SendKeyWithModifier(uint8_t modifier, uint8_t keycode)
{
  return USB_Device_EnqueueKey(modifier, keycode);
}

bool USB_Device_KeyboardBusy(void)
{
  uint8_t index = s_command_head;

  for (uint8_t pending = 0U; pending < s_command_count; ++pending)
  {
    if ((s_command_queue[index].type == USB_COMMAND_TYPE_KEY) ||
        (s_command_queue[index].type == USB_COMMAND_TYPE_TEXT))
    {
      return true;
    }

    index++;
    if (index >= USB_COMMAND_QUEUE_DEPTH)
    {
      index = 0U;
    }
  }

  return false;
}

uint16_t tud_hid_get_report_cb(uint8_t instance,
                               uint8_t report_id,
                               hid_report_type_t report_type,
                               uint8_t *buffer,
                               uint16_t reqlen)
{
  (void)instance;
  (void)report_id;
  (void)report_type;
  (void)buffer;
  (void)reqlen;

  return 0U;
}

void tud_hid_set_report_cb(uint8_t instance,
                           uint8_t report_id,
                           hid_report_type_t report_type,
                           uint8_t const *buffer,
                           uint16_t bufsize)
{
  (void)instance;
  (void)report_id;
  (void)report_type;
  (void)buffer;
  (void)bufsize;
}

static void USB_Device_PeripheralInit(void)
{
  GPIO_InitTypeDef gpio_init = {0};
  RCC_PeriphCLKInitTypeDef periph_clk_init = {0};

  periph_clk_init.PeriphClockSelection = RCC_PERIPHCLK_USB;
  periph_clk_init.UsbClockSelection = RCC_USBCLKSOURCE_PLL;
  if (HAL_RCCEx_PeriphCLKConfig(&periph_clk_init) != HAL_OK)
  {
    Error_Handler();
  }

  HAL_PWREx_EnableUSBVoltageDetector();

  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_USB_OTG_FS_CLK_ENABLE();

  gpio_init.Pin = GPIO_PIN_11 | GPIO_PIN_12;
  gpio_init.Mode = GPIO_MODE_AF_PP;
  gpio_init.Pull = GPIO_NOPULL;
  gpio_init.Speed = GPIO_SPEED_FREQ_LOW;
  gpio_init.Alternate = GPIO_AF10_OTG1_FS;
  HAL_GPIO_Init(GPIOA, &gpio_init);

  HAL_NVIC_SetPriority(OTG_FS_IRQn, 0, 0);
  HAL_NVIC_EnableIRQ(OTG_FS_IRQn);
}

static void USB_Device_ProcessQueue(void)
{
  usb_command_t *command = NULL;
  uint8_t keycodes[6] = {0};
  uint8_t modifier = 0U;
  uint8_t keycode = HID_KEY_NONE;

  if ((s_command_count == 0U) || !tud_mounted())
  {
    return;
  }

  if (tud_suspended())
  {
    if (!tud_remote_wakeup())
    {
      return;
    }
  }

  if (!tud_hid_ready())
  {
    return;
  }

  command = &s_command_queue[s_command_head];
  switch (command->type)
  {
    case USB_COMMAND_TYPE_KEY:
      if (command->payload.key.release_pending)
      {
        if (USB_Device_SendKeyboardReport(0U, HID_KEY_NONE))
        {
          USB_Device_PopCommand();
        }
      }
      else if (USB_Device_SendKeyboardReport(command->payload.key.modifier, command->payload.key.keycode))
      {
        command->payload.key.release_pending = true;
      }
      break;

    case USB_COMMAND_TYPE_TEXT:
      if (command->payload.text.release_pending)
      {
        if (USB_Device_SendKeyboardReport(0U, HID_KEY_NONE))
        {
          command->payload.text.release_pending = false;
          command->payload.text.index++;
          if (command->payload.text.index >= command->payload.text.length)
          {
            USB_Device_PopCommand();
          }
        }
      }
      else
      {
        keycode = s_ascii_to_keycode[(uint8_t)command->payload.text.text[command->payload.text.index]][1];
        modifier = s_ascii_to_keycode[(uint8_t)command->payload.text.text[command->payload.text.index]][0] != 0U
                       ? KEYBOARD_MODIFIER_LEFTSHIFT
                       : 0U;
        keycodes[0] = keycode;
        if (tud_hid_keyboard_report(REPORT_ID_KEYBOARD, modifier, keycodes))
        {
          command->payload.text.release_pending = true;
        }
      }
      break;

    case USB_COMMAND_TYPE_MOUSE:
      if (tud_hid_mouse_report(REPORT_ID_MOUSE,
                               command->payload.mouse.buttons,
                               command->payload.mouse.x,
                               command->payload.mouse.y,
                               command->payload.mouse.vertical,
                               command->payload.mouse.horizontal))
      {
        USB_Device_PopCommand();
      }
      break;

    default:
      USB_Device_PopCommand();
      break;
  }
}

static bool USB_Device_TextIsValid(char const *text, size_t *length)
{
  size_t index = 0U;

  if ((text == NULL) || (text[0] == '\0') || (length == NULL))
  {
    return false;
  }

  while (text[index] != '\0')
  {
    uint8_t ascii = (uint8_t)text[index];

    if ((ascii >= 128U) ||
        (s_ascii_to_keycode[ascii][1] == HID_KEY_NONE) ||
        (index >= (USB_COMMAND_TEXT_MAX_LENGTH - 1U)))
    {
      return false;
    }

    index++;
  }

  *length = index;
  return true;
}

static bool USB_Device_SendKeyboardReport(uint8_t modifier, uint8_t keycode)
{
  uint8_t keycodes[6] = {0};

  if (keycode != HID_KEY_NONE)
  {
    keycodes[0] = keycode;
    return tud_hid_keyboard_report(REPORT_ID_KEYBOARD, modifier, keycodes);
  }

  return tud_hid_keyboard_report(REPORT_ID_KEYBOARD, modifier, NULL);
}

static usb_command_t *USB_Device_QueueTail(void)
{
  uint8_t index = (uint8_t)(s_command_head + s_command_count);

  if (index >= USB_COMMAND_QUEUE_DEPTH)
  {
    index = (uint8_t)(index - USB_COMMAND_QUEUE_DEPTH);
  }

  return &s_command_queue[index];
}

static void USB_Device_PopCommand(void)
{
  memset(&s_command_queue[s_command_head], 0, sizeof(s_command_queue[s_command_head]));
  s_command_head++;
  if (s_command_head >= USB_COMMAND_QUEUE_DEPTH)
  {
    s_command_head = 0U;
  }

  if (s_command_count > 0U)
  {
    s_command_count--;
  }
}

static bool USB_Device_EnqueueKey(uint8_t modifier, uint8_t keycode)
{
  usb_command_t *command = NULL;

  if (((modifier == 0U) && (keycode == HID_KEY_NONE)) || (s_command_count >= USB_COMMAND_QUEUE_DEPTH))
  {
    return false;
  }

  command = USB_Device_QueueTail();
  memset(command, 0, sizeof(*command));
  command->type = USB_COMMAND_TYPE_KEY;
  command->payload.key.modifier = modifier;
  command->payload.key.keycode = keycode;
  s_command_count++;
  return true;
}

/* USER CODE END 0 */

/**
  * @}
  */

/**
  * @}
  */
