#include "device-libusb.h"
#include "controllers/LeaflabsMapleHandbreak.hpp"
#include "controllers/MantaGamepad.hpp"
#include "controllers/SideWinderGamePad.hpp"
#include "data-types.hpp"
// #include "host-raw-gadget.h"
#include "libusb.h"
#include <cstring>
#include <deque>

libusb_context *LibUSBDevice::context = NULL;

LibUSBDevice::LibUSBDevice(int vendorId, int productId, uint16_t report_size,
                           uint8_t report_endpoint, uint16_t ep_num)
    : devs(NULL), dev_handle(NULL), callback_handle(-1),
      hotplug_monitor_thread(0), m_vendor_id(vendorId), m_product_id(productId),
      m_report_size(report_size), m_report_endpoint(report_endpoint),
      m_ep(ep_num) {}

LibUSBDevice::~LibUSBDevice() {

  delete[] device_config_desc;

  if (context && callback_handle != -1) {
    libusb_hotplug_deregister_callback(context, callback_handle);
  }

  if (dev_handle) {
    libusb_close(dev_handle);
    dev_handle = NULL;
  }
  if (context) {
    libusb_exit(context);
    context = NULL;
  }

  if (hotplug_monitor_thread && pthread_join(hotplug_monitor_thread, NULL)) {
    fprintf(stderr, "Error join hotplug_monitor_thread\n");
  }
}

int LibUSBDevice::get_vendor_id() const { return m_vendor_id; }
int LibUSBDevice::get_product_id() const { return m_product_id; };

int LibUSBDevice::hotplug_callback(struct libusb_context *ctx
                                   __attribute__((unused)),
                                   struct libusb_device *dev
                                   __attribute__((unused)),
                                   libusb_hotplug_event envet
                                   __attribute__((unused)),
                                   void *user_data __attribute__((unused))) {
  printf("Hotplug event: device disconnected, stopping proxy...\n");
  kill(0, SIGINT);
  return 0;
}

void *LibUSBDevice::hotplug_monitor(void *arg __attribute__((unused))) {
  printf("Start hotplug_monitor thread, thread id(%d)\n", gettid());
  while (true) {
    usleep(100 * 1000);
    libusb_handle_events_completed(NULL, NULL);
  }
}

int LibUSBDevice::get_descriptor(libusb_device *device) {
  int result;
  result = libusb_get_device_descriptor(device, &device_device_desc);
  if (result != LIBUSB_SUCCESS) {
    if (verbose_level) {
      fprintf(stderr, "Error retrieving device descriptor: %s\n",
              libusb_strerror((libusb_error)result));
    }
    return result;
  }
  if (verbose_level) {
    printf("vendor=%x\n", device_device_desc.idVendor);
    printf("product=%x\n", device_device_desc.idProduct);
    printf("serial=%x\n", device_device_desc.iSerialNumber);
  }

  device_config_desc = new struct libusb_config_descriptor
      *[device_device_desc.bNumConfigurations];
  for (uint8_t i = 0; i < device_device_desc.bNumConfigurations; i++) {
    result = libusb_get_config_descriptor(device, i, &device_config_desc[i]);
    if (result != LIBUSB_SUCCESS) {
      if (verbose_level) {
        fprintf(stderr, "Error retrieving configuration(%d) descriptor: %s\n",
                i, libusb_strerror((libusb_error)result));
      }
      return result;
    }

    if (verbose_level) {
      libusb_config_descriptor *config_desc = device_config_desc[i];
      for (int j = 0; j < config_desc->bNumInterfaces; j++) {
        const libusb_interface interface = config_desc->interface[j];
        for (int k = 0; k < interface.num_altsetting; k++) {
          const libusb_interface_descriptor altsetting =
              interface.altsetting[k];
          for (int l = 0; l < altsetting.bNumEndpoints; l++) {
            const libusb_endpoint_descriptor endpoint = altsetting.endpoint[k];
            printf("conf=%d int=%d alt=%d addr=%x\n", j, k, l,
                   endpoint.bEndpointAddress);
          }
        }
      }
    }
  }

  return LIBUSB_SUCCESS;
}

int LibUSBDevice::connect_device() {
  int result;
  result = libusb_init(&context);
  if (result < 0) {
    fprintf(stderr, "Init error: %s\n", libusb_strerror((libusb_error)result));
    return 1;
  }
  libusb_set_option(context, LIBUSB_OPTION_LOG_LEVEL, LIBUSB_LOG_LEVEL_INFO);

  libusb_device **list = NULL;
  libusb_device *found = NULL;

  auto cnt = libusb_get_device_list(context, &list);
  if (cnt < 0) {
    if (verbose_level) {
      fprintf(stderr, "Error retrieving device list: %s\n",
              libusb_strerror((libusb_error)cnt));
    }
    return (int)cnt;
  }

  while (found == NULL) {
    cnt = libusb_get_device_list(context, &devs);
    if (cnt < 0) {
      fprintf(stderr, "Get Device Error: %s\n",
              libusb_strerror((libusb_error)cnt));
      return 1;
    }
    if (verbose_level)
      printf("%ld Devices in list\n", cnt);

    for (int i = 0; i < cnt; i++) {
      libusb_device *dvc = devs[i];
      result = get_descriptor(dvc);
      if (result != LIBUSB_SUCCESS)
        continue;

      if (device_device_desc.bDeviceClass == LIBUSB_CLASS_HUB)
        continue;

      if (m_vendor_id == -1 && m_product_id == -1) {
        found = dvc;
        break;
      } else if ((m_vendor_id == device_device_desc.idVendor ||
                  m_vendor_id == LIBUSB_HOTPLUG_MATCH_ANY) &&
                 (m_product_id == device_device_desc.idProduct ||
                  m_product_id == LIBUSB_HOTPLUG_MATCH_ANY)) {
        found = dvc;
        break;
      }
    }

    if (verbose_level && m_vendor_id != -1 && m_product_id != -1)
      printf("Target device not found\n");
    libusb_free_device_list(devs, 1);
    sleep(1);
  }

  result = libusb_open(found, &dev_handle);
  if (result != LIBUSB_SUCCESS) {
    if (verbose_level) {
      fprintf(stderr, "Error opening device handle: %s\n",
              libusb_strerror((libusb_error)result));
    }
    dev_handle = NULL;
    libusb_free_device_list(list, 1);
    return result;
  }

  result = libusb_set_auto_detach_kernel_driver(dev_handle, 0);
  if (result != LIBUSB_SUCCESS) {
    fprintf(stderr, "libusb_set_auto_detach_kernel_driver() failed: %s\n",
            libusb_strerror((libusb_error)result));
    return result;
  }

  int config = 0;
  result = libusb_get_configuration(dev_handle, &config);
  if (result != LIBUSB_SUCCESS) {
    fprintf(stderr, "libusb_get_configuration() failed: %s\n",
            libusb_strerror((libusb_error)result));
    return result;
  }

  for (int i = 0; i < device_device_desc.bNumConfigurations; i++) {
    if (device_config_desc[i]->bConfigurationValue != config)
      continue;
    for (int j = 0; j < device_config_desc[i]->bNumInterfaces; j++)
      libusb_detach_kernel_driver(dev_handle, j);
  }

  if (reset_device_before_proxy) {
    result = libusb_reset_device(dev_handle);
    if (result != LIBUSB_SUCCESS) {
      fprintf(stderr, "libusb_reset_device() failed: %s\n",
              libusb_strerror((libusb_error)result));
      return result;
    }
    usleep(1000);
  }

  // check that device is responsive
  unsigned char unused[4];
  result =
      libusb_get_string_descriptor(dev_handle, 0, 0, unused, sizeof(unused));
  if (result < 0) {
    fprintf(stderr, "Device unresponsive: %s\n",
            libusb_strerror((libusb_error)result));
    return result;
  }

  if (callback_handle == -1) {
    result = libusb_hotplug_register_callback(
        context, (libusb_hotplug_event)(LIBUSB_HOTPLUG_EVENT_DEVICE_LEFT),
        (libusb_hotplug_flag)0, m_vendor_id, m_product_id,
        LIBUSB_HOTPLUG_MATCH_ANY, hotplug_callback, NULL, &callback_handle);

    if (result != LIBUSB_SUCCESS) {
      fprintf(stderr, "Error registering callback\n");
      libusb_exit(context);
      return result;
    }
    pthread_create(&hotplug_monitor_thread, 0, LibUSBDevice::hotplug_monitor,
                   nullptr);
  }

  return 0;
}

void LibUSBDevice::reset_device() {
  int result = libusb_reset_device(dev_handle);
  if (result != LIBUSB_SUCCESS) {
    fprintf(stderr, "Error resetting device: %s\n",
            libusb_strerror((libusb_error)result));
  }
}

void LibUSBDevice::set_configuration(int configuration) {
  int result = libusb_set_configuration(dev_handle, configuration);
  if (result != LIBUSB_SUCCESS) {
    fprintf(stderr, "Error setting configuration(%d): %s\n", configuration,
            libusb_strerror((libusb_error)result));
  }
}

void LibUSBDevice::claim_interface(int interface) {
  int result = libusb_claim_interface(dev_handle, interface);
  if (result != LIBUSB_SUCCESS) {
    fprintf(stderr, "Error claiming interface(%d): %s\n", interface,
            libusb_strerror((libusb_error)result));
  }
}

void LibUSBDevice::release_interface(int interface) {
  int result = libusb_release_interface(dev_handle, interface);
  if (result != LIBUSB_SUCCESS && result != LIBUSB_ERROR_NOT_FOUND) {
    fprintf(stderr, "Error releasing interface(%d): %s\n", interface,
            libusb_strerror((libusb_error)result));
  }
}

void LibUSBDevice::set_interface_alt_setting(int interface, int altsetting) {
  int result =
      libusb_set_interface_alt_setting(dev_handle, interface, altsetting);
  if (result != LIBUSB_SUCCESS) {
    fprintf(stderr, "Error setting interface altsetting(%d, %d): %s\n",
            interface, altsetting, libusb_strerror((libusb_error)result));
  }
}

int LibUSBDevice::control_request(const usb_ctrlrequest *setup_packet,
                                  int *nbytes, unsigned char **dataptr,
                                  unsigned int timeout) {
  int result = libusb_control_transfer(
      dev_handle, setup_packet->bRequestType, setup_packet->bRequest,
      setup_packet->wValue, setup_packet->wIndex, *dataptr,
      setup_packet->wLength, timeout);

  if (result < 0) {
    if (verbose_level) {
      fprintf(stderr, "Error sending setup packet: %s\n",
              libusb_strerror((libusb_error)result));
    }
    if (result == LIBUSB_ERROR_PIPE)
      return -1;
    return result;
  } else {
    if (verbose_level)
      printf("Control transfer succeed\n");
  }

  *nbytes = result;
  return 0;
}

int LibUSBDevice::send_data(uint8_t endpoint, uint8_t attributes,
                            uint8_t *dataptr, int length,
                            unsigned int timeout) {
  int transferred;
  int attempt = 0;
  int result = LIBUSB_SUCCESS;

  bool incomplete_transfer = false;

  switch (attributes & USB_ENDPOINT_XFERTYPE_MASK) {
  case USB_ENDPOINT_XFER_CONTROL:
    fprintf(stderr, "Can't send on a control endpoint.\n");
    break;
  case USB_ENDPOINT_XFER_ISOC:
    if (verbose_level)
      fprintf(stderr, "Isochronous(write) endpoint EP%02x unhandled.\n",
              endpoint);
    break;
  case USB_ENDPOINT_XFER_BULK:
    do {
      result = libusb_bulk_transfer(dev_handle, endpoint, dataptr, length,
                                    &transferred, timeout);
      // TODO retry transfer if incomplete
      if (transferred != length) {
        fprintf(stderr,
                "Incomplete Bulk transfer on EP%02x for attempt %d. "
                "length(%d), transferred(%d)\n",
                endpoint, attempt, length, transferred);
        incomplete_transfer = true;
      }
      if (result == LIBUSB_SUCCESS) {
        if (incomplete_transfer)
          printf("Resent Bulk transfer on EP%02x for attempt %d. length(%d), "
                 "transferred(%d)\n",
                 endpoint, attempt, length, transferred);
        if (verbose_level > 2)
          printf("Sent %d bytes (Bulk) to EP%02x\n", transferred, endpoint);
      }
      if ((result == LIBUSB_ERROR_PIPE || result == LIBUSB_ERROR_TIMEOUT))
        libusb_clear_halt(dev_handle, endpoint);

      attempt++;
    } while ((result == LIBUSB_ERROR_PIPE || result == LIBUSB_ERROR_TIMEOUT ||
              transferred != length) &&
             attempt < MAX_ATTEMPTS);
    break;
  case USB_ENDPOINT_XFER_INT:
    result = libusb_interrupt_transfer(dev_handle, endpoint, dataptr, length,
                                       &transferred, timeout);

    if (transferred != length)
      fprintf(stderr, "Incomplete Interrupt transfer on EP%02x\n", endpoint);
    if (result == LIBUSB_SUCCESS && verbose_level > 2)
      printf("Sent %d bytes (Int) to libusb EP%02x\n", transferred, endpoint);
    break;
  }
  if (result != LIBUSB_SUCCESS) {
    fprintf(stderr, "Transfer error sending on EP%02x: %s (%d)\n", endpoint,
            libusb_strerror((libusb_error)result), result);
  }
  return result;
}

void LibUSBDevice::iso_transfer_callback(struct libusb_transfer *transfer) {
  int *iso_completed = (int *)transfer->user_data;
  *iso_completed = 1;
}

int LibUSBDevice::receive_data(uint8_t endpoint, uint8_t attributes,
                               uint16_t maxPacketSize, uint8_t **dataptr,
                               int *length, unsigned int timeout) {
  int result = LIBUSB_SUCCESS;
  struct libusb_transfer *transfer;
  int iso_completed, iso_packets;

  int attempt = 0;
  switch (attributes & USB_ENDPOINT_XFERTYPE_MASK) {
  case USB_ENDPOINT_XFER_CONTROL:
    fprintf(stderr, "Can't read on a control endpoint.\n");
    break;
  case USB_ENDPOINT_XFER_ISOC:
    *dataptr = new uint8_t[maxPacketSize];
    // We could retrieve multiple packets at a time, but then we
    // would need to split the received data submit each packet
    // separately via Raw Gadget. So retrieve only one packet for
    // simplicity.
    iso_packets = 1;
    transfer = libusb_alloc_transfer(iso_packets);
    if (!transfer) {
      fprintf(stderr, "Failed to allocate libusb_transfer.\n");
      result = LIBUSB_ERROR_OTHER;
    }
    iso_completed = 0;
    libusb_fill_iso_transfer(
        transfer, dev_handle, endpoint, *dataptr, maxPacketSize, iso_packets,
        &LibUSBDevice::iso_transfer_callback, &iso_completed, timeout);
    libusb_set_iso_packet_lengths(transfer,
                                  (uint32_t)(maxPacketSize / iso_packets));
    result = libusb_submit_transfer(transfer);
    if (result != LIBUSB_SUCCESS) {
      libusb_free_transfer(transfer);
      break;
    }
    while (!iso_completed)
      libusb_handle_events_completed(NULL, &iso_completed);
    *length = 0;
    for (int i = 0; i < iso_packets; i++)
      *length += transfer->iso_packet_desc[i].actual_length;
    if (result == LIBUSB_SUCCESS && verbose_level > 2)
      printf("Received iso data(%d) bytes\n", *length);
    libusb_free_transfer(transfer);
    break;
  case USB_ENDPOINT_XFER_BULK:
    *dataptr = new uint8_t[maxPacketSize * 8];
    do {
      result = libusb_bulk_transfer(dev_handle, endpoint, *dataptr,
                                    maxPacketSize, length, timeout);
      if (result == LIBUSB_SUCCESS && verbose_level > 2)
        printf("Received bulk data(%d) bytes\n", *length);
      if ((result == LIBUSB_ERROR_PIPE || result == LIBUSB_ERROR_TIMEOUT))
        libusb_clear_halt(dev_handle, endpoint);

      attempt++;
    } while ((result == LIBUSB_ERROR_PIPE || result == LIBUSB_ERROR_TIMEOUT) &&
             attempt < MAX_ATTEMPTS);
    break;
  case USB_ENDPOINT_XFER_INT:
    *dataptr = new uint8_t[maxPacketSize];
    result = libusb_interrupt_transfer(dev_handle, endpoint, *dataptr,
                                       maxPacketSize, length, timeout);
    if (result == LIBUSB_SUCCESS && verbose_level > 2)
      printf("Received int data(%d) bytes\n", *length);
    break;
  }

  if ((result != LIBUSB_SUCCESS) && (result != LIBUSB_ERROR_TIMEOUT)) {
    fprintf(stderr, "Transfer error receiving on EP%02x: %s (%d)\n", endpoint,
            libusb_strerror((libusb_error)result), result);
  }

  return result;
}
#if 0
void LibUSBDevice::ep0_loop(int fd,
                            std::vector<std::shared_ptr<LibUSBDevice>> &trims) {
  bool set_configuration_done_once = false;

  printf("Start for EP0, thread id(%d)\n", gettid());

  if (verbose_level)
    print_eps_info(fd);

  while (!please_stop_ep0) {
    struct usb_raw_control_event event;
    event.inner.type = 0;
    event.inner.length = sizeof(event.ctrl);

    usb_raw_event_fetch(fd, (struct usb_raw_event *)&event);
    log_event((struct usb_raw_event *)&event);

    if (event.inner.length == 4294967295) {
      printf("End for EP0, thread id(%d)\n", gettid());
      return;
    }

    // Normally, we would only need to check for USB_RAW_EVENT_RESET to handle a
    // reset event. However, dwc2 is buggy and it reports a disconnect event
    // instead of a reset.
    if (event.inner.type == USB_RAW_EVENT_RESET ||
        event.inner.type == USB_RAW_EVENT_DISCONNECT) {
      printf("Resetting device\n");
      // Normally, we would need to stop endpoint threads first and only then
      // reset the device. However, libusb does not allow interrupting queued
      // requests submitted via sync I/O. Thus, we reset the proxied device to
      // force libusb to interrupt the requests and allow the endpoint threads
      // to exit on please_stop_eps checks.
      if (set_configuration_done_once)
        please_stop_eps = true;
      reset_device();
      if (set_configuration_done_once) {
        struct raw_gadget_config *config =
            &host_device_desc.configs[host_device_desc.current_config];
        printf("Stopping endpoint threads\n");
        for (int i = 0; i < config->config.bNumInterfaces; i++) {
          struct raw_gadget_interface *iface = &config->interfaces[i];
          int interface_num = iface->altsettings[iface->current_altsetting]
                                  .interface.bInterfaceNumber;
          terminate_eps(fd, host_device_desc.current_config, i,
                        iface->current_altsetting);
          release_interface(interface_num);
          iface->current_altsetting = 0;
        }
        printf("Endpoint threads stopped\n");
        host_device_desc.current_config = 0;
        set_configuration_done_once = false;
      }
      continue;
    }

    if (event.inner.type != USB_RAW_EVENT_CONTROL)
      continue;

    struct usb_raw_transfer_io io;
    io.inner.ep = 0;
    io.inner.flags = 0;
    io.inner.length = event.ctrl.wLength;

    int nbytes = 0;
    int result = 0;
    unsigned char *control_data = new unsigned char[event.ctrl.wLength];

    int rv = -1;
    if (event.ctrl.bRequestType & USB_DIR_IN) {
      printf("request: bRequestType: 0x%x, bRequest: 0x%x, wValue: 0x%x, "
             "wLength: %d \n",
             event.ctrl.bRequestType, event.ctrl.bRequest, event.ctrl.wValue,
             event.ctrl.wLength);
      result = control_request(&event.ctrl, &nbytes, &control_data,
                               USB_REQUEST_TIMEOUT);
      if (result == 0) {
        memcpy(&io.data[0], control_data, (size_t)nbytes);
        io.inner.length = (uint16_t)nbytes;

        printf("response: bRequestType: 0x%x, bRequest: 0x%x, wValue: 0x%x, "
               "wLength: %d, io.inner.length: %d \n",
               event.ctrl.bRequestType, event.ctrl.bRequest, event.ctrl.wValue,
               event.ctrl.wLength, io.inner.length);
        hex_dump(control_data, event.ctrl.wLength);

        // Some UDCs require bMaxPacketSize0 to be at least 64.
        // Ideally, the information about UDC limitations needs to be
        // exposed by Raw Gadget, but this is not implemented at the moment;
        // see https://github.com/xairy/raw-gadget/issues/41.
        if (bmaxpacketsize0_must_greater_than_64 &&
            (event.ctrl.bRequestType & USB_TYPE_MASK) == USB_TYPE_STANDARD &&
            event.ctrl.bRequest == USB_REQ_GET_DESCRIPTOR &&
            (event.ctrl.wValue >> 8) == USB_DT_DEVICE) {
          struct usb_device_descriptor *dev =
              (struct usb_device_descriptor *)&io.data;
          if (dev->bMaxPacketSize0 < 64) {
            printf("----> ep0: patch bMaxPacketSize0 (before: %d)\n",
                   dev->bMaxPacketSize0);
            dev->bMaxPacketSize0 = 64;
          }
        }

#if 1
        if ((event.ctrl.bRequestType & USB_TYPE_MASK) == USB_TYPE_STANDARD &&
            (event.ctrl.bRequestType & USB_RECIP_MASK) == USB_RECIP_INTERFACE &&
            event.ctrl.bRequest == USB_REQ_GET_DESCRIPTOR) {

          printf("----> ep0: inject new report\n");

          // // inject new report
          static constexpr uint8_t report_desc[] = {
              // clang-format off
              0x05,0x01,       // Usage Page (Generic Desktop)
              0x09,0x05,       // Usage (Gamepad)
              0xA1,0x01,       // Collection (Application)
              0x09,0x01,       //   Usage (Pointer)
              0xA1,0x00,       //   Collection (Physical)
              0x09,0x30,       //     Usage (X)
              0x09,0x31,       //     Usage (Y)
              0x15,0x00,       //     Logical Minimum (0)
              0x25,0xFF,       //     Logical Maximum (127)
              0x35,0x00,       //     Physical Minimum (0)
              0x45,0xFF,       //     Physical Maximum (127)
              0x66,0x00, 0x00, //     Unit (None)
              0x95,0x02,       //     Report Count (2)
              0x75,0x08,       //     Report Size (8)
              0x81,0x02,       //     Input (Data,Var,Abs)
              0xC0,            //   End Collection
              0x05,0x09,       // Usage Page (Button)
              0x19,0x01,       // Usage Minimum (1)
              0x29,0x0C,       // Usage Maximum (10)
              0x15,0x00,       // Logical Minimum (0)
              0x25,0x01,       // Logical Maximum (1)
              0x35,0x00,       // Physical Minimum (0)
              0x45,0x01,       // Physical Maximum (1)
              0x95,0x0C,       // Report Count (10)
              0x75,0x01,       // Report Size (1)
              0x81,0x02,       // Input (Data,Var,Abs)
              0x95,0x04,       // Padding (6)
              0x81,0x01,       // Input (Constant)
              0xC0,            // End Application Collection
              // clang-format on
          };
          nbytes = sizeof(report_desc);
          memcpy(&io.data[0], report_desc, (size_t)nbytes);
          io.inner.length = (uint16_t)nbytes;
          event.ctrl.wLength = (uint16_t)nbytes;

          printf("injection: bRequestType: 0x%x, bRequest: 0x%x, wValue: 0x%x, "
                 "wLength: %d \n",
                 event.ctrl.bRequestType, event.ctrl.bRequest,
                 event.ctrl.wValue, event.ctrl.wLength);
          hex_dump((unsigned char *)io.data, nbytes);
        }
#endif

        rv = usb_raw_ep0_write(fd, (struct usb_raw_ep_io *)&io);
        if (rv < 0)
          printf("ep0: ack failed: %d\n", rv);
        else
          printf("ep0: transferred %d bytes (in)\n", rv);
      } else {
        usb_raw_ep0_stall(fd);
        continue;
      }
    } else {
      if ((event.ctrl.bRequestType & USB_TYPE_MASK) == USB_TYPE_STANDARD &&
          event.ctrl.bRequest == USB_REQ_SET_CONFIGURATION) {
        int desired_config = -1;
        for (int i = 0; i < host_device_desc.device.bNumConfigurations; i++) {
          if (host_device_desc.configs[i].config.bConfigurationValue ==
              event.ctrl.wValue) {
            desired_config = i;
            break;
          }
        }
        if (desired_config < 0) {
          printf(
              "[Warning] Skip changing configuration, wValue(%d) is invalid\n",
              event.ctrl.wValue);
          continue;
        }

        struct raw_gadget_config *config =
            &host_device_desc.configs[desired_config];

        if (set_configuration_done_once) { // Need to stop all threads for eps
                                           // and cleanup
          printf("Changing configuration\n");
          for (int i = 0; i < config->config.bNumInterfaces; i++) {
            struct raw_gadget_interface *iface = &config->interfaces[i];
            int interface_num = iface->altsettings[iface->current_altsetting]
                                    .interface.bInterfaceNumber;
            terminate_eps(fd, host_device_desc.current_config, i,
                          iface->current_altsetting);
            release_interface(interface_num);
          }
        }

        usb_raw_configure(fd);
        set_configuration(config->config.bConfigurationValue);
        host_device_desc.current_config = desired_config;

        for (int i = 0; i < config->config.bNumInterfaces; i++) {
          struct raw_gadget_interface *iface = &config->interfaces[i];
          iface->current_altsetting = 0;
          int interface_num = iface->altsettings[0].interface.bInterfaceNumber;
          claim_interface(interface_num);
          process_eps(fd, desired_config, i, 0, trims);
          usleep(10000); // Give threads time to spawn.
        }

        set_configuration_done_once = true;

        // Ack request after spawning endpoint threads.
        rv = usb_raw_ep0_read(fd, (struct usb_raw_ep_io *)&io);
        if (rv < 0)
          printf("ep0: ack failed: %d\n", rv);
        else
          printf("ep0: request acked\n");
      } else if ((event.ctrl.bRequestType & USB_TYPE_MASK) ==
                     USB_TYPE_STANDARD &&
                 event.ctrl.bRequest == USB_REQ_SET_INTERFACE) {
        struct raw_gadget_config *config =
            &host_device_desc.configs[host_device_desc.current_config];

        int desired_interface = -1;
        for (int i = 0; i < config->config.bNumInterfaces; i++) {
          if (config->interfaces[i].altsettings[0].interface.bInterfaceNumber ==
              event.ctrl.wIndex) {
            desired_interface = i;
            break;
          }
        }
        if (desired_interface < 0) {
          printf("[Warning] Skip changing interface, wIndex(%d) is invalid\n",
                 event.ctrl.wIndex);
          continue;
        }

        struct raw_gadget_interface *iface =
            &config->interfaces[desired_interface];

        int desired_altsetting = -1;
        for (int i = 0; i < iface->num_altsettings; i++) {
          if (iface->altsettings[i].interface.bAlternateSetting ==
              event.ctrl.wValue) {
            desired_altsetting = i;
            break;
          }
        }
        if (desired_altsetting < 0) {
          printf("[Warning] Skip changing alt_setting, wValue(%d) is invalid\n",
                 event.ctrl.wValue);
          continue;
        }

        struct raw_gadget_altsetting *alt =
            &iface->altsettings[desired_altsetting];

        if (desired_altsetting == iface->current_altsetting) {
          printf("Interface/altsetting already set\n");
          // But lets propagate the request to the device.
          set_interface_alt_setting(alt->interface.bInterfaceNumber,
                                    alt->interface.bAlternateSetting);
        } else {
          printf("Changing interface/altsetting\n");
          terminate_eps(fd, host_device_desc.current_config, desired_interface,
                        iface->current_altsetting);
          set_interface_alt_setting(alt->interface.bInterfaceNumber,
                                    alt->interface.bAlternateSetting);
          process_eps(fd, host_device_desc.current_config, desired_interface,
                      desired_altsetting, trims);
          iface->current_altsetting = desired_altsetting;
          usleep(10000); // Give threads time to spawn.
        }

        // Ack request after spawning endpoint threads.
        rv = usb_raw_ep0_read(fd, (struct usb_raw_ep_io *)&io);
        if (rv < 0)
          printf("ep0: ack failed: %d\n", rv);
        else
          printf("ep0: request acked\n");
      } else {

        if (event.ctrl.wLength == 0) {
          // For 0-length request, we can ack or stall the request via
          // Raw Gadget, depending on what the proxied device does.

          result = control_request(&event.ctrl, &nbytes, &control_data,
                                   USB_REQUEST_TIMEOUT);
          if (result == 0) {
            // Ack the request.
            rv = usb_raw_ep0_read(fd, (struct usb_raw_ep_io *)&io);
            if (rv < 0)
              printf("ep0: ack failed: %d\n", rv);
            else
              printf("ep0: request acked\n");
          } else {
            // Stall the request.
            usb_raw_ep0_stall(fd);
            continue;
          }
        } else {
          // For non-0-length requests, we cannot retrieve the request data
          // without acking the request due to the Gadget subsystem limitations.
          // Thus, we cannot stall such request for the host even if the proxied
          // device stalls. This is not ideal but seems to work fine in
          // practice.

          // Retrieve data for sending request to proxied device
          // (and ack the request).
          rv = usb_raw_ep0_read(fd, (struct usb_raw_ep_io *)&io);
          if (rv < 0) {
            printf("ep0: ack failed: %d\n", rv);
            continue;
          }

          memcpy(control_data, io.data, event.ctrl.wLength);

          result = control_request(&event.ctrl, &nbytes, &control_data,
                                   USB_REQUEST_TIMEOUT);
          if (result == 0) {
            printf("ep0: transferred %d bytes (out)\n", rv);
          }
        }
      }
    }

    delete[] control_data;
  }

  struct raw_gadget_config *config =
      &host_device_desc.configs[host_device_desc.current_config];

  for (int i = 0; i < config->config.bNumInterfaces; i++) {
    struct raw_gadget_interface *iface = &config->interfaces[i];
    int interface_num = iface->altsettings[iface->current_altsetting]
                            .interface.bInterfaceNumber;
    terminate_eps(fd, host_device_desc.current_config, i,
                  iface->current_altsetting);
    release_interface(interface_num);
  }

  printf("End for EP0, thread id(%d)\n", gettid());
}

void LibUSBDevice::terminate_eps(int fd, int config, int interface,
                                 int altsetting) {
  struct raw_gadget_altsetting *alt = &host_device_desc.configs[config]
                                           .interfaces[interface]
                                           .altsettings[altsetting];

  please_stop_eps = true;

  for (int i = 0; i < alt->interface.bNumEndpoints; i++) {
    struct raw_gadget_endpoint *ep = &alt->endpoints[i];

    // Endpoint threads might be blocked either on a Raw Gadget
    // ioctl or on a libusb transfer handling. To interrupt the
    // former, we send the SIGUSR1 signal to the threads. The
    // threads have a no-op handler set for this signal, so the
    // ioctl gets interrupted with no other side-effects.
    // The libusb transfer handling does get interrupted directly
    // and instead times out.
    pthread_kill(ep->thread_read, SIGUSR1);
    pthread_kill(ep->thread_write, SIGUSR1);

    if (ep->thread_read && pthread_join(ep->thread_read, NULL)) {
      fprintf(stderr, "Error join thread_read\n");
    }
    if (ep->thread_write && pthread_join(ep->thread_write, NULL)) {
      fprintf(stderr, "Error join thread_write\n");
    }

    for (size_t j = 0; j < ep->n_trim_thread_read; j++) {
      if (ep->trim_thread_read[j] &&
          pthread_join(ep->trim_thread_read[j], NULL)) {
        fprintf(stderr, "Error join trim_thread_read\n");
      }
    }

    ep->thread_read = 0;
    ep->thread_write = 0;

    for (size_t j = 0; j < ep->n_trim_thread_read; j++)
      ep->trim_thread_read[j] = 0;
    ep->n_trim_thread_read = 0;

    usb_raw_ep_disable(fd, ep->thread_info.ep_num);
    ep->thread_info.ep_num = (uint16_t)-1;

    delete ep->thread_info.data_queue;
    delete ep->thread_info.data_mutex;
  }

  please_stop_eps = false;
}

void LibUSBDevice::process_eps(
    int fd, int config, int interface, int altsetting,
    std::vector<std::shared_ptr<LibUSBDevice>> &trims) {
  struct raw_gadget_altsetting *alt = &host_device_desc.configs[config]
                                           .interfaces[interface]
                                           .altsettings[altsetting];

  printf("Activating %d endpoints on interface %d\n",
         (int)alt->interface.bNumEndpoints, interface);

  for (int i = 0; i < alt->interface.bNumEndpoints; i++) {
    struct raw_gadget_endpoint *ep = &alt->endpoints[i];

    int addr = usb_endpoint_num(&ep->endpoint);
    assert(addr != 0);

    ep->thread_info.fd = fd;
    ep->thread_info.endpoint = ep->endpoint;
    ep->thread_info.data_queue = new std::deque<usb_raw_transfer_io>;
    ep->thread_info.data_mutex = new std::mutex;
    ep->thread_info.usb_device = shared_from_this();

    switch (usb_endpoint_type(&ep->endpoint)) {
    case USB_ENDPOINT_XFER_ISOC:
      ep->thread_info.transfer_type = "isoc";
      break;
    case USB_ENDPOINT_XFER_BULK:
      ep->thread_info.transfer_type = "bulk";
      break;
    case USB_ENDPOINT_XFER_INT:
      ep->thread_info.transfer_type = "int";
      break;
    default:
      printf("transfer_type %d is invalid\n", usb_endpoint_type(&ep->endpoint));
      assert(false);
    }

    if (usb_endpoint_dir_in(&ep->endpoint))
      ep->thread_info.dir = "in";
    else
      ep->thread_info.dir = "out";

    ep->thread_info.ep_num =
        (uint16_t)usb_raw_ep_enable(fd, &ep->thread_info.endpoint);
    printf("%s_%s: addr = %u, ep = #%d\n",
           ep->thread_info.transfer_type.c_str(), ep->thread_info.dir.c_str(),
           addr, ep->thread_info.ep_num);

    // if (verbose_level)
    printf("Creating thread for EP%02x\n",
           ep->thread_info.endpoint.bEndpointAddress);

    ep->thread_info.report_size = m_report_size;
    ep->thread_info.report_endpoint = m_report_endpoint;
    ep->thread_info.ep_num = m_ep;
    pthread_create(&ep->thread_read, 0, &LibUSBDevice::ep_loop_read,
                   (void *)&ep->thread_info);
    pthread_create(&ep->thread_write, 0, &LibUSBDevice::ep_loop_write,
                   (void *)&ep->thread_info);

    if (ep->thread_info.endpoint.bEndpointAddress == m_report_endpoint) {
      size_t n = trims.size();
      ep->n_trim_thread_read = n;
      for (size_t j = 0; j < n; j++) {
        std::shared_ptr<LibUSBDevice> trim = trims.at(j);
        struct thread_info *ti = new struct thread_info;
        memcpy(ti, &ep->thread_info, sizeof(thread_info));
        ti->usb_device = trim;
        ti->ep_num = trim->m_ep;
        ti->report_size = trim->m_report_size;
        ti->report_endpoint = trim->m_report_endpoint;
        pthread_create(&ep->trim_thread_read[j], 0,
                       &LibUSBDevice::trim_loop_read, (void *)ti);
      }
    }
  }

  printf("process_eps done\n");
}

void *LibUSBDevice::ep_loop_read(void *arg) {
  struct thread_info thread_info = *((struct thread_info *)arg);
  int fd = thread_info.fd;
  uint16_t ep_num = thread_info.ep_num;
  uint16_t report_size = thread_info.report_size;
  // uint8_t report_endpoint = thread_info.report_endpoint;
  struct usb_endpoint_descriptor ep = thread_info.endpoint;
  std::string transfer_type = thread_info.transfer_type;
  std::string dir = thread_info.dir;
  std::deque<usb_raw_transfer_io> *data_queue = thread_info.data_queue;
  std::mutex *data_mutex = thread_info.data_mutex;
  auto device = thread_info.usb_device;

  printf("Start reading thread for EP%02x, thread id(%d), attrs(%d)\n",
         ep.bEndpointAddress, gettid(), ep.bmAttributes);

  // Set a no-op handler for SIGUSR1. Sending this signal to the thread
  // will thus interrupt a blocking ioctl call without other side-effects.
  signal(SIGUSR1, noop_signal_handler);

  unsigned char last_data[1024];
  int last_nbytes = -1;

  while (!please_stop_eps) {
    assert(ep_num != (uint16_t)-1);
    struct usb_raw_transfer_io io;

    if (ep.bEndpointAddress & USB_DIR_IN) {
      unsigned char *data = NULL;
      int nbytes = -1;

      if (data_queue->size() >= 32) {
        usleep(200);
        continue;
      }

      // printf("usb_endpoint_maxp: %d, , report_size(%d)\n",
      // usb_endpoint_maxp(&ep), report_size);

      int rv = device->receive_data(ep.bEndpointAddress, ep.bmAttributes,
                                    /*usb_endpoint_maxp(&ep) */ report_size,
                                    &data, &nbytes, USB_REQUEST_TIMEOUT);
      if (rv == LIBUSB_ERROR_NO_DEVICE) {
        printf("EP%x(%s_%s): device likely reset, stopping thread\n",
               ep.bEndpointAddress, transfer_type.c_str(), dir.c_str());
        break;
      } else if (rv == LIBUSB_ERROR_TIMEOUT) {
        if (data)
          delete[] data;
        continue;
      }

      if (nbytes >= 0) {
        memcpy(io.data, data, (size_t)nbytes);
        io.inner.ep = ep_num;
        io.inner.flags = 0;
        io.inner.length = (uint32_t)nbytes;

        if (has_data_changed(io, last_data, last_nbytes)) {
          printf("received data from wheel EP%02x: ", ep_num);
          hex_dump(last_data, last_nbytes);
          data_mutex->lock();
          data_queue->push_back(io);
          data_mutex->unlock();
        }
      }

      if (data)
        delete[] data;
    } else {
      io.inner.ep = ep_num;
      io.inner.flags = 0;
      io.inner.length = sizeof(io.data);

      int rv = usb_raw_ep_read(fd, (struct usb_raw_ep_io *)&io);
      if (rv < 0 && errno == ESHUTDOWN) {
        printf("EP%x(%s_%s): device likely reset, stopping thread\n",
               ep.bEndpointAddress, transfer_type.c_str(), dir.c_str());
        break;
      }
      if (rv < 0 && errno == EINTR) {
        printf("EP%x(%s_%s): interface likely changing, stopping thread\n",
               ep.bEndpointAddress, transfer_type.c_str(), dir.c_str());
        break;
      } else if (rv < 0) {
        perror("usb_raw_ep_read()");
        exit(EXIT_FAILURE);
      } else {
        printf("EP%x(%s_%s): read %d bytes from host", ep.bEndpointAddress,
               transfer_type.c_str(), dir.c_str(), rv);
        io.inner.length = (uint16_t)rv;

        // If a USB mass storage read request, display the address of the LBA
        // and the number of sectors to be transferred.
        const int USBMS_OPCODE_TEST_UNIT_READY = 0x00;
        const int USBMS_OPCODE_MODE_SENSE = 0x1a;
        const int USBMS_OPCODE_READ_CAPACITY = 0x25;
        const int USBMS_OPCODE_READ = 0x28;
        const int USBMS_OPCODE_WRITE = 0x2a;

        if (ep.bEndpointAddress != 0x00 && rv == 31) {
          switch (io.data[15]) {
          case USBMS_OPCODE_TEST_UNIT_READY:
            printf(" [UnitReady]\n");
            break;
          case USBMS_OPCODE_MODE_SENSE:
            printf(" [ModeSense]\n");
            break;
          case USBMS_OPCODE_READ_CAPACITY:
            printf(" [ReadCapacity]\n");
            break;
          case USBMS_OPCODE_READ:
            printf(" [Read: Sector: 0x%08x, Length: %d]\n",
                   io.data[17] << 24 | io.data[18] << 16 | io.data[19] << 8 |
                       io.data[20],
                   io.data[22] << 8 | io.data[23]);
            break;
          case USBMS_OPCODE_WRITE:
            printf(" [Write: Sector: 0x%08x, Length: %d]\n",
                   io.data[17] << 24 | io.data[18] << 16 | io.data[19] << 8 |
                       io.data[20],
                   io.data[22] << 8 | io.data[23]);
            break;
          default:
            printf("\n");
            break;
          }
        } else {
          printf("\n");
        }

        if (has_data_changed(io, last_data, last_nbytes)) {
          printf("received data from wheel EP%02x: ", ep_num);
          hex_dump(last_data, last_nbytes);
          data_mutex->lock();
          data_queue->push_back(io);
          data_mutex->unlock();
          if (verbose_level)
            printf("EP%x(%s_%s): enqueued %d bytes to queue\n",
                   ep.bEndpointAddress, transfer_type.c_str(), dir.c_str(), rv);
        }
      }
    }
  }

  printf("End reading thread for EP%02x, thread id(%d)\n", ep.bEndpointAddress,
         gettid());
  return NULL;
}

void LibUSBDevice::noop_signal_handler(int) {}

void *LibUSBDevice::ep_loop_write(void *arg) {
  struct thread_info thread_info = *((struct thread_info *)arg);
  int fd = thread_info.fd;
  uint16_t ep_num = thread_info.ep_num;
  struct usb_endpoint_descriptor ep = thread_info.endpoint;
  std::string transfer_type = thread_info.transfer_type;
  std::string dir = thread_info.dir;
  std::deque<usb_raw_transfer_io> *data_queue = thread_info.data_queue;
  std::mutex *data_mutex = thread_info.data_mutex;
  auto device = thread_info.usb_device;

  printf("Start writing thread for EP%02x, thread id(%d)\n",
         ep.bEndpointAddress, gettid());

  // Set a no-op handler for SIGUSR1. Sending this signal to the thread
  // will thus interrupt a blocking ioctl call without other side-effects.
  signal(SIGUSR1, noop_signal_handler);

  while (!please_stop_eps) {
    assert(ep_num != (uint16_t)-1);
    if (data_queue->empty()) {
      usleep(100);
      continue;
    }

    data_mutex->lock();
    struct usb_raw_transfer_io io = data_queue->front();
    data_queue->pop_front();
    data_mutex->unlock();

    if (!mix(io)) {
      continue;
    }

    io.inner.ep = 0x0;

    printf("Sending ... ");
    hex_dump((unsigned char *)io.data, (int)io.inner.length);

    if (ep.bEndpointAddress & USB_DIR_IN) {
      int rv = usb_raw_ep_write(fd, (struct usb_raw_ep_io *)&io);
      if (rv < 0 && errno == ESHUTDOWN) {
        printf("EP%x(%s_%s): device likely reset, stopping thread\n",
               ep.bEndpointAddress, transfer_type.c_str(), dir.c_str());
        break;
      }
      if (rv < 0 && errno == EINTR) {
        printf("EP%x(%s_%s): interface likely changing, stopping thread\n",
               ep.bEndpointAddress, transfer_type.c_str(), dir.c_str());
        break;
      }
      if (rv < 0 && (errno == EXDEV || errno == ENODATA)) {
        printf("EP%x(%s_%s): missed isochronous timing, ignoring transfer\n",
               ep.bEndpointAddress, transfer_type.c_str(), dir.c_str());
        continue;
      }
      if (rv < 0) {
        perror("usb_raw_ep_write()");
        exit(EXIT_FAILURE);
      }

    } else {
      uint32_t length = io.inner.length;
      unsigned char *data = new unsigned char[length];
      memcpy(data, io.data, (size_t)length);
      int rv = device->send_data(ep.bEndpointAddress, ep.bmAttributes, data,
                                 (int)length, USB_REQUEST_TIMEOUT);
      if (rv == LIBUSB_ERROR_NO_DEVICE) {
        printf("EP%x(%s_%s): device likely reset, stopping thread\n",
               ep.bEndpointAddress, transfer_type.c_str(), dir.c_str());
        break;
      }

      if (data)
        delete[] data;
    }
  }

  printf("End writing thread for EP%02x, thread id(%d)\n", ep.bEndpointAddress,
         gettid());
  return NULL;
}
#endif
// void LibUSBDevice::printData(struct usb_raw_transfer_io io, __u8
// bEndpointAddress, std::string transfer_type,
//                              std::string dir) {
//   printf("Sending data to EP%x(%s_%s):", bEndpointAddress,
//   transfer_type.c_str(), dir.c_str()); hex_dump(()io.data,
//   (int)io.inner.length);
// }

void *LibUSBDevice::trim_loop_read(void *arg) {
  struct thread_info thread_info = *((struct thread_info *)arg);
  auto trim = thread_info.usb_device;
  uint16_t ep_num = thread_info.ep_num;
  uint16_t report_size = thread_info.report_size;
  uint8_t report_endpoint = thread_info.report_endpoint;
  // struct usb_endpoint_descriptor ep = thread_info.endpoint;
  // std::string transfer_type = thread_info.transfer_type;
  // std::string dir = thread_info.dir;
  std::deque<usb_raw_transfer_io> *data_queue = thread_info.data_queue;
  std::mutex *data_mutex = thread_info.data_mutex;

  if (verbose_level) {
    printf("Start reading thread for trim device ep_num(0x%x) "
           "report_endpoint(0x%x) \n",
           ep_num, report_endpoint);
  }

  unsigned char last_data[1024];
  int last_nbytes = -1;

  struct usb_raw_transfer_io io;
  io.inner.ep = 0;
  io.inner.length = sizeof(LeaflabsMapleHandbreak::REPORT_IDLE);
  memcpy(&io.data, LeaflabsMapleHandbreak::REPORT_IDLE,
         sizeof(LeaflabsMapleHandbreak::REPORT_IDLE));
  data_mutex->lock();
  data_queue->push_back(io);
  data_mutex->unlock();

  while (!please_stop_eps) {
    // while (true) {

    if (data_queue->size() >= 32) {
      usleep(200);
      continue;
    }

    unsigned char *data = NULL;
    int nbytes = -1;
    // if (verbose_level) {
    //   printf("trim_loop_read: waiting data from trim device, thread id(%d), "
    //          "report_size(%d)\n",
    //          gettid(), report_size);
    // }
    int rv =
        trim->receive_data(report_endpoint, USB_ENDPOINT_XFER_INT, report_size,
                           &data, &nbytes, USB_REQUEST_TIMEOUT);

    // printf("trim_loop_read: received data from trim device, thread id(%d)\n",
    //        gettid());

    if (rv == LIBUSB_ERROR_NO_DEVICE) {
      printf(
          "trim_loop_read: EP%x(%s_%s): device likely reset, stopping thread\n",
          report_endpoint, "int", "in");
      break;
    } else if (rv == LIBUSB_ERROR_TIMEOUT) {
      if (data)
        delete[] data;
      continue;
    }

    if (nbytes >= 0) {
      memcpy(io.data, data, (size_t)nbytes);
      io.inner.ep = ep_num;
      io.inner.flags = 0;
      io.inner.length = (uint32_t)nbytes;

      if (has_data_changed(io, last_data, last_nbytes)) {
        printf("received data from trim EP%02x: ", ep_num);
        hex_dump(last_data, last_nbytes);
        data_mutex->lock();
        data_queue->push_back(io);
        data_mutex->unlock();
      }
    }

    if (data)
      delete[] data;
  }
  printf("trim_loop_read: End reading thread for EP%02d, thread id(%d)\n",
         ep_num, gettid());
  return NULL;
}

bool LibUSBDevice::has_data_changed(struct usb_raw_transfer_io &io,
                                    unsigned char *last_data,
                                    int &last_nbytes) {

  if ((io.inner.length != (uint32_t)last_nbytes) ||
      (memcmp(io.data, last_data, (size_t)last_nbytes) != 0)) {
    memcpy(last_data, io.data, io.inner.length);
    last_nbytes = (int)io.inner.length;
    return true;
  }

  return false;
}

bool LibUSBDevice::has_data_changed(unsigned char *new_data, int new_nbytes,
                                    unsigned char *last_data,
                                    int &last_nbytes) {

  if ((new_nbytes != last_nbytes) ||
      (memcmp(new_data, last_data, (size_t)last_nbytes) != 0)) {
    last_nbytes = new_nbytes;
    if (new_nbytes >= 0) {
      memcpy(last_data, new_data, (size_t)new_nbytes);
      return true;
    }
  }

  return false;
}