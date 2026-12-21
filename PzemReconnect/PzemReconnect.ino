#include <SPI.h>
#include <Ethernet.h>
#include <ArduinoHttpClient.h>
#include <PZEM004Tv30.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <esp_partition.h>
#include "Config.h"
#include "Identity.h"
#include "NetworkManager.h"
#include "History.h"

struct Sample {
  int64_t at;
  const char *state;
};
QueueHandle_t changes, latest;
History history;
bool online = false;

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
void sampleTask(void *);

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
  const esp_partition_t *fs = esp_partition_find_first(
      ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, nullptr);
  Serial.printf("[FLASH] chip=%lu KiB, spiffs partition=%lu KiB\n",
                (unsigned long)(ESP.getFlashChipSize() / 1024),
                fs ? (unsigned long)(fs->size / 1024) : 0UL);
  configureIdentity(SENSOR_ID, mac);
  history.begin(SENSOR_ID, fs);
  if (!history.enabled()) Serial.println("[HISTORY] storage unavailable");
  startWatchdog();
  const esp_reset_reason_t reason = esp_reset_reason();
  Serial.printf("[BOOT] %s MAC=%02X:%02X:%02X:%02X:%02X:%02X reset=%d%s\n",
                SENSOR_ID, mac[0], mac[1], mac[2], mac[3], mac[4], mac[5],
                (int)reason, reason == ESP_RST_BROWNOUT ? " BROWNOUT" : "");
  pinMode(CHANGEOVER_PIN, INPUT);
  changes = xQueueCreate(128, sizeof(Sample));
  latest = xQueueCreate(1, sizeof(Sample));
  if (!changes || !latest || xTaskCreate(sampleTask, "pzem", 4096, nullptr, 2, nullptr) != pdPASS)
    esp_restart();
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
  const bool connected = networkReady();
  Sample sample;
  if (!xQueuePeek(latest, &sample, 0)) return;
  if (esp_timer_get_time() / 1000 - sample.at > 90000) {
    Serial.println("[PZEM] sampler stalled");
    esp_restart();
  }
  const bool wasOnline = online;
  if (!connected) online = false;
  if (!sample.state) sendPending = true;
  if (connected && sample.state) reportStatus(sample.state);

  static Sample pending[128];
  static unsigned head = 0, count = 0;
  Sample change;
  auto buffer = [&](Sample s) {
    if (!history.enabled() || !s.state) return;
    if (count == 128) { Serial.println("[HISTORY] RAM full, event lost"); return; }
    pending[(head + count++) % 128] = s;
  };
  bool recorded = false;
  while (xQueuePeek(changes, &change, 0) && change.at <= sample.at) {
    xQueueReceive(changes, &change, 0);
    if (!wasOnline || !online || change.state != sample.state) buffer(change);
    recorded = change.state == sample.state;
  }
  if (wasOnline && !online && !recorded) buffer(sample);
  for (int i = 0; i < 16 && count && history.hasClock(); ++i) {
    if (!history.append(pending[head].at, pending[head].state)) break;
    head = (head + 1) % 128;
    --count;
  }
  if (online && !wasOnline) history.defer(random(5000, 30001));
  if (online && !sendPending && sample.state && !uxQueueMessagesWaiting(changes))
    history.upload(http, SENSOR_ID);
}

void sampleTask(void *) {
  const char *previous = nullptr;
  for (;;) {
    const char *state = machineStatus();
    Sample s = {esp_timer_get_time() / 1000, state};
    if (state != previous && !xQueueSend(changes, &s, 0))
      Serial.println("[HISTORY] sample queue full");
    previous = state;
    xQueueOverwrite(latest, &s);
    delay(CHECK_INTERVAL_MS);
  }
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
  static uint8_t errors = 0;
  if (digitalRead(CHANGEOVER_PIN) == HIGH) {
    errors = 0;
    return "changeover";
  }
  const float current = pzem.current();
  if (isnan(current)) {
    // Không gửi heartbeat sai. Server tự đánh dấu disconnected khi quá hạn.
    if (errors < 3) {
      ++errors;
      Serial.printf("[PZEM] NaN %u/3, reporting paused\n", (unsigned)errors);
    }
    return nullptr;
  }
  if (errors) Serial.println("[PZEM] recovered");
  errors = 0;
  return current > RUNNING_THRESHOLD_A ? "running" : "stopped";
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
  if (result == 200 && history.enabled()) history.sync(tcp);
  http.stop();
  Serial.printf("[HTTP] %s %s result=%d\n", SENSOR_ID, state, result);
  return result;
}

void reportStatus(const char *state) {
  if (httpWait && millis() - lastAttempt < httpWait) return;
  if (!sendPending && strcmp(lastAccepted, state) == 0 &&
      millis() - lastAttempt < HEARTBEAT_MS) return;

  const int result = sendStatus(state);
  online = result == 200;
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
