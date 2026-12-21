#include <SPI.h>
#include <Ethernet.h>
#include <ArduinoHttpClient.h>
#include <PZEM004Tv30.h>
#include <esp_system.h>
#include <esp_timer.h>
#include "Config.h"
#include "Identity.h"
#include "NetworkManager.h"

char SENSOR_ID[9] = {};
byte mac[6] = {};
esp_timer_handle_t loopTimer = nullptr;
NetworkManager network;
EthernetClient tcp;
HttpClient http(tcp, SERVER_HOST, SERVER_PORT);
uint32_t lastAttempt = 0, httpWait = 0, httpBackoff = HTTP_RETRY_MS;
bool sendPending = true;
const char *lastAccepted = "";

bool networkReady();
const char *machineStatus();
void reportStatus(const char *state);

void startWatchdog() {
  // Chỉ khởi động lại khi vòng lặp bị kẹt, kể cả trong thư viện SPI.
  esp_timer_create_args_t timerArgs = {};
  timerArgs.callback = [](void *) { esp_restart(); };
  timerArgs.name = "pzem-loop";
  ESP_ERROR_CHECK(esp_timer_create(&timerArgs, &loopTimer));
  ESP_ERROR_CHECK(esp_timer_start_once(loopTimer, LOOP_TIMEOUT_US));
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  configureIdentity(SENSOR_ID, mac);
  startWatchdog();
  const esp_reset_reason_t reason = esp_reset_reason();
  Serial.printf("[BOOT] %s MAC=%02X:%02X:%02X:%02X:%02X:%02X reset=%d%s\n",
                SENSOR_ID, mac[0], mac[1], mac[2], mac[3], mac[4], mac[5],
                (int)reason, reason == ESP_RST_BROWNOUT ? " BROWNOUT" : "");
  pinMode(CHANGEOVER_PIN, INPUT);
  network.begin();
  tcp.setConnectionTimeout(TCP_TIMEOUT_MS);
}

void loop() {
  static uint32_t lastCheck = 0;
  if (millis() - lastCheck < CHECK_INTERVAL_MS) {
    delay(10);
    return;
  }
  lastCheck = millis();
  ESP_ERROR_CHECK(esp_timer_restart(loopTimer, LOOP_TIMEOUT_US));
  if (!networkReady()) return;
  const char *state = machineStatus();
  reportStatus(state);
}

bool networkReady() {
  const bool hadLease = network.hasLease();
  if (!network.update(mac)) return false;

  // Gửi ngay sau khi nhận IP, kể cả khi trạng thái máy vẫn như cũ.
  if (!hadLease) {
    sendPending = true;
    httpWait = 0;
    httpBackoff = HTTP_RETRY_MS;
  }
  return true;
}

const char *machineStatus() {
  static PZEM004Tv30 pzem(Serial2, RX_PIN, TX_PIN, SENSOR_ADDRESS);
  if (digitalRead(CHANGEOVER_PIN) == HIGH) return "changeover";
  const float current = pzem.current();
  if (isnan(current)) Serial.println("[PZEM] NaN -> stopped");
  return !isnan(current) && current > RUNNING_THRESHOLD_A ? "running" : "stopped";
}

int sendStatus(const char *state) {
  char payload[96];
  const int n = snprintf(payload, sizeof(payload),
                         "{\"sensor_id\":\"%s\",\"status\":\"%s\"}", SENSOR_ID, state);
  if (n < 0 || n >= (int)sizeof(payload)) return HTTP_ERROR_API;
  // stop() của ArduinoHttpClient 0.6.1 đặt lại timeout, nên đặt trước từng POST.
  http.setHttpResponseTimeout(HTTP_RESPONSE_MS);
  int result = http.post(SENSOR_PATH, "application/json", payload);
  if (result == HTTP_SUCCESS) result = http.responseStatusCode();
  http.stop();
  Serial.printf("[HTTP] %s %s result=%d\n", SENSOR_ID, state, result);
  return result;
}

void reportStatus(const char *state) {
  if (httpWait && millis() - lastAttempt < httpWait) return;
  if (!sendPending && strcmp(lastAccepted, state) == 0 &&
      millis() - lastAttempt < HEARTBEAT_MS) return;

  const int result = sendStatus(state);
  lastAttempt = millis();
  network.recordConnection(result == HTTP_ERROR_CONNECTION_FAILED);
  if (result == 200) {
    lastAccepted = state;  // machineStatus() chỉ trả về chuỗi hằng.
    sendPending = false;
    httpWait = 0;
    httpBackoff = HTTP_RETRY_MS;
    return;
  }

  // Thử lại với trạng thái mới nhất. HTTP 4xx/5xx cho thấy server đã trả lời.
  sendPending = true;
  httpWait = retryDelay(httpBackoff, HTTP_MAX_BASE_MS);
}
