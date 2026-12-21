#pragma once
#include <stdint.h>

// Server và lịch gửi
constexpr char SERVER_HOST[] = "192.168.100.10";
constexpr uint16_t SERVER_PORT = 5001;
constexpr char SENSOR_PATH[] = "/sensor";
constexpr char HISTORY_PATH[] = "/sensor-history";
constexpr uint32_t CHECK_INTERVAL_MS = 1000;
constexpr uint32_t HEARTBEAT_MS = 30000;
constexpr uint16_t TCP_TIMEOUT_MS = 2500;
constexpr uint32_t HTTP_RESPONSE_MS = 5000;
constexpr uint32_t HTTP_RETRY_MS = 2000;
constexpr uint32_t HTTP_MAX_BASE_MS = 16000;
constexpr uint8_t TCP_FAILURE_LIMIT = 6;
constexpr uint64_t LOOP_TIMEOUT_US = 90000000ULL;

// PZEM và tín hiệu chuyển đổi
constexpr int RX_PIN = 25, TX_PIN = 26, CHANGEOVER_PIN = 22;
constexpr uint8_t SENSOR_ADDRESS = 0x01;
constexpr double RUNNING_THRESHOLD_A = 0.1;

// W5500 và DHCP
constexpr int SPI_MISO = 21, SPI_MOSI = 19, SPI_SCK = 5;
constexpr int W5500_CS = 18, W5500_RESET_PIN = 17;
constexpr uint32_t DHCP_TIMEOUT_MS = 12000;
constexpr uint32_t DHCP_RESPONSE_MS = 3000;
constexpr uint32_t DHCP_RETRY_MS = 4000;
constexpr uint32_t DHCP_MAX_BASE_MS = 32000;
constexpr uint32_t CHIP_RESET_AFTER_MS = 15000;
constexpr uint32_t LINK_RESET_AFTER_MS = 120000;
