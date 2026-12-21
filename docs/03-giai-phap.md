[← Sự cố](02-su-co.md) · [Mục lục](../README.md) · **03 / 06** · [Vận hành →](04-van-hanh.md)

# Bản mới phục hồi kết nối như thế nào?

**Phần thay đổi nằm trên ESP32.** Bo vẫn đọc PZEM, truyền qua W5500 và gửi cùng định dạng JSON đến `POST /sensor`. Server và dashboard dùng giao diện cũ. Bản này đang chờ thử trên thiết bị thật.

## 1. Từ lúc bật nguồn đến khi server nhận bản tin

```mermaid
flowchart TD
    A["Bật nguồn"] --> B{"Đã lưu ID và MAC hợp lệ?"}
    B -->|Chưa| C["Chờ nhập qua USB và lưu flash"]
    B -->|Có| D["Mở cửa sổ EDIT 5 giây"]
    C --> E["Khởi tạo SPI và reset W5500"]
    D -->|Giữ cấu hình| E
    D -->|EDIT| C
    E --> F{"Có link LAN?"}
    F -->|Chưa| G["Chờ link, kiểm tra W5500"]
    G --> F
    F -->|Link vừa lên| H["Chờ ngẫu nhiên 1–30 giây"]
    H --> I{"Xin IP thành công?"}
    I -->|Chưa| J["Tăng thời gian chờ rồi thử lại"]
    J --> I
    I -->|Có| K["Đọc trạng thái và gửi ngay"]
    K --> L{"Kiểm tra mạng mỗi vòng"}
    L -->|Mất link| F
    L -->|Mất IP hoặc gia hạn lỗi| M["Xóa IP cũ và hẹn xin lại"]
    M --> I
    L -->|Mạng sẵn sàng| N["Đọc máy, gửi khi đổi hoặc đến kỳ"]
    N --> L
```

Các bộ chờ ngẫu nhiên để giảm số yêu cầu cùng lúc khi cả xưởng có điện trở lại. Vòng kiểm tra chạy khoảng mỗi giây khi các thao tác mạng hoàn thành nhanh.

## 2. So sánh trước và sau

| Tình huống | Firmware ban đầu | Bản thử |
|---|---|---|
| Nạp nhiều bo | Sửa ID và MAC trong code | Một firmware, mỗi bo lưu cặp ID và MAC riêng |
| Switch lên sau ESP32 | Xin DHCP sau thời gian chờ ban đầu | Đợi link lên rồi mới bắt đầu đếm thời gian chờ |
| Link trở lại khi còn IP cũ | Có thể tiếp tục dùng IP cũ | Khi phát hiện link trở lại, xóa IP cũ và xin lại |
| Lease đến kỳ | Thiếu gọi hàm gia hạn | Gọi `Ethernet.maintain()` khi có lease và link |
| Gửi trạng thái mới thất bại | Có thể thử lại mỗi giây | Đóng kết nối, chờ tăng dần, gửi trạng thái mới nhất |
| Server trả lỗi 4xx hoặc 5xx | Chưa tách cách xử lý | Thử lại HTTP, giữ cấu hình IP |
| Vòng lặp treo | Chưa có bộ hẹn giờ riêng | Hẹn khởi động lại sau 90 giây nếu tác vụ hẹn giờ còn chạy |

## 3. Ba ví dụ để đọc log

| Ví dụ | Dấu hiệu | Bo xử lý |
|---|---|---|
| Rút cáp rồi cắm lại | `[LINK] OFF` → `ON` | Chờ 1–30 giây → xin DHCP → gửi trạng thái hiện tại |
| DHCP không trả lời | `[DHCP] failed` | Khoảng chờ tăng từ 4–8 giây lên 8–16, 16–32, tối đa khoảng 32–64 giây giữa các lần thử |
| Không mở được kết nối đến server | `[HTTP] ... result=-1` | Sau 6 lần liên tiếp, hẹn xin lại IP một lần trong chuỗi lỗi đó. Nếu server vẫn lỗi, tiếp tục thử HTTP. |

Thời gian trên là **khoảng chờ**, còn có thời gian thực hiện yêu cầu. Khi gửi thất bại, thời gian chờ HTTP tăng từ khoảng 2–4 giây đến 16–32 giây.

| Cơ chế | Mốc cài đặt | Vị trí trong mã nguồn |
|---|---|---|
| Reset W5500 | Không nhận diện được chip 15 giây, hoặc link OFF liên tục 120 giây | `linkReady()` trong [NetworkManager.h](../PzemReconnect/NetworkManager.h) |
| Xin DHCP | Tham số tổng 12 giây, chờ mỗi phản hồi 3 giây | `Ethernet.begin()` |
| Mở TCP / đợi HTTP | 2,5 giây / 5 giây | `setup()`, `sendStatus()` |
| Bản tin định kỳ | 30 giây sau lần gửi thành công nếu trạng thái giữ nguyên | `reportStatus()` |
| Phát hiện treo | 90 giây kể từ lần vòng lặp đặt lại hẹn giờ | `loop()` |

## 4. Phạm vi của giải pháp

- Mất mạng kéo dài có thể làm mất các lần đổi trạng thái ở giữa. Khi kết nối lại, bo báo trạng thái mới nhất.
- Nếu dải DHCP đã đầy, bo tiếp tục chờ và thử lại. IT cần kiểm tra số địa chỉ trống.
- Nếu cần IP ổn định, IT có thể dành riêng IP theo MAC (DHCP reservation). Thiết bị vẫn cần gia hạn.
- Tách VLAN chỉ là phương án hạ tầng để IT đánh giá sau khi biết mạng hiện tại. Nếu tách, cần bảo đảm IoT vẫn tới được `192.168.100.10:5001`.

Đọc thêm · [Cách Arduino Ethernet xử lý gia hạn](https://github.com/arduino-libraries/Ethernet/blob/2.0.2/src/Ethernet.cpp#L118-L149) · [Lưu cấu hình ESP32 bằng Preferences](https://docs.espressif.com/projects/arduino-esp32/en/latest/api/preferences.html)

[Tiếp theo → Cách kiểm tra trên máy tính và nạp thử](04-van-hanh.md)
