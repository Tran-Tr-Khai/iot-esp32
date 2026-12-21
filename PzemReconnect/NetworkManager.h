#pragma once
#include <SPI.h>
#include <Ethernet.h>
#include <Dhcp.h>
#include "Config.h"

// Mỗi bộ chờ một khoảng khác nhau, kể cả khi switch lên sau ESP32.
inline uint32_t retryDelay(uint32_t &base, uint32_t maximumBase) {
  const uint32_t wait = random(base, 2 * base);
  if (base < maximumBase) base *= 2;
  return wait;
}

class NetworkManager {
 public:
  void begin() {
    pinMode(W5500_RESET_PIN, OUTPUT);
    pinMode(W5500_CS, OUTPUT);
    digitalWrite(W5500_CS, HIGH);
    SPI.begin(SPI_SCK, SPI_MISO, SPI_MOSI, W5500_CS);
    Ethernet.init(W5500_CS);
    resetW5500();
  }

  bool hasLease() const { return haveLease; }

  bool update(byte *mac) {
    if (!linkReady()) return false;
    if (haveLease) return maintainLease();
    return requestLease(mac);
  }

  void recordConnection(bool failed) {
    if (!failed) {
      connectFailures = 0;
      return;
    }
    // Chỉ xin lại IP một lần trong mỗi chuỗi lỗi mở TCP liên tiếp.
    if (connectFailures >= TCP_FAILURE_LIMIT) return;
    ++connectFailures;
    if (connectFailures == TCP_FAILURE_LIMIT) {
      Serial.printf("[TCP] %u connect failures, refresh DHCP\n", (unsigned)connectFailures);
      scheduleDhcp(random(4000, 30001));
    }
  }

 private:
  EthernetLinkStatus lastLink = Unknown;
  bool haveLease = false;
  uint32_t linkSince = 0;
  uint32_t dhcpStart = 0, dhcpWait = 0, dhcpBackoff = DHCP_RETRY_MS;
  uint8_t connectFailures = 0;

  void resetW5500() {
    Serial.println("[W5500] reset");
    digitalWrite(W5500_CS, HIGH);
    digitalWrite(W5500_RESET_PIN, LOW);
    delay(100);
    digitalWrite(W5500_RESET_PIN, HIGH);
    delay(500);
    haveLease = false;
    lastLink = Unknown;
    linkSince = millis();
  }

  void scheduleDhcp(uint32_t wait) {
    haveLease = false;
    // Khi chờ xin IP mới, không để W5500 trả lời ARP bằng địa chỉ cũ.
    Ethernet.setLocalIP(IPAddress(0, 0, 0, 0));
    dhcpStart = millis();
    dhcpWait = wait;
    Serial.printf("[DHCP] wait %lu ms\n", (unsigned long)wait);
  }

  bool usableIP() {
    const IPAddress ip = Ethernet.localIP();
    return ip != IPAddress(0, 0, 0, 0) && ip != IPAddress(255, 255, 255, 255);
  }

  void logNetwork() {
    Serial.printf("[DHCP] OK uptime=%lu s IP=", (unsigned long)(millis() / 1000));
    Serial.print(Ethernet.localIP());
    Serial.print(" mask=");
    Serial.print(Ethernet.subnetMask());
    Serial.print(" gateway=");
    Serial.println(Ethernet.gatewayIP());
  }

  bool linkReady() {
    // Ethernet 2.0.2 khởi tạo chip khi đọc linkStatus() lần đầu.
    EthernetLinkStatus link = Ethernet.linkStatus();
    if (Ethernet.hardwareStatus() != EthernetW5500 ||
        (link == LinkON && Ethernet.localIP() == IPAddress(255, 255, 255, 255))) {
      link = Unknown;
    }
    if (link != lastLink) {
      lastLink = link;
      linkSince = millis();
      haveLease = false;
      connectFailures = 0;
      Serial.printf("[LINK] %s\n", link == LinkON ? "ON" : link == LinkOFF ? "OFF" : "UNKNOWN");
      if (link == LinkON) {
        dhcpBackoff = DHCP_RETRY_MS;
        scheduleDhcp(random(1000, 30001));
      }
    }

    if (link != LinkON) {
      // Thử khôi phục chip nếu không nhận được W5500 hoặc link kẹt quá lâu.
      const uint32_t limit = (link == Unknown) ? CHIP_RESET_AFTER_MS : LINK_RESET_AFTER_MS;
      if (millis() - linkSince >= limit) {
        Serial.println(link == Unknown ? "[W5500] no response" : "[LINK] still OFF");
        resetW5500();
      }
      return false;
    }
    return true;
  }

  bool maintainLease() {
    if (!usableIP()) {
      Serial.println("[DHCP] lost IP");
      scheduleDhcp(random(1000, 15001));
      return false;
    }
    const int rc = Ethernet.maintain();
    if (rc != DHCP_CHECK_NONE) {
      Serial.printf("[DHCP] maintain=%d uptime=%lu s\n", rc, (unsigned long)(millis() / 1000));
    }
    if (rc == DHCP_CHECK_RENEW_FAIL || rc == DHCP_CHECK_REBIND_FAIL || !usableIP()) {
      scheduleDhcp(random(4000, 20001));
      return false;
    }
    if (rc == DHCP_CHECK_RENEW_OK || rc == DHCP_CHECK_REBIND_OK) logNetwork();
    return true;
  }

  bool requestLease(byte *mac) {
    if (millis() - dhcpStart < dhcpWait) return false;
    Serial.println("[DHCP] request");
    if (Ethernet.begin(mac, DHCP_TIMEOUT_MS, DHCP_RESPONSE_MS) != 1 ||
        Ethernet.linkStatus() != LinkON || !usableIP()) {
      Serial.println("[DHCP] failed");
      scheduleDhcp(retryDelay(dhcpBackoff, DHCP_MAX_BASE_MS));
      return false;
    }

    logNetwork();
    haveLease = true;
    dhcpBackoff = DHCP_RETRY_MS;
    return true;
  }
};
