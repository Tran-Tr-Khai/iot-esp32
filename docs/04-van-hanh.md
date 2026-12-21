[← Giải pháp](03-giai-phap.md) · [Mục lục](../README.md) · **04 / 06** · [Đọc mã nguồn →](05-doc-ma-nguon.md)

# Khi một máy chuyển xám

## 1. Tra từ máy tính trước khi xuống xưởng

1. Mở [dữ liệu máy trên mạng nhà máy](http://192.168.100.10:5001/machine_data).
2. Nhấn Ctrl+F. Ví dụ, máy #7 tìm `PZEM0007`. Ghi ID, line, IP và giờ gửi cuối trước khi rút nguồn.
3. Tải lại sau 60 giây, so `update_time` của máy đó và một máy khác cùng chuyền.

| Trường | Cách đọc |
|---|---|
| `current_time` | Giờ server khi trả dữ liệu |
| `update_time` | Lần cuối server nhận bản tin từ ID này |
| `saved_time` | Thời điểm lưu lịch sử, có thể khác giờ nhận cuối |
| `ip` | IP nguồn gần nhất. Có thể còn lưu sau khi bo mất kết nối. |
| `status` | Trạng thái server đang ghi nhận |

Giờ kết thúc bằng `Z` là UTC. Cộng 7 giờ để ra giờ Việt Nam. Ví dụ `2026-12-20T21:07:06Z` là **04:07:06 ngày 21/12**.

```mermaid
flowchart TD
    A["Máy báo xám"] --> B{"Mở được /machine_data?"}
    B -->|Không| C["Kiểm tra đường tới server và dịch vụ cổng 5001"]
    B -->|Có| D{"Giờ gửi cuối có tăng?"}
    D -->|Có| E["So ID và trạng thái, kiểm tra dashboard và WebSocket"]
    D -->|Chưa| F{"Quá 5 phút từ lần gửi cuối?"}
    F -->|Chưa| G["Theo dõi thêm các kỳ gửi"]
    F -->|Có| H{"Nhiều máy rớt cùng phút?"}
    H -->|Có| I["Đối chiếu switch, uplink và log server"]
    H -->|Chỉ một máy| J["Xem đèn nguồn, cáp, cổng LAN và log của bo"]
```

Nếu IP trống, ghi lại ID, line và thời điểm. Khi cần IT tra DHCP, dùng MAC từ hồ sơ nạp của bộ đó. Mở Serial Monitor có thể làm bo reset, nên lưu dữ liệu server trước.

## 2. Đọc log tại bo

| Log bản mới | Ý nghĩa và việc cần làm |
|---|---|
| `BROWNOUT` lặp lại | Kiểm tra nguồn cấp của bộ đó |
| `[W5500] no response` | Kiểm tra nguồn W5500, dây SPI và chân reset |
| `[LINK] OFF` | Kiểm tra cáp và cổng switch |
| Link ON, `[DHCP] failed` | Nhờ IT kiểm tra IP còn trống và phản hồi DHCP |
| `maintain=1` hoặc `3` | Gia hạn hoặc xin cấp lại thất bại. Theo dõi lần `[DHCP] OK` tiếp theo. |
| `maintain=2` hoặc `4` | DHCP gia hạn hoặc cấp lại thành công |
| `result=-1` / `-3` | Mở TCP thất bại / chờ phản hồi quá hạn |
| HTTP 4xx / 5xx | Kiểm tra ID và nội dung gửi / kiểm tra log dịch vụ |
| HTTP 200 | Đối chiếu `update_time` đúng ID |
| `NaN 3/3, reporting paused` | Kiểm tra PZEM và đường UART khi máy thực tế vẫn chạy |

Với code cũ, dòng `Check connect: 0.0.0.0, 1` nghĩa là có link nhưng IP trống. Giá trị cuối 0 là chưa xác định link, 2 là mất link.

**Mẫu gửi IT**

> Lúc ___ ngày ___, máy #___ ở Line ___ ngừng gửi. IP cuối ___, MAC ___, các máy rớt cùng phút ___. Nhờ kiểm tra dải DHCP của các máy này, thời hạn cấp, số IP còn trống lúc lỗi, lịch cấp IP cho MAC khác và log cổng switch tương ứng.

## 3. Nạp bản thử

| Thành phần | Cấu hình đã biên dịch |
|---|---|
| Bo và core | ESP32 Dev Module · ESP32 3.2.0 |
| Thư viện | Ethernet 2.0.2 · ArduinoHttpClient 0.6.1 · PZEM004Tv30 1.2.1 |
| PZEM | RX 25, TX 26, địa chỉ `0x01` |
| W5500 | MISO 21, MOSI 19, SCK 5, CS 18, RESET 17 |
| Tín hiệu chuyển đổi | GPIO 22, mức HIGH |

1. Lưu phiên bản cũ và cặp ID/MAC từng bo để có thể nạp lại. Đối chiếu danh sách tránh trùng giữa các bộ.
2. Mở [PzemReconnect.ino](../PzemReconnect/PzemReconnect.ino) trong Arduino IDE. Đặt cả ba file `Config.h`, `Identity.h` và `NetworkManager.h` cùng thư mục với file `.ino`. Chọn đúng board, COM và Upload.
3. Mở Serial Monitor, 115200 baud, chọn Newline. Bo chưa có cấu hình sẽ chờ nhập. Ví dụ sau **chỉ dành cho máy #4 trong code gốc**.

```text
PZEM0004 02:00:00:04:00:01
```

4. Kiểm tra `[CONFIG] saved` → `[BOOT]` → `[DHCP] OK` → `result=200`. Kiểm tra ID tương ứng trên server.
5. Khởi động lại để xác nhận bo nhớ cấu hình. Muốn sửa, nhấn EN rồi gửi `EDIT` trong 5 giây sau dòng `[CONFIG]`. Xóa toàn bộ flash sẽ mất cấu hình.

## 4. Quyết định có nạp tiếp hay không

Bản thử đã qua 11 nhóm kiểm thử mô phỏng trên máy tính, gồm 24 giờ giả lập. Các lần thử dưới đây cần thực hiện trên phần cứng.

| Đợt đề xuất | Kiểm tra | Điều kiện để tiếp tục |
|---|---|---|
| 5 bộ trong 48 giờ | Chọn vài chuyền, giữ máy cùng chuyền chạy bản cũ để so sánh | ID đúng, tự lên sau cấp điện và cắm lại LAN, không cần rút nguồn để khôi phục |
| Thêm 20 bộ trong 48 giờ | Đối chiếu thời gian rớt và log gia hạn | Có lần gia hạn thành công, số phút offline mỗi máy giảm so với trước |
| 227 bộ còn lại | Nạp từng chuyền, kiểm tra lại từng ID | Mỗi bo gửi đúng máy, ghi nhận và xử lý các ngoại lệ |

Nếu chưa trải qua một kỳ gia hạn, kéo dài theo dõi. Khi so sánh, ghi riêng khoảng mất dữ liệu do server gián đoạn. Dùng giờ nhận thực tế để đo, tránh suy ra thời lượng từ nền trống của timeline.

| Ngày / giờ | ID · Line | Bản cũ / mới | IP cuối | Phút offline | Tự phục hồi? | Log |
|---|---|---|---|---:|---|---|
| … | … | … | … | … | … | … |

[Tra mã HTTP](https://developer.mozilla.org/en-US/docs/Web/HTTP/Reference/Status) · [Quay về mục lục](../README.md)
