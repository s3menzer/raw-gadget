/**

IDLE: 3f 3f 00 00

A:    3f 3f 01 00
B:    3f 3f 02 00
C:    3f 3f 04 00
X:    3f 3f 08 00
Y:    3f 3f 10 00
Z:    3f 3f 20 00

ZL:   3f 3f 40 00
ZR:   3f 3f 80 00

SEL:  3f 3f 00 01
HOME: 3f 3f 00 02

L:    00 3f 00 00
R:    7f 3f 00 00
U:    3f 00 00 00
D:    3f 7f 00 00



*/

#pragma once

#include <cstdint>

namespace SideWinderGamePad {

static constexpr uint16_t VendorID = 0x045E;  // Microsoft
static constexpr uint16_t ProductID = 0x0007; // SideWinder Game Pad
static constexpr uint16_t ReportSize = 5;
static constexpr uint8_t ReportEndpoint = 0x81;
static constexpr uint16_t EpNumInternal = 0x90;

static constexpr uint8_t REPORT_IDLE[]{0x3f, 0x3f, 0x00, 0x00, 0x00};

namespace Buttons {
namespace Byte2 {
constexpr uint8_t A = 0x01;
constexpr uint8_t B = 0x02;
constexpr uint8_t C = 0x04;
constexpr uint8_t X = 0x08;
constexpr uint8_t Y = 0x10;
constexpr uint8_t Z = 0x20;
constexpr uint8_t ZL = 0x40;
constexpr uint8_t ZR = 0x80;
} // namespace Byte2
namespace Byte3 {
constexpr uint8_t BUTTON_11 = 0x01;
constexpr uint8_t BUTTON_12 = 0x02;
constexpr uint8_t SELECT = 0x04;
constexpr uint8_t HOME = 0x08;
} // namespace Byte3
} // namespace Buttons

// typedef struct {
//   uint8_t x_axis;
//   uint8_t y_axis;

//   union {
//     uint8_t byte_2; // full byte access

//     struct {
//       uint8_t A : 1;  // bit 0
//       uint8_t B : 1;  // bit 1
//       uint8_t C : 1;  // bit 2
//       uint8_t X : 1;  // bit 3
//       uint8_t Y : 1;  // bit 4
//       uint8_t Z : 1;  // bit 5
//       uint8_t ZL : 1; // bit 6
//       uint8_t ZR : 1; // bit 7
//     } bits_2;
//   };

//   union {
//     uint8_t byte_3; // full byte access

//     struct {
//       uint8_t SELECT : 1; // bit 0
//       uint8_t HOME : 1;   // bit 1
//     } bits_3;
//   };

// } Report_t;

typedef struct {
  uint8_t x_axis;
  uint8_t y_axis;
  uint8_t slider;

  union {
    uint8_t byte_2; // full byte access

    struct {
      uint8_t A : 1;  // bit 0
      uint8_t B : 1;  // bit 1
      uint8_t C : 1;  // bit 2
      uint8_t X : 1;  // bit 3
      uint8_t Y : 1;  // bit 4
      uint8_t Z : 1;  // bit 5
      uint8_t ZL : 1; // bit 6
      uint8_t ZR : 1; // bit 7
    } bits_2;
  };

  union {
    uint8_t byte_3; // full byte access

    struct {
      uint8_t BUTTON_09 : 1;
      uint8_t BUTTON_10 : 1;
      uint8_t SELECT : 1; // bit 0
      uint8_t HOME : 1;   // bit 1
    } bits_3;
  };

} Report_t;

// static Report_t LastReport;
// static bool LastReportValid = false;

} // namespace SideWinderGamePad