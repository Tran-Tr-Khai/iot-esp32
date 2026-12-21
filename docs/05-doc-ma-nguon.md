[← Vận hành](04-van-hanh.md) · [Mục lục](../README.md) · **05 / 06** · [Phần cứng →](06-tu-code-den-phan-cung.md)

# Đọc firmware qua một lần gửi dữ liệu

Mở [PzemReconnect.ino](../PzemReconnect/PzemReconnect.ino) cạnh tài liệu này. Bắt đầu từ `loop()`. Khi cần xem thời gian chờ, mở [Config.h](../PzemReconnect/Config.h).

## 1. Ba bước trong loop()

```cpp
const bool connected = networkReady();
Sample sample;
if (!xQueuePeek(latest, &sample, 0)) return;
// ...
if (connected && sample.state) reportStatus(sample.state);
```

| Thứ tự | Hàm | Câu hỏi |
|---|---|---|
| 1 | `networkReady()` | Đường LAN và IP đã sẵn sàng chưa? Nếu mất mạng, tiếp tục ghi nhận thay đổi. |
| 2 | `machineStatus()` | Máy đang chạy, dừng hay chuyển đổi? |
| 3 | `reportStatus()` | Cần gửi ngay hay chờ? Nếu cần gửi, gọi `sendStatus()`. |

**Điểm cần nhớ khi xem lịch sử máy** · Tác vụ sampleTask đọc PZEM độc lập cả khi chờ DHCP. Khi đã có IP nhưng đang chờ thử lại HTTP, bo vẫn đọc trạng thái và chỉ gửi giá trị mới nhất khi đến hạn.

```mermaid
flowchart TD
    A["setup() chạy một lần"] --> B["loop() kiểm tra thời gian"]
    B -->|Chưa đủ 1 giây| B
    B -->|Đến lượt| C["Đặt lại hẹn giờ 90 giây"]
    C --> D{"networkReady()"}
    D -->|false| Q[Ghi sự kiện chờ đồng bộ] --> B
    D -->|true| E["Lấy mẫu mới nhất từ sampleTask"]
    E -->|NaN| B
    E -->|Có trạng thái| F{"reportStatus() cần gửi?"}
    F -->|Chờ| B
    F -->|Gửi| G["sendStatus() trả mã kết quả"]
    G -->|200| H["Ghi nhớ trạng thái đã nhận"]
    G -->|Lỗi| I["Đặt lịch thử lại"]
    H --> B
    I --> B
```

## 2. Từ lúc cấp điện, bo nhớ gì?

`setup()` gọi `configureIdentity()` trong [Identity.h](../PzemReconnect/Identity.h). Ví dụ dưới đây dùng cấu hình của máy #4.

```text
PZEM0004 02:00:00:04:00:01
└─ ID ─┘ └────── MAC ─────┘
```

| Biến hoặc nơi lưu | Cách đọc code | Sau khi mất điện |
|---|---|---|
| `Preferences` | Vùng lưu `pzem-net`, khóa `identity`, chứa cả dòng cấu hình | Còn trên flash nếu chưa xóa |
| `SENSOR_ID[9]` | 8 ký tự và 1 byte đánh dấu cuối chuỗi | Đọc lại từ flash |
| `mac[6]` | 6 cặp số hex chuyển thành 6 byte | Đọc lại từ flash |
| `haveLease`, `lastAccepted`, bộ đếm lỗi | Trạng thái tạm trong RAM | Khởi tạo lại, xin IP và gửi lại |

`parseIdentity()` kiểm tra ID từ 0001 đến 0252, dấu phân cách và MAC hợp lệ. Hàm loại MAC toàn số 0 và địa chỉ nhóm. Việc kiểm tra trùng ID hoặc MAC giữa các bo cần danh sách đối chiếu toàn hệ thống.

**Vì sao bo mới có thể đứng ở dòng [CONFIG]?** Khi thiếu cấu hình hợp lệ, hàm chờ nhập qua Serial. Bộ hẹn giờ 90 giây và W5500 chỉ khởi tạo sau khi hàm này hoàn tất.

## 3. Mạng có ba mức sẵn sàng

Trong `.ino`, `networkReady()` gọi `network.update(mac)` trong [NetworkManager.h](../PzemReconnect/NetworkManager.h). Hàm `linkReady()` kiểm tra kết nối vật lý. Nếu có IP đã cấp, `maintainLease()` xử lý gia hạn. Nếu chưa có, `requestLease()` chờ đến hạn xin IP. Khi vừa được cấp IP, `.ino` đặt `sendPending = true` để gửi ngay.

| Mức | Code kiểm tra | Ví dụ khi lỗi |
|---|---|---|
| Cổng LAN | `Ethernet.linkStatus()` và loại chip | Cáp rút, switch chưa bật, SPI lỗi |
| Địa chỉ IP | `haveLease`, `usableIP()`, `Ethernet.maintain()` | Có đèn LAN nhưng DHCP chưa cấp IP |
| Dịch vụ nhận dữ liệu | `http.post()` và `responseStatusCode()` | Có IP nhưng dịch vụ cổng 5001 đang dừng |

`haveLease` ghi lại kết quả xin IP của firmware. `usableIP()` chỉ loại hai giá trị `0.0.0.0` và `255.255.255.255`. Cả hai điều kiện đều có thể đúng khi một thiết bị khác cũng dùng IP đó.

### Theo dấu một lần rút và cắm lại cáp

| Sự kiện | Biến thay đổi | Hành động tiếp theo |
|---|---|---|
| Đang gửi bình thường | `lastLink = LinkON`, `haveLease = true` | Kiểm tra gia hạn |
| Phát hiện cáp rút | `lastLink = LinkOFF`, `haveLease = false` | Tạm ngừng gửi |
| Phát hiện link trở lại | `scheduleDhcp()` ghi IP 0, lưu `dhcpStart` và `dhcpWait` | Chờ ngẫu nhiên 1–30 giây |
| Đến hạn | `Ethernet.begin(mac, ...)` | Thất bại thì hẹn lại, thành công thì ghi IP vào log |
| Có IP mới | `haveLease = true`, `sendPending = true`, `httpWait = 0` | Gửi ngay cả khi máy vẫn ở trạng thái cũ |

Khi link vẫn ON, lệnh `Ethernet.maintain()` kiểm tra thời hạn. Mã 0 nghĩa là chưa có việc. Mã 2 hoặc 4 là thành công. Mã 1 hoặc 3 khiến bản này chủ động xóa IP và chờ 4–20 giây trước khi xin lại. Vì thế một lần gia hạn lỗi có thể làm gián đoạn gửi ngay cả khi thời hạn cũ vẫn còn.

## 4. Khi nào một lần đọc trở thành bản tin?

`machineStatus()` ưu tiên GPIO 22 HIGH → `changeover`. Nếu chân LOW, hàm đọc dòng điện. Điều kiện `current > RUNNING_THRESHOLD_A` đúng thì báo `running`, còn lại báo `stopped`. Mẫu 100 mA có thể thỏa điều kiện do [cách làm tròn ở chương 06](06-tu-code-den-phan-cung.md). Khi gặp `NaN`, hàm trả về `nullptr` nên vòng lặp bỏ qua gửi.

Hai điều kiện đầu của `reportStatus()` có thể kết thúc hàm sớm.

```cpp
if (httpWait && millis() - lastAttempt < httpWait) return;
if (!sendPending && strcmp(lastAccepted, state) == 0 &&
    millis() - lastAttempt < HEARTBEAT_MS) return;
```

| Biểu thức | Nghĩa thực tế |
|---|---|
| `millis() - lastAttempt` | Số mili giây từ khi lần gửi trước kết thúc |
| `httpWait` | Khoảng phải chờ sau lỗi. Điều kiện đầu được ưu tiên kể cả khi máy vừa đổi trạng thái. |
| `!sendPending` | Không còn lần gửi nào cần thử lại |
| `strcmp(lastAccepted, state) == 0` | Nội dung hai chuỗi giống nhau |
| `HEARTBEAT_MS` | 30.000 ms. Đến hạn thì gửi lại để server biết bo vẫn hoạt động. |

### Ví dụ giả lập · Máy #4, thời gian tính từ lần gửi thành công

Giả sử lần lỗi có thời gian chờ 3 giây và các yêu cầu trả lời gần như ngay lập tức.

| Giây | Trạng thái đọc được | Kết quả | `lastAccepted` | `sendPending` |
|---:|---|---|---|---|
| 0 | running | HTTP 200 | running | false |
| 5 | running | Chưa đủ 30 giây | running | false |
| 8 | stopped | Gửi ngay, HTTP 503 | running | true |
| 9 | running | Đang chờ thử lại | running | true |
| 11 | running | Gửi lại, HTTP 200 | running | false |
| 41 | running | Gửi định kỳ | running | false |

**Vì sao giây 11 vẫn gửi dù hai trạng thái giống nhau?** Vì `sendPending` còn bằng `true`. Server nhận trạng thái hiện tại. Đợt dừng ngắn ở giây 8 có thể mất khỏi lịch sử.

## 5. Lỗi nào dẫn đến xin IP mới hoặc khởi động lại?

`sendStatus()` tạo JSON, gọi POST, đọc mã phản hồi khi mở yêu cầu thành công rồi đóng kết nối. `reportStatus()` quyết định bước tiếp theo.

| Kết quả | Thay đổi trong code |
|---|---|
| HTTP 200 | Cập nhật `lastAccepted`, xóa cờ chờ gửi và đặt lại thời gian chờ |
| -1 · không mở được TCP | Tăng `connectFailures`. Lần thứ 6 liên tiếp hẹn xin lại DHCP sau 4–30 giây. |
| -3 · quá hạn hoặc HTTP 4xx/5xx | Đưa `connectFailures` về 0 và hẹn thử HTTP, giữ IP |
| W5500 không nhận diện được 15 giây hoặc link OFF 120 giây | `resetW5500()` kéo GPIO 17 xuống 100 ms rồi chờ 500 ms sau khi nhả |
| Vòng lặp không đặt lại hẹn giờ trong 90 giây | Tác vụ hẹn giờ gọi `esp_restart()` nếu tác vụ đó vẫn chạy |

Bộ đếm TCP dừng ở 6 để hạn chế việc cả xưởng liên tục xin lại DHCP khi server ngừng hoạt động. Kết quả khác -1 hoặc thay đổi link sẽ xóa bộ đếm. Mất server kéo dài vẫn có thể để vòng lặp chạy đều nên bo không tự restart chỉ vì server offline.

## 6. Ba chi tiết C++ giúp đọc phần thời gian

| Dòng code | Cách hiểu |
|---|---|
| `static uint32_t lastCheck = 0;` | Biến cục bộ giữ giá trị qua nhiều lần gọi `loop()`. |
| `millis() - lastCheck < CHECK_INTERVAL_MS` | Phép trừ số nguyên không dấu tính thời gian đã trôi qua, kể cả lúc bộ đếm quay về 0. Lệnh mạng đang chờ có thể kéo dài chu kỳ quá một giây. |
| `retryDelay(uint32_t &base, ...)` | Dấu `&` cho phép hàm thay đổi biến gốc. Sau lỗi HTTP, khoảng chờ tăng lần lượt 2–4, 4–8, 8–16, rồi 16–32 giây. DHCP dùng biến riêng. |

## Tự kiểm tra khi đọc source

| Câu hỏi | Hàm nên mở | Kết quả cần tìm |
|---|---|---|
| Đèn LAN sáng mà chưa có IP, PZEM có được đọc không? | `loop()` | Có, trong sampleTask. |
| Server trả 503 sáu lần có xin lại IP không? | `reportStatus()` | Không. Chỉ lỗi mở TCP -1 mới tăng bộ đếm này. |
| Rút cáp rồi cắm lại, máy vẫn chạy, có phải đợi đủ 30 giây sau khi nhận IP? | `networkReady()` | Không. Nhận IP thành công sẽ đặt cờ gửi ngay. |

[Quay về mục lục](../README.md) · [Mở source chính](../PzemReconnect/PzemReconnect.ino) · [Mở phần cấu hình](../PzemReconnect/Identity.h)
