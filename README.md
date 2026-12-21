# Giám sát 252 máy · ESP32 + W5500

Mỗi máy có một bộ IoT báo trạng thái khi máy thay đổi và định kỳ 30 giây. Khi server mất bản tin quá 5 phút, dashboard có thể chuyển máy sang màu xám.

**Trạng thái dự án** · Bản firmware mới đã biên dịch và chạy mô phỏng. Hiệu quả phục hồi trên mạng nhà máy cần được kiểm chứng bằng đợt nạp thử.

## Đọc theo thứ tự

| Tài liệu | Câu hỏi cần trả lời |
|---|---|
| [01 · Kiến trúc ban đầu](docs/01-kien-truc-cu.md) | Tín hiệu từ máy đi đâu? Vì sao đèn LAN sáng mà máy vẫn xám? |
| [02 · Phân tích sự cố](docs/02-su-co.md) | Trong 252 bộ có bao nhiêu bộ rớt? Có đủ bằng chứng trùng IP chưa? |
| [03 · Thiết kế firmware mới](docs/03-giai-phap.md) | Khi cáp, DHCP hoặc server gặp lỗi, bo tự xử lý thế nào? |
| [04 · Vận hành và nạp thử](docs/04-van-hanh.md) | Tra máy theo ID, đọc log, nạp và đánh giá trước khi triển khai rộng. |
| [05 · Đọc sâu mã nguồn](docs/05-doc-ma-nguon.md) | Theo một lần gửi từ `loop()` đến HTTP 200, xem từng biến đổi ra sao khi có lỗi. |
| [06 · Từ code đến phần cứng](docs/06-tu-code-den-phan-cung.md) | GPIO, UART, SPI, RAM và flash thay đổi thế nào? Lệnh nào có thể chặn vòng lặp? |
| [07 · Từ tín hiệu đến màu dashboard](docs/07-trang-thai.md) | Khi nào bo gửi, server lưu và máy chuyển xám? |

**Muốn hiểu code?** Đọc 01 → 03 → 05 → 06. Mở song song file `.ino` và tài liệu để lần từ từng hàm xuống thư viện và phần cứng.

**Đang có máy báo xám?** Mở ngay [hướng dẫn tra máy từ máy tính](docs/04-van-hanh.md). Ghi lại giờ gửi cuối trước khi khởi động lại bo.

## Mã nguồn

| Tệp | Nội dung |
|---|---|
| [PzemReconnect.ino](PzemReconnect/PzemReconnect.ino) | Mở bằng Arduino IDE. Đọc `setup()` và `loop()` trước, sau đó xem phần cảm biến và gửi HTTP. |
| [Config.h](PzemReconnect/Config.h) | GPIO, server, ngưỡng dòng, chu kỳ gửi, timeout và giới hạn thử lại. |
| [NetworkManager.h](PzemReconnect/NetworkManager.h) | `update()` kiểm tra link, duy trì DHCP và phục hồi W5500. |
| [Identity.h](PzemReconnect/Identity.h) | Kiểm tra ID, MAC và lưu cấu hình từng bo vào flash. |
| [History.h](PzemReconnect/History.h) | Đồng bộ giờ, lưu sự kiện trên LittleFS và gửi bù qua `/sensor-history`. Cần bổ sung API ở server theo chương 07. |

Sơ đồ dùng Mermaid. Mở Markdown Preview có hỗ trợ Mermaid để xem hình.

