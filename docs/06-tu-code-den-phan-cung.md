[← Đọc mã nguồn](05-doc-ma-nguon.md) · [Mục lục](../README.md) · **06 / 06**

# Từ một dòng C++ đến tín hiệu trên bo

Mở [PzemReconnect.ino](../PzemReconnect/PzemReconnect.ino) cạnh tài liệu. Dùng Ctrl+F tìm lệnh trong từng mục. Chương này theo sát Ethernet 2.0.2, PZEM004Tv30 1.2.1, ArduinoHttpClient 0.6.1 và ESP32 core 3.2.0.

| Muốn hiểu | Đọc mục |
|---|---|
| Lệnh nào tác động lên chân, RAM, flash? | 1–2 |
| Vì sao máy đang chạy có thể hiện dừng hoặc ngược lại? | 3 |
| Vì sao đèn LAN sáng nhưng server không nhận dữ liệu? | 4–5 |
| Vì sao đọc mỗi giây vẫn có thể bỏ sót? Reset có giúp không? | 6–7 |
| Nếu đổi cách viết thì được gì, mất gì? | 8 |

Các thời gian dưới đây lấy từ code hoặc tính theo giao thức. Thời gian thực trên bo cần đo tại xưởng.

## 1. Câu lệnh này chạy ở đâu?

```cpp
if (!networkReady()) return;
const char *state = machineStatus();
reportStatus(state);
```

Trong `.ino`, `networkReady()` gọi `network.update(mac)`. Mở [NetworkManager.h](../PzemReconnect/NetworkManager.h) để theo dõi các lệnh SPI và DHCP. Khi hàm trả về true, luồng xử lý tiếp tục đọc PZEM và xét gửi HTTP trong `.ino`.

```mermaid
sequenceDiagram
    participant E as ESP32
    participant W as W5500
    participant P as PZEM
    participant S as Server
    E->>W: SPI đọc link và IP
    W-->>E: Trạng thái thanh ghi
    alt Mạng chưa sẵn sàng
        E->>E: Kết thúc lượt, chờ kiểm tra lại
    else Có mạng, GPIO 22 LOW
        E->>P: UART yêu cầu đọc 10 thanh ghi
        P-->>E: Khung phản hồi hoặc hết thời gian chờ
        E->>E: Tính trạng thái, xét có cần gửi
        opt Đến hạn gửi
            E->>W: SPI ghi dữ liệu và ra lệnh gửi
            W->>S: TCP mang yêu cầu HTTP
            S-->>W: Phản hồi HTTP
            E->>W: SPI đọc dữ liệu nhận
            E->>E: Cập nhật kết quả trong RAM
        end
    end
```

**Một điểm rẽ có hai hệ quả.** Khi `networkReady()` trả về false, ESP32 bỏ qua cả đọc dòng và gửi dữ liệu. Khi mạng sẵn sàng nhưng HTTP đang chờ thử lại, bo vẫn gọi `machineStatus()` trước khi vào `reportStatus()`.

## 2. Bật nguồn · thứ gì thực sự thay đổi?

| Lệnh | Bên trong | Lợi ích và giới hạn |
|---|---|---|
| `Serial.begin(115200)` | Khởi tạo cổng log. PZEM dùng `Serial2` riêng ở 9600 baud. | Có thể đọc log qua USB. Sau khi có cấu hình, bo tự chạy khi không gắn máy tính. |
| `prefs.getString(...)` | Đọc cấu hình đã lưu trong NVS trên flash vào bộ đệm RAM. | Giữ ID qua mất điện. Khi chưa có bản ghi hợp lệ, bo chờ nhập trước khi khởi tạo mạng. |
| `prefs.putString(...)` | Ghi một chuỗi chứa cả ID và MAC, sau đó đọc lại kiểm tra. | Chỉ gọi khi nhập cấu hình hợp lệ. Gửi bản tin 30 giây không kéo theo ghi cấu hình vào flash. |
| `pinMode(22, INPUT)` | GPIO 22 nhận mức logic. Code không bật điện trở kéo lên hoặc xuống nội bộ. | Phù hợp nếu mạch ngoài đã giữ mức ổn định. Nếu chân thả nổi, trạng thái có thể đổi ngoài ý muốn. |
| `SPI.begin(5, 21, 19, 18)` | Chọn chân xung SCK 5, nhận MISO 21, gửi MOSI 19 và chọn chip CS 18. | ESP32 trao đổi lệnh với W5500. Chọn sai chân có thể làm đọc sai trạng thái dù đèn LAN sáng. |

### Phóng to hàm resetW5500() trong [NetworkManager.h](../PzemReconnect/NetworkManager.h)

```cpp
digitalWrite(W5500_CS, HIGH);
digitalWrite(W5500_RESET_PIN, LOW);
delay(100);
digitalWrite(W5500_RESET_PIN, HIGH);
delay(500);
```

```text
Thời gian          0           100 ms                      600 ms
GPIO 18  CS        ──────────────────────────────────────────────
GPIO 17  RESET     ┐           ┌─────────────────────────────────
                   └───────────┘
W5500               giữ reset   khởi động, chờ ổn định
ESP32               chờ 100 ms  chờ 500 ms                 tiếp tục
```

GPIO 18 HIGH bỏ chọn chip trên SPI. GPIO 17 LOW kích hoạt reset nếu chân này nối đúng tới RESET của module. Sau khi nhả reset, kết nối TCP cũ bị mất, thanh ghi mạng cần cấu hình lại. ESP32 đặt `haveLease=false`, `lastLink=Unknown`. ID trong flash vẫn còn.

**Đánh đổi** · Reset có thể giúp chip thoát trạng thái kẹt. Mỗi lần thực hiện ngắt phiên mạng và khiến luồng này chờ khoảng 600 ms. Nếu cáp vẫn rút, code có thể reset W5500 lặp lại sau mỗi khoảng 120 giây OFF. Cáp đứt vẫn cần được xử lý tại chỗ.

Tra cứu · [Sơ đồ chân và thanh ghi W5500](https://docs.wiznet.io/Product/Chip/Ethernet/W5500/datasheet) · [GPIO của ESP32](https://docs.espressif.com/projects/arduino-esp32/en/latest/api/gpio.html) · [NVS và Preferences](https://docs.espressif.com/projects/arduino-esp32/en/latest/api/preferences.html)

## 3. Đọc dòng · từ 25 byte đến chữ running

```cpp
static PZEM004Tv30 pzem(Serial2, RX_PIN, TX_PIN, SENSOR_ADDRESS);
if (digitalRead(CHANGEOVER_PIN) == HIGH) return "changeover";
const float current = pzem.current();
```

1. Lần đầu vào hàm, C++ tạo đối tượng `static`. Hàm khởi tạo mở UART2, RX 25, TX 26. Các lượt sau dùng lại đối tượng này.
2. Nếu GPIO 22 HIGH, `return` kết thúc hàm ngay. Lượt đó không gửi yêu cầu đọc dòng.
3. Khi LOW, `current()` gọi `updateValues()`. Thư viện có thể dùng lại mẫu trong 200 ms. Với chu kỳ khoảng 1 giây, thường phải đọc mới.
4. ESP32 gửi khung 8 byte đến địa chỉ `0x01`, lệnh `0x04`, đọc 10 thanh ghi từ địa chỉ 0. Thư viện chờ khung 25 byte, kiểm tra CRC và độ dài. Cửa sổ chờ nhận là 100 ms.

Ở 9600 baud, cấu hình 8N1 dùng 10 bit cho một byte. Riêng thời gian truyền 8 + 25 byte xấp xỉ **34,4 ms**, chưa tính thời gian thiết bị xử lý. Hạn 100 ms áp dụng cho bước chờ nhận.

### Ví dụ giải mã 350 mA

| Vị trí trong mảng phản hồi, tính từ 0 | Giá trị minh họa | Cách ghép |
|---|---|---|
| `response[5]`, `[6]` | `01 5E` | Phần thấp, 1 × 256 + 94 = 350 |
| `response[7]`, `[8]` | `00 00` | Phần cao, bằng 0 |
| Kết quả | 350 / 1000 | 0,350 A → `running` nếu GPIO 22 LOW |

### Vì sao đúng 100 mA lại có thể thành running?

```cpp
return !isnan(current) && current > RUNNING_THRESHOLD_A ? "running" : "stopped";
```

`current` là `float` 32 bit. Trong `Config.h`, `RUNNING_THRESHOLD_A` có giá trị `0.1` và kiểu `double` 64 bit trong bản biên dịch này. Khi so sánh, C++ mở rộng giá trị đã làm tròn của `current` sang double. Giá trị 0,1 lưu dưới dạng float xấp xỉ **0,10000000149**, lớn hơn hằng double trong biểu thức.

| Giá trị từ PZEM | Code hiện tại `> 0.1` | Nếu dùng ngưỡng `float` bằng `0.1f` |
|---|---|---|
| 99 mA | stopped | stopped |
| 100 mA | **running** | **stopped** |
| 101 mA | running | running |
| Lỗi đọc → NaN | stopped | stopped |

Đã kiểm tra các phép so sánh 99, 100 và 101 mA bằng trình biên dịch ESP32 với cờ C++ của dự án. Đây là kết quả tính toán, chưa bao gồm sai số cảm biến. Đổi hậu tố `f` chỉ giải quyết điểm bằng ngưỡng. Nếu dòng dao động quanh ngưỡng, cần đo mẫu khi máy thực sự chạy và dừng trước khi chọn hai ngưỡng riêng.

**Rủi ro dữ liệu** · Khi thiếu phản hồi hoặc CRC sai, thư viện có thể trả `NaN`. Code in cảnh báo rồi báo `stopped`. Server vẫn có thể trả HTTP 200 cho trạng thái này. Nếu dashboard đỏ dù máy đang chạy, kiểm tra log `[PZEM]` trước khi quy lỗi cho Ethernet.

Tra cứu · [Mã thư viện PZEM, tìm updateValues và receive](https://github.com/mandulaj/PZEM-004T-v30/blob/master/src/PZEM004Tv30.cpp)

## 4. Một lời gọi Ethernet thực sự làm gì?

**Thanh ghi** là vùng lưu giá trị điều khiển hoặc trạng thái trong chip. ESP32 gửi lệnh đọc và ghi qua SPI. Trong thư viện Arduino Ethernet, lớp dùng chung tên `W5100Class` cũng điều khiển W5500.

| Lệnh | Đường đi xuống chip | Điều có thể kết luận |
|---|---|---|
| `Ethernet.linkStatus()` | Đọc bit 0 của `PHYCFGR`, địa chỉ `0x002E` trên W5500 | Link vật lý lên hay xuống |
| `Ethernet.hardwareStatus()` | Đọc loại chip thư viện đã nhận diện và lưu | Chip từng được nhận diện. Cần thêm dấu hiệu để biết SPI còn hoạt động. |
| `Ethernet.localIP()` | Đọc 4 byte `SIPR` từ `0x000F` | IP đang nằm trong chip. DHCP server chưa được hỏi ở bước này. |
| `Ethernet.setLocalIP(IPAddress(0,0,0,0))` | Ghi bốn byte 0 vào `SIPR` | Bỏ địa chỉ trên chip. Lệnh này không gửi DHCP RELEASE cho máy chủ. |
| `Ethernet.begin(mac,...)` | Ghi MAC vào `SHAR`, đưa IP về 0, trao đổi DHCP qua UDP | Thành công thì ghi IP, gateway `GAR` và subnet mask `SUBR` |

### Lần đầu xin IP và lúc gia hạn

```mermaid
sequenceDiagram
    participant E as ESP32 chạy thư viện DHCP
    participant W as W5500
    participant D as DHCP server
    E->>W: Ghi MAC, xóa IP, mở UDP
    W->>D: DISCOVER tìm nơi cấp IP
    D-->>W: OFFER đề nghị địa chỉ
    W->>D: REQUEST xin địa chỉ
    D-->>W: ACK xác nhận và thời hạn
    E->>W: Ghi IP, gateway, subnet mask
    Note over E: maintain kiểm tra bộ đếm thời gian
    E->>W: Khi đến hạn, yêu cầu gia hạn
    W->>D: REQUEST
    D-->>W: ACK nếu được chấp nhận
```

Gọi `maintain()` mỗi lượt không đồng nghĩa với phát gói DHCP mỗi giây. Phần lớn lượt chỉ kiểm tra thời gian trong RAM và trả 0. Đến kỳ, thư viện mới cần trao đổi với máy chủ.

**Đánh đổi của chính bản thử** · Khi gia hạn trả 1 hoặc 3, `scheduleDhcp()` xóa IP rồi chờ 4–20 giây trước khi xin lại. Cách này tránh giữ IP đáng ngờ kéo dài, nhưng có thể làm gián đoạn truyền sớm nếu lần gia hạn đầu thất bại trong lúc lease cũ còn hạn. Muốn giữ IP đến sát lúc hết hạn cần theo dõi được thời hạn thực và phân biệt mất phản hồi với bị từ chối.

Tra cứu · [Ethernet.cpp](https://github.com/arduino-libraries/Ethernet/blob/2.0.2/src/Ethernet.cpp) · [Dhcp.cpp](https://github.com/arduino-libraries/Ethernet/blob/2.0.2/src/Dhcp.cpp) · [Thanh ghi](https://github.com/arduino-libraries/Ethernet/blob/2.0.2/src/utility/w5100.h) · [Quy tắc gia hạn](https://www.rfc-editor.org/rfc/rfc2131.html#section-4.4.5)

## 5. Gửi HTTP · ESP32 chờ ở đâu?

```cpp
http.setHttpResponseTimeout(HTTP_RESPONSE_MS);
int result = http.post(SENSOR_PATH, "application/json", payload);
if (result == HTTP_SUCCESS) result = http.responseStatusCode();
http.stop();
```

| Bước | ESP32 làm gì? | W5500 hoặc server làm gì? |
|---|---|---|
| 1 · `snprintf` | Tạo JSON trong mảng 96 byte. Nếu chuỗi bị cắt, trả lỗi trước khi POST. | Chưa có dữ liệu truyền đi |
| 2 · `post` | Thư viện mở TCP và ghi header, body qua SPI | W5500 mở socket, kết nối tới cổng 5001 và truyền dữ liệu |
| 3 · `HTTP_SUCCESS` | Giá trị 0 cho phép chuyển sang đọc phản hồi | Cần đợi mã HTTP của ứng dụng |
| 4 · `responseStatusCode()` | Đọc dòng đầu phản hồi qua thư viện | Nếu server trả 200, firmware xem lần gửi thành công |
| 5 · `stop()` | Đóng kết nối, đặt lại trạng thái HTTP, kể cả timeout | Socket được giải phóng, lần gửi tới mở kết nối mới |

**Vì sao 5 giây có thể thành lâu hơn?** Mỗi mốc nằm ở một đoạn khác nhau.

| Phần đang chờ | Mốc trong code | Chi tiết |
|---|---|---|
| Mở TCP | 2.500 ms | `EthernetClient` kiểm tra trạng thái socket. `stop()` cũng có thể đợi đóng kết nối. |
| Ghi lệnh SPI | Phụ thuộc thư viện và chip | `execCmdSn()` chờ thanh ghi lệnh `SnCR` về 0. Vòng chờ đó không có timeout riêng. |
| Đọc dòng trạng thái HTTP | 5.000 ms | ArduinoHttpClient 0.6.1 đặt lại mốc chờ khi đọc được ký tự. Phản hồi nhỏ giọt có thể kéo dài tổng thời gian. |
| Thử lại sau lỗi | Khoảng 2–32 giây | Trong khoảng này `reportStatus()` trả về sớm, vòng lặp vẫn có thể kiểm tra mạng. |

Ví dụ trong thư viện Ethernet 2.0.2

```cpp
while (readSnCR(s)) ;
```

Dấu chấm phẩy kết thúc một vòng lặp có thân rỗng. Mỗi lần kiểm tra lại đọc thanh ghi qua SPI. Nếu giá trị cứ khác 0, chương trình chưa quay về `loop()` để tự xử lý. Đây là một vị trí có khả năng kẹt, chưa có log chứng minh thiết bị ở xưởng từng kẹt tại đây.

**Lợi và chi phí** · Đóng socket sau mỗi POST giúp lần sau có kết nối mới. Đổi lại, mỗi lần gửi cần mở lại TCP. Với 252 máy gửi cách nhau 30 giây, trung bình khoảng 8,4 lần gửi/giây nếu phân bố đều, chưa tính đổi trạng thái và gửi lại. Nếu server đã xử lý nhưng phản hồi bị mất, cùng trạng thái có thể tới lần nữa.

Tra cứu · [Lệnh socket W5500](https://github.com/arduino-libraries/Ethernet/blob/2.0.2/src/utility/w5100.cpp) · [TCP và stop](https://github.com/arduino-libraries/Ethernet/blob/2.0.2/src/EthernetClient.cpp) · [ArduinoHttpClient](https://github.com/arduino-libraries/ArduinoHttpClient/blob/master/src/HttpClient.cpp)

## 6. Một giây trong code có thể bỏ sót bao nhiêu?

`lastCheck` được đặt trước khi xử lý mạng. Với lượt mất 4 giây, lần kiểm tra tiếp theo có thể bắt đầu ngay khi lượt cũ xong. Những lần đọc lẽ ra xảy ra trong 4 giây đó không được chạy bù.

Ví dụ giả lập, mỗi cột là một giây. Giả sử một POST giữ luồng thực thi khoảng 4 giây.

```text
Giây                  0       1       2       3       4       5
Máy thực tế           chạy    chạy    dừng    dừng    chạy    chạy
Luồng ESP32           đọc ─────── chờ HTTP ────────── đọc     đọc
Giá trị đã lấy        chạy                            chạy    chạy
```

Máy dừng thật trong khoảng giữa hai lần đọc. Ngay cả khi POST nhận 200, biểu đồ vẫn có thể thiếu lần dừng này.

| Cách chờ | Trong lúc chờ |
|---|---|
| `delay(10)` trong `loop()` | Tác vụ Arduino tạm nghỉ, các tác vụ khác có thể chạy. |
| So `millis()` với `dhcpWait` | Hàm trả về sớm. Bo vẫn kiểm tra link nhưng bỏ qua PZEM trong lúc chờ DHCP. |
| So `millis()` với `httpWait` | Khi mạng sẵn sàng, đã đọc trạng thái trước khi kiểm tra thời gian chờ gửi. |
| Đang trong `Ethernet.begin()` hoặc đọc phản hồi HTTP | Tác vụ hiện tại chờ thư viện trả về. Các tác vụ khác chạy được tùy cách thư viện chờ. |

## 7. Reset cái gì, mất cái gì?

```cpp
timerArgs.callback = [](void *) { esp_restart(); };
ESP_ERROR_CHECK(esp_timer_start_once(loopTimer, LOOP_TIMEOUT_US));
// Trong loop(), sau khi qua bước kiểm tra thời gian
ESP_ERROR_CHECK(esp_timer_restart(loopTimer, LOOP_TIMEOUT_US));
```

`90 000 000 µs = 90 giây`. `[]` khai báo hàm gọi lại không giữ biến bên ngoài. Mỗi lượt gọi `esp_timer_restart()` trong `loop()`, hạn mới được tính từ lần đặt lại. Nếu lệnh timer báo lỗi, `ESP_ERROR_CHECK` còn có thể đi vào xử lý lỗi hệ thống trước khi hết 90 giây.

| Hành động | Tác động lên phần cứng và dữ liệu | Khi nào có ích? |
|---|---|---|
| `http.stop()` | Đóng phiên TCP, giữ IP và trạng thái trong RAM | Kết thúc một lần gửi |
| `scheduleDhcp()` | Ghi IP 0 vào W5500, giữ cấu hình ID/MAC | Cần xin lại địa chỉ |
| `resetW5500()` | Đặt lại chip mạng ngoài, ESP32 tiếp tục chạy | Chip không phản hồi hoặc link OFF kéo dài |
| `esp_restart()` | ESP32 chạy lại chương trình, biến tạm được khởi tạo lại. Sau bước cấu hình, `setup()` tự reset W5500 qua GPIO 17. | Vòng lặp bị kẹt nhưng tác vụ timer còn chạy |
| Ngắt nguồn toàn bộ bo | Cả ESP32 và W5500 khởi động lại nếu cùng mất nguồn. Cấu hình NVS đã lưu vẫn còn. | Có thể phục hồi tạm thời, đồng thời làm mất trạng thái lỗi trong RAM |

**Giới hạn của bộ hẹn giờ phần mềm** · Khi server ngừng hoạt động nhưng vòng lặp vẫn quay, timer liên tục được đặt lại. Nếu hệ thống treo đến mức tác vụ timer không chạy được, callback có thể không thực thi. Log reset do phần mềm cũng chưa xác định được dòng nào bị kẹt.

Tra cứu · [ESP Timer và tác vụ callback](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/system/esp_timer.html) · [esp_restart và nguyên nhân reset](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/system/misc_system_api.html)

## 8. Nếu thay cách viết thì được gì, mất gì?

Đây là phương án để cân nhắc khi có số liệu đo. Firmware hiện tại vẫn chạy theo các bước bên trên.

| Mục tiêu | Thay đổi có thể thử | Lợi ích | Chi phí hoặc rủi ro |
|---|---|---|---|
| Đúng quy tắc trên 100 mA | So sánh với `0.1f` | Xử lý nhất quán điểm bằng ngưỡng | Có thể đổi trạng thái của máy đang đo đúng 100 mA |
| Giảm nhấp nháy quanh ngưỡng | Dùng ngưỡng bật cao hơn ngưỡng tắt | Hạn chế đổi trạng thái vì nhiễu | Cần đo để chọn ngưỡng, có thể phát hiện chậm |
| Tránh ghi sai giờ dừng | Tách lỗi cảm biến khỏi `stopped` | Phân biệt mất phép đo với dừng thật | Cần thống nhất API, lưu lịch sử và cách hiển thị trước khi thêm trạng thái mới |
| Ghi được lần dừng khi server chậm | Tách tác vụ đọc và gửi, xếp hàng sự kiện có thời điểm | Giảm mất mẫu khi chờ mạng | Tốn RAM, cần quy tắc khi hàng đợi đầy và server hỗ trợ giờ sự kiện |
| Biết chính xác bo kẹt ở đâu | Ghi mốc vào và ra quanh DHCP, đọc PZEM, POST, nhận phản hồi | Xác định bước chậm qua thời gian đo | Log dày có thể ảnh hưởng thời gian chạy. Tránh ghi flash mỗi vòng. |

### Ba bài thử trên bo dự phòng

| Thử nghiệm | Dự đoán trước khi thử | Dấu hiệu cần ghi |
|---|---|---|
| Khởi động khi chưa cắm LAN, sau đó cắm lại | Bo chờ link rồi mới xin DHCP | Giờ `ON`, `DHCP OK`, HTTP 200 và lần cập nhật trên server |
| Dùng thiết bị mô phỏng PZEM cho 99, 100, 101 mA, GPIO 22 LOW | stopped, running, running với bản hiện tại | Đối chiếu trạng thái nhận được với bảng ở mục 3 |
| Dùng server thử trả HTTP 503 liên tiếp | Tăng khoảng chờ HTTP, không tăng bộ đếm lỗi mở TCP | So các dòng `result=503`, kiểm tra không có log 6 lỗi TCP do 503 |

[Quay lại chương 05](05-doc-ma-nguon.md) · [Mục lục](../README.md)
