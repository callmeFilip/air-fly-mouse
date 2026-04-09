#include <string.h>

#include "main.h"
#include "tusb.h"
#include "usb_descriptors.h"

#define USB_VID 0xCAFE
#define USB_PID 0x4004
#define USB_BCD_DEVICE 0x0100

enum
{
  ITF_NUM_HID = 0,
  ITF_NUM_TOTAL
};

enum
{
  STRID_LANGID = 0,
  STRID_MANUFACTURER,
  STRID_PRODUCT,
  STRID_SERIAL,
  STRID_INTERFACE
};

#define CONFIG_TOTAL_LEN (TUD_CONFIG_DESC_LEN + TUD_HID_DESC_LEN)
#define EPNUM_HID 0x81

static tusb_desc_device_t const s_desc_device = {
    .bLength = sizeof(tusb_desc_device_t),
    .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = 0x0200,
    .bDeviceClass = 0x00,
    .bDeviceSubClass = 0x00,
    .bDeviceProtocol = 0x00,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor = USB_VID,
    .idProduct = USB_PID,
    .bcdDevice = USB_BCD_DEVICE,
    .iManufacturer = STRID_MANUFACTURER,
    .iProduct = STRID_PRODUCT,
    .iSerialNumber = STRID_SERIAL,
    .bNumConfigurations = 0x01};

static uint8_t const s_desc_hid_report[] = {
    TUD_HID_REPORT_DESC_KEYBOARD(HID_REPORT_ID(REPORT_ID_KEYBOARD)),
    TUD_HID_REPORT_DESC_MOUSE(HID_REPORT_ID(REPORT_ID_MOUSE))};

static uint8_t const s_desc_configuration[] = {
    TUD_CONFIG_DESCRIPTOR(1, ITF_NUM_TOTAL, 0, CONFIG_TOTAL_LEN, 0, 100),
    TUD_HID_DESCRIPTOR(ITF_NUM_HID, STRID_INTERFACE, HID_ITF_PROTOCOL_NONE,
                       sizeof(s_desc_hid_report), EPNUM_HID, CFG_TUD_HID_EP_BUFSIZE, 5)};

static char const *const s_string_desc_arr[] = {
    (const char[]){0x09, 0x04},
    "AirFlyMouse",
    "AirFlyMouse HID Bridge",
    NULL,
    "Keyboard + Mouse"};

static uint16_t s_desc_string[33];

static size_t USB_SerialStringFromUid(uint16_t *utf16, size_t max_chars)
{
  static char const hex_chars[] = "0123456789ABCDEF";
  uint32_t const uid_words[3] = {
      *(uint32_t const *)(uintptr_t)(UID_BASE),
      *(uint32_t const *)(uintptr_t)(UID_BASE + 4U),
      *(uint32_t const *)(uintptr_t)(UID_BASE + 8U)};
  size_t count = 0U;

  for (size_t word_index = 0; (word_index < 3U) && (count < max_chars); ++word_index)
  {
    for (int shift = 28; (shift >= 0) && (count < max_chars); shift -= 4)
    {
      utf16[count] = (uint16_t)hex_chars[(uid_words[word_index] >> shift) & 0x0FU];
      count++;
    }
  }

  return count;
}

uint8_t const *tud_descriptor_device_cb(void)
{
  return (uint8_t const *)&s_desc_device;
}

uint8_t const *tud_hid_descriptor_report_cb(uint8_t instance)
{
  (void)instance;
  return s_desc_hid_report;
}

uint8_t const *tud_descriptor_configuration_cb(uint8_t index)
{
  (void)index;
  return s_desc_configuration;
}

uint16_t const *tud_descriptor_string_cb(uint8_t index, uint16_t langid)
{
  size_t chr_count = 0U;

  (void)langid;

  if (index == STRID_LANGID)
  {
    memcpy(&s_desc_string[1], s_string_desc_arr[STRID_LANGID], 2U);
    chr_count = 1U;
  }
  else if (index == STRID_SERIAL)
  {
    chr_count = USB_SerialStringFromUid(&s_desc_string[1], 32U);
  }
  else
  {
    char const *ascii = NULL;

    if (index >= (sizeof(s_string_desc_arr) / sizeof(s_string_desc_arr[0])))
    {
      return NULL;
    }

    ascii = s_string_desc_arr[index];
    if (ascii == NULL)
    {
      return NULL;
    }

    chr_count = strlen(ascii);
    if (chr_count > 32U)
    {
      chr_count = 32U;
    }

    for (size_t i = 0U; i < chr_count; ++i)
    {
      s_desc_string[1U + i] = (uint16_t)ascii[i];
    }
  }

  s_desc_string[0] = (uint16_t)((TUSB_DESC_STRING << 8) | (2U * chr_count + 2U));
  return s_desc_string;
}
