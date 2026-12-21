[← Kiến trúc cũ](01-kien-truc-cu.md) · [Mục lục](../README.md) · **02 / 06** · [Giải pháp →](03-giai-phap.md)

# Vì sao nhóm máy báo xám thay đổi?

Sau khi cấp điện lại, một số bộ gửi được dữ liệu. Vài giờ sau, những bộ khác chuyển xám dù đèn nguồn và LAN vẫn sáng. Muốn biết máy nào vừa rớt, cần so **cùng ID ở hai thời điểm**.

## 1. Đọc đúng số máy

| Nguồn | Cách tính | Số bộ IoT mất kết nối |
|---|---|---:|
| Ảnh dashboard trước khảo sát | 252 − 182 chạy − 11 dừng − 0 chuyển đổi | 59 |
| API ngày 21/12/2026 lúc 08:16:56 | 252 − 192 có kết nối | 60 |
| API cùng ngày lúc 08:23:05 | 252 − 193 có kết nối | 59 |

Giờ Việt Nam (UTC+7). Trong hai lần đọc API, #179 gửi lại từ cùng IP `192.168.31.23`. Đây là dữ liệu trước khi nạp thử.

**Vì sao ảnh ghi 207?** Dashboard lấy 400 vị trí trừ 193 máy có trạng thái, trong khi ba nhóm trạng thái chỉ đếm máy #1–252. Số 207 gồm 148 vị trí ngoài phạm vi và 59 máy trong phạm vi.

| Dấu hiệu trên biểu đồ lịch sử | Cách đọc |
|---|---|
| Đỏ | Server ghi nhận `stopped`. Máy dừng vẫn có thể gửi đều. |
| Xám đậm | Server đã ghi trạng thái mất kết nối. |
| Nền nhạt trống | Thiếu đoạn dữ liệu để vẽ. Truy vấn bỏ khoảng cách trên 60 phút giữa hai bản ghi. |

## 2. Nhóm nào cần kiểm tra trước?

Số bộ mất kết nối trên 18 bộ mỗi chuyền, lúc 08:16:56

```text
Line 11  ██████████  10     Line  1  █████████  9
Line 12  ███████      7     Line  9  ██████     6
Line 10  █████        5     Line  5  ████       4
Line  8  ████         4     Line 14  ████       4
Line  3  ███          3     Line  6  ███        3
Line  7  ███          3     Line  2  ██         2
Line  4               0     Line 13             0
```

Ưu tiên đối chiếu Line 11 và Line 1 với sơ đồ cổng switch. Máy cùng chuyền có thể đi qua các switch khác nhau.

| IP nguồn gần nhất | Tổng bộ | Mất kết nối |
|---|---:|---:|
| 192.168.30.x | 49 | 13 |
| 192.168.31.x | 198 | 45 |
| 192.168.100.x và 192.168.101.x | 3 | 0 |
| Chưa có IP ghi nhận | 2 | 2 |

Máy tính văn phòng dùng `192.168.101.139/23`, DHCP `192.168.100.1`, thời hạn 2 giờ. Muốn biết dung lượng IP của 247 bộ thuộc nhóm 30.x và 31.x, cần xác nhận subnet và dải DHCP thực tế của chúng.

## 3. Sáu cặp cùng IP gần nhất có ý nghĩa gì?

| IP nguồn | ID máy | Trạng thái lúc 08:16 |
|---|---|---|
| 192.168.31.199 | #9 / #23 | Rớt / Chạy |
| 192.168.31.62 | #25 / #213 | Chạy / Rớt |
| 192.168.30.229 | #40 / #156 | Chạy / Rớt |
| 192.168.31.209 | #29 / #138 | Cả hai rớt |
| 192.168.31.14 | #95 / #222 | Cả hai rớt |
| 192.168.31.120 | #197 / #206 | Cả hai rớt |

Ví dụ tại `192.168.31.199`, #9 gửi lần cuối lúc **04:07:06**, #23 gửi lúc **08:16:39**. Hai bản ghi cách hơn 4 giờ. IP có thể đã được cấp lại hợp lệ trong khoảng đó.

Lúc 08:23, số cặp cùng IP mà cả hai đều vừa gửi trong vòng 90 giây là **0**. Hai lần lấy mẫu vẫn có thể bỏ sót sự cố ngắn.

## 4. Cần bằng chứng gì để kết luận?

| Giả thuyết | Bằng chứng cần tìm |
|---|---|
| Thiếu bước gia hạn | Đã xác nhận trong code gốc. Cần kiểm tra ảnh hưởng thực tế sau khi sửa. |
| Hai bo tranh IP | Hai MAC cùng dùng một IP trong cùng LAN và cùng thời điểm |
| Hết IP cấp phát | Dải DHCP hết địa chỉ trống đúng lúc bo xin IP thất bại |
| Lỗi đường mạng chung | Nhiều máy cùng uplink mất bản tin đúng lúc switch ghi lỗi |
| Lỗi server hoặc hiển thị | So log nhận `/sensor`, giờ `update_time` và trạng thái trên dashboard |

[Tiếp theo → Bản mới xử lý được những tình huống nào?](03-giai-phap.md)
