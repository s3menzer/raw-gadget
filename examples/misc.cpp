#include <cstring>
#include <math.h>

#include "controllers/LeaflabsMapleHandbreak.hpp"
#include "controllers/MantaGamepad.hpp"
#include "controllers/SideWinderGamePad.hpp"
#include "data-types.hpp"
#include "misc.h"

// std::string hexToAscii(std::string input) {
//   std::string output = input;
//   size_t pos = output.find("\\x");
//   while (pos != std::string::npos) {
//     std::string substr = output.substr(pos + 2, 2);

//     std::istringstream iss(substr);
//     iss.flags(std::ios::hex);
//     int i;
//     iss >> i;
//     output = output.replace(pos, 4, 1, char(i));
//     pos = output.find("\\x");
//   }
//   return output;
// }

// int hexToDecimal(int input) {
//   int output = 0;
//   int i = 0;
//   while (input != 0) {
//     output += (input % 10) * pow(16, i);
//     input /= 10;
//     i++;
//   }
//   return output;
// }

void hex_dump(unsigned char *data, int length) {
  printf("length: %d\n", length);
  for (int i = 0; i < length; i++) {
    printf(" %02x", (unsigned)data[i]);
    if ((i % 8 == 7) && (i < length - 1)) {
      printf("\n");
    }
  }
  printf("\n");
}

bool mix(struct usb_raw_transfer_io &io) {
  printf("mix 0x%x\n", io.inner.ep);

  if (io.inner.ep == LeaflabsMapleHandbreak::EpNumInternal) {
    memcpy(&LeaflabsMapleHandbreak::LastReport, io.data,
           sizeof(LeaflabsMapleHandbreak::LastReport));
    // LeaflabsMapleHandbreak::LastReportValid = true;
  }

  memcpy(io.data, &SideWinderGamePad::REPORT_IDLE,
         sizeof(SideWinderGamePad::REPORT_IDLE));
  io.inner.length = SideWinderGamePad::ReportSize;

  SideWinderGamePad::Report_t *report =
      reinterpret_cast<SideWinderGamePad::Report_t *>(io.data);
  // report->x_axis = LeaflabsMapleHandbreak::LastReport.byte_12;
  // report->y_axis = LeaflabsMapleHandbreak::LastReport.byte_12;
  report->slider = LeaflabsMapleHandbreak::LastReport.byte_12;
  report->bits_3.BUTTON_09 = LeaflabsMapleHandbreak::LastReport.byte_1;
  io.inner.ep = 0x0;

  return true;
}
