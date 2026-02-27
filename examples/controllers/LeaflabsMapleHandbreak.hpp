#pragma once

#include <cstdint>

namespace LeaflabsMapleHandbreak {

static constexpr uint16_t VendorID = 0x1eaf;
static constexpr uint16_t ProductID = 0x0024;
static constexpr uint16_t ReportSize = 13;
static constexpr uint8_t ReportEndpoint = 0x82;
static constexpr uint16_t EpNumInternal = 0x93;

static constexpr uint8_t REPORT_IDLE[]{0x14, 0x00, 0x00, 0x00, 0x00, 0x0f, 0x20,
                                       0x80, 0x00, 0x00, 0x00, 0x00, 0x00};

typedef struct {
  uint8_t byte_0;
  uint8_t byte_1;
  uint8_t byte_2;
  uint8_t byte_3;
  uint8_t byte_4;
  uint8_t byte_5;
  uint8_t byte_6;
  uint8_t byte_7;
  uint8_t byte_8;
  uint8_t byte_9;
  uint8_t byte_10;
  uint8_t byte_11;
  uint8_t byte_12;

} Report_t;

static Report_t LastReport;
// static bool LastReportValid = false;

} // namespace LeaflabsMapleHandbreak