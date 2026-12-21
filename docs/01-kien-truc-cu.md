[Mục lục](../README.md) · **01 / 06** · [Tiếp theo → Sự cố](02-su-co.md)

# Hệ thống ban đầu hoạt động thế nào?

## 1. Theo một bản tin từ máy #4

```mermaid
flowchart LR
    P["PZEM đo dòng"] -->|UART| E["ESP32 quyết định trạng thái"]
    C["Tín hiệu chuyển đổi"] -->|GPIO 22| E
    E -->|SPI| W["W5500"]
    W -->|Cáp LAN| L["Mạng nhà máy"]
    L <-->|Xin và cấp IP| D["DHCP"]
    L -->|"POST /sensor"| S["Server 192.168.100.10:5001"]
    S -->|Cập nhật trực tiếp| B["Dashboard"]
    S -->|Ghi lịch sử| DB[(PostgreSQL)]
    DB --> T["Biểu đồ theo ngày"]
```

Sơ đồ mô tả đường đi của dữ liệu theo code. Số switch, cách chia VLAN và vị trí máy chủ DHCP của IoT cần đối chiếu với IT.

| Bo đọc được gì? | Trạng thái gửi đi |
|---|---|
| GPIO 22 ở mức HIGH | `changeover` · ưu tiên cao nhất |
| GPIO 22 LOW, `current > 0.1` đúng | `running`, kể cả mẫu 100 mA do cách làm tròn [ở chương 06](06-tu-code-den-phan-cung.md) |
| GPIO 22 LOW, dòng hợp lệ dưới 100 mA | `stopped` |
| GPIO 22 LOW, đọc dòng bị lỗi `NaN` | Cũng báo `stopped`, cần kiểm tra cảm biến nếu máy thực tế vẫn chạy |

Ví dụ khi máy #4 chạy, ESP32 gửi đến `http://192.168.100.10:5001/sensor`

```json
{"sensor_id":"PZEM0004","status":"running"}
```

Server lấy IP nguồn từ kết nối và ghi giờ nhận vào `update_time`. Bo gửi lại mỗi 30 giây để báo vẫn hoạt động, kể cả khi máy đang dừng. Server có thể đánh dấu `disconnected` khi quá 5 phút chưa nhận bản tin.

## 2. Một máy có ba loại địa chỉ và mã nhận diện

| Tên | Ví dụ | Dùng khi nào? |
|---|---|---|
| ID máy | `PZEM0004` | Tìm máy #4 trong dữ liệu server |
| MAC Ethernet | `02:00:00:04:00:01` | Nhận diện card mạng của bộ #4 trên LAN và đối chiếu với IT |
| IP nguồn | `192.168.31.84` | Địa chỉ server thấy ở lần gửi gần nhất của #4 lúc khảo sát. Có thể thay đổi. |

**DHCP** cấp địa chỉ IP cho thiết bị trong một thời hạn gọi là **lease**. Mỗi lần cấp có thời điểm cần gia hạn. **Switch** nối các cổng LAN trong xưởng. **Gateway** chuyển dữ liệu sang mạng khác khi cần.

## 3. Code cũ xử lý mất mạng ra sao?

```mermaid
flowchart TD
    A["Cấp nguồn và reset W5500"] --> B["Chờ ngẫu nhiên dưới 30 giây"]
    B --> C["Xin IP qua DHCP"]
    C --> D["Đọc trạng thái mỗi giây"]
    D --> E["Gửi khi thay đổi hoặc đến kỳ 30 giây"]
    E --> F{"Đến kỳ kiểm tra mạng 30 giây?"}
    F -->|Chưa| D
    F -->|Rồi| G{"IP bằng 0.0.0.0?"}
    G -->|Còn IP| D
    G -->|IP trống| H{"Trạng thái link"}
    H -->|ON| C
    H -->|Unknown| I["Reset W5500"]
    I --> C
    H -->|OFF| D
```

**Điểm dễ mắc kẹt** · Đèn LAN sáng cho thấy có liên kết vật lý. W5500 vẫn có thể giữ IP cũ dù quyền dùng địa chỉ đã hết hạn. Code cũ thiếu lệnh gia hạn và chỉ xin lại khi thấy IP trống. Việc gửi HTTP thất bại cũng chưa kích hoạt xin IP mới.

| Dấu hiệu | Điều có thể kết luận |
|---|---|
| Đèn LAN sáng | Có tín hiệu liên kết ở cổng mạng |
| Có IP | Bo đã có địa chỉ, cần kiểm tra thời hạn DHCP |
| HTTP 200 | Server đã trả lời thành công cho lần gửi đó |
| `update_time` tiếp tục tăng | Server đang nhận bản tin cho ID này |

Đọc thêm · [DHCP cơ bản](https://learn.microsoft.com/en-us/windows-server/networking/technologies/dhcp/dhcp-top) · [Quá trình gia hạn IP](https://www.rfc-editor.org/rfc/rfc2131.html#section-4.4.5)

[Tiếp theo → Đối chiếu với dữ liệu thực tế](02-su-co.md)
