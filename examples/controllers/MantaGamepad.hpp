/**

IDLE:  7f 7f 00 80 80 0f 00 00

A:     7f 7f 00 80 80 1f 00 00
B:     7f 7f 00 80 80 2f 00 00
X:     7f 7f 00 80 80 4f 00 00
Y:     7f 7f 00 80 80 8f 00 00

ZL:    7f 7f 00 80 80 0f 01 00
ZR:    7f 7f 00 80 80 0f 02 00

SEL:   7f 7f 00 80 80 0f 10 00
START: 7f 7f 00 80 80 0f 20 00

L:     00 7f 00 80 80 0f 00 00
R:     ff 7f 00 80 80 0f 00 00
U:     7f 00 00 80 80 0f 00 00
D:     7f ff 00 80 80 0f 00 00

*/

#pragma once

#include <cstdint>

namespace MantaGamepad {

static constexpr uint16_t VendorID = 0x081f;
static constexpr uint16_t ProductID = 0xe401;
static constexpr uint16_t ReportSize = 8;
static constexpr uint16_t EpNumInternal = 0x91;

static constexpr char REPORT_IDLE[8]{0x7f, 0x7f, 0x00, 0x80,
                                     0x80, 0x0f, 0x00, 0x00};

namespace Buttons {
namespace Byte5 {
constexpr uint8_t A = 0x10;
constexpr uint8_t B = 0x20;
constexpr uint8_t X = 0x40;
constexpr uint8_t Y = 0x80;

} // namespace Byte5
namespace Byte6 {
constexpr uint8_t ZL = 0x01;
constexpr uint8_t ZR = 0x02;
constexpr uint8_t SELECT = 0x10;
constexpr uint8_t START = 0x20;
} // namespace Byte6
} // namespace Buttons

typedef struct {
  uint8_t x_axis;
  uint8_t y_axis;

  uint8_t byte_2;
  uint8_t byte_3;
  uint8_t byte_4;
  union {
    uint8_t byte_5; // full byte access

    struct {
      uint8_t _unused0_3 : 4; // bits 0-3 are unused
      uint8_t A : 1;          // bit 4
      uint8_t B : 1;          // bit 5
      uint8_t X : 1;          // bit 6
      uint8_t Y : 1;          // bit 7
    } bits_5;
  };

  union {
    uint8_t byte_6; // full byte access

    struct {
      uint8_t ZL : 1;         // bit 0
      uint8_t ZR : 1;         // bit 1
      uint8_t _unused2_3 : 2; // bits 2-3 are unused

      uint8_t SELECT : 1; // bit 4
      uint8_t START : 1;  // bit 5
    } bits_6;
  };

} Report_t;

// static Report_t LastReport;
// static bool LastReportValid = false;

} // namespace MantaGamepad