#pragma once
#include <libusb-1.0/libusb.h>
#include <memory>
#include <vector>

#include "misc.h"

#define USB_REQUEST_TIMEOUT 1000

#define MAX_ATTEMPTS 5

class LibUSBDevice : public std::enable_shared_from_this<LibUSBDevice> {
public:
  static libusb_context *context;

  libusb_device **devs;
  libusb_device_handle *dev_handle;
  libusb_hotplug_callback_handle callback_handle;

  struct libusb_device_descriptor device_device_desc;
  struct libusb_config_descriptor **device_config_desc;

  pthread_t hotplug_monitor_thread;
  int m_vendor_id;
  int m_product_id;
  uint16_t m_report_size;
  uint8_t m_report_endpoint;
  uint16_t m_ep;

public:
  LibUSBDevice(int vendorId, int productId, uint16_t max_transfer_size = 64,
               uint8_t report_endpoint = 0x81, uint16_t ep_num = 0);
  virtual ~LibUSBDevice();

  static int hotplug_callback(struct libusb_context *ctx
                              __attribute__((unused)),
                              struct libusb_device *dev __attribute__((unused)),
                              libusb_hotplug_event envet
                              __attribute__((unused)),
                              void *user_data __attribute__((unused)));
  static void *hotplug_monitor(void *arg __attribute__((unused)));

  static void iso_transfer_callback(struct libusb_transfer *transfer);

  int get_vendor_id() const;
  int get_product_id() const;
  int get_descriptor(libusb_device *device);
  int connect_device();
  void reset_device();
  void set_configuration(int configuration);
  void claim_interface(int interface);
  void release_interface(int interface);
  void set_interface_alt_setting(int interface, int altsetting);
  int control_request(const usb_ctrlrequest *setup_packet, int *nbytes,
                      unsigned char **dataptr, unsigned int timeout);
  void ep0_loop(int fd, std::vector<std::shared_ptr<LibUSBDevice>> &trims);
  int send_data(uint8_t endpoint, uint8_t attributes, uint8_t *dataptr,
                int length, unsigned int timeout);
  int receive_data(uint8_t endpoint, uint8_t attributes, uint16_t maxPacketSize,
                   uint8_t **dataptr, int *length, unsigned int timeout);

  static void terminate_eps(int fd, int config, int interface, int altsetting);
  void process_eps(int fd, int config, int interface, int altsetting,
                   std::vector<std::shared_ptr<LibUSBDevice>> &trims);
  static void *trim_loop_read(void *arg);
  static void *ep_loop_read(void *arg);
  static void *ep_loop_write(void *arg);
  static void noop_signal_handler(int);
  static bool has_data_changed(struct usb_raw_transfer_io &io,
                               unsigned char *last_data, int &last_nbytes);
  static bool has_data_changed(unsigned char *new_data, int new_nbytes,
                               unsigned char *last_data, int &last_nbytes);
};