#pragma once

#include "device-libusb.h"
#include <deque>
#include <linux/usb/ch9.h>
#include <memory>
#include <mutex>
// #include "libusb.h"

// enum usb_raw_event_type {
//   USB_RAW_EVENT_INVALID = 0,
//   USB_RAW_EVENT_CONNECT = 1,
//   USB_RAW_EVENT_CONTROL = 2,
//   USB_RAW_EVENT_SUSPEND = 3,
//   USB_RAW_EVENT_RESUME = 4,
//   USB_RAW_EVENT_RESET = 5,
//   USB_RAW_EVENT_DISCONNECT = 6,
// };

enum usb_raw_event_type {
  USB_RAW_EVENT_INVALID = 0,
  USB_RAW_EVENT_CONNECT = 1,
  USB_RAW_EVENT_CONTROL = 2,
  USB_RAW_EVENT_SUSPEND = 3,
  USB_RAW_EVENT_RESUME = 4,
  USB_RAW_EVENT_RESET = 5,
  USB_RAW_EVENT_DISCONNECT = 6,
};

// #define MAX_TRANSFER_SIZE 4096
#define EP0_MAX_DATA 256

// struct usb_raw_control_event {
//   struct usb_raw_event inner;
//   struct usb_ctrlrequest ctrl;
// };

struct usb_raw_event {
  __u32 type;
  __u32 length;
  __u8 data[0];
};

struct usb_raw_ep_io {
  __u16 ep;
  __u16 flags;
  __u32 length;
  __u8 data[0];
};

struct usb_raw_transfer_io {
  struct usb_raw_ep_io inner;
  char data[EP0_MAX_DATA];
};

struct usb_raw_control_event {
  struct usb_raw_event inner;
  struct usb_ctrlrequest ctrl;
};

struct usb_raw_control_io {
  struct usb_raw_ep_io inner;
  char data[EP0_MAX_DATA];
};

// struct usb_raw_int_io {
//   struct usb_raw_ep_io inner;
//   char data[EP0_MAX_DATA];
// };

struct thread_info {
  int fd;
  uint16_t ep_num;
  struct usb_endpoint_descriptor endpoint;
  // std::string transfer_type;
  // std::string dir;
  std::deque<usb_raw_transfer_io> *data_queue;
  std::mutex *data_mutex;
  std::shared_ptr<LibUSBDevice> usb_device;
  uint16_t report_size;
  uint8_t report_endpoint;
};