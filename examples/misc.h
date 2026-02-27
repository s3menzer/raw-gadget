#pragma once

#include <assert.h>
#include <chrono>
#include <cstring>
#include <fstream>
#include <getopt.h>
#include <iomanip>
#include <iostream>
#include <linux/usb/ch9.h>
#include <signal.h>
#include <stdio.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

extern int verbose_level;
extern bool please_stop_ep0;
extern volatile bool please_stop_eps;

extern bool customized_config_enabled;
extern bool reset_device_before_proxy;
extern bool bmaxpacketsize0_must_greater_than_64;

// std::string hexToAscii(std::string input);
// int hexToDecimal(int input);
void hex_dump(unsigned char *data, int length);
bool mix(struct usb_raw_transfer_io &io);
