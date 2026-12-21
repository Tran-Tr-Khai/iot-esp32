# 07 · Từ tín hiệu đến màu dashboard

Các mốc dưới đây dựa trên firmware trong dự án và mã server trên máy phát triển. Cần đối chiếu phiên bản đang chạy tại nhà máy.

| Mốc | Điều xảy ra khi hệ thống hoạt động bình thường |
|---|---|
| Khoảng 1 giây | Khi có mạng, ESP32 đọc lại tín hiệu. Nếu khác trạng thái đã được xác nhận, bo gửi ngay trong vòng đó. |
| Khoảng 30 giây | Nếu máy giữ nguyên trạng thái, bo gửi lại để server biết bo còn kết nối. |
| Mỗi bản tin hợp lệ được nhận | Server cập nhật `update_time` và trạng thái hiện tại. |
| Lần đầu, đổi trạng thái hoặc đủ 15 phút kể từ mốc lịch sử gần nhất | Server đưa sự kiện vào hàng chờ ghi lịch sử. Khi ghi thành công, `saved_time` phản ánh mốc sự kiện đã lưu. |
| Quá 5 phút từ `update_time` | Server kiểm tra mỗi 60 giây nên thường đánh dấu xám sau khoảng 5–6 phút. Dashboard còn phải nhận dữ liệu mới. |

## Một lần đọc và gửi

```mermaid
flowchart TD
    A{Có link và IP?} -->|Chưa| B[Đọc độc lập và giữ sự kiện]
    A -->|Có| C{GPIO 22 HIGH?}
    C -->|Có| D[🟠 changeover]
    C -->|Không| E{Dòng điện trên 0,1 A?}
    E -->|Có| F[🟢 running]
    E -->|NaN| N[Ngừng gửi và đọc lại ở vòng sau]
    E -->|Không| G[🔴 stopped]
    D --> H{Đang chờ thử lại?}
    F --> H
    G --> H
    H -->|Có| I[Đợi vòng sau]
    H -->|Không| J{Vừa có IP, còn bản tin chờ, đổi trạng thái hoặc đủ 30 giây?}
    J -->|Không| I
    J -->|Có| K[POST /sensor]
    K -->|HTTP 200| L[Ghi nhớ trạng thái đã gửi thành công]
    K -->|Lỗi| M[Chờ rồi gửi trạng thái mới nhất]
```

## Ví dụ từ dữ liệu máy số 7

| Giờ UTC ngày 20/12 | Diễn biến |
|---|---|
| 04:51:06 | Server nhận bản tin cuối của PZEM0007. |
| 04:56:06 | Vừa đủ 5 phút. Điều kiện trong mã là **quá** 5 phút. |
| 04:56:34 | Mốc lịch sử của trạng thái disconnected, cách bản tin cuối 5 phút 28 giây. |
| Khi nhận lại bản tin hợp lệ | Server cập nhật trạng thái mới ngay, không cần đợi thêm 5 phút. |

Máy số 9 cũng có khoảng cách 5 phút 28 giây. Đây là ví dụ thực tế, không phải bộ đếm cố định. Giờ trên màn hình có thể muộn hơn vì tác vụ đánh dấu mất kết nối không tự phát WebSocket. API phát bản cập nhật khi nhận bản tin hợp lệ từ một máy.

## Khi nào có thể thiếu dữ liệu?

- Máy đổi rồi trở lại giữa hai lần đọc có thể bị bỏ sót. Khi mất link hoặc chưa có IP, sampleTask tiếp tục đọc.
- Khi gửi lỗi, bo chờ khoảng 2–4, 4–8, 8–16 rồi 16–32 giây giữa các lần thử, cộng thời gian xử lý. Bo chỉ gửi trạng thái mới nhất. Server lấy giờ nhận làm mốc.
- Từ lần NaN đầu, bo ngừng gửi cả heartbeat. Log chỉ đếm đến 3/3 để tránh in liên tục. Server chuyển xám sau khoảng 5–6 phút từ bản tin cuối. Khi có số đo hợp lệ, bo gửi lại kể cả khi trạng thái vẫn như cũ, có tính thời gian chờ thử lại HTTP. GPIO 22 HIGH vẫn ưu tiên changeover và bỏ qua đọc dòng.
- HTTP 200 xác nhận API nhận bản tin. Bộ ghi lịch sử chạy riêng, cấu hình cục bộ là 100 sự kiện mỗi lô và chu kỳ 5 giây. Kiểm tra lịch sử nếu cần xác nhận dữ liệu đã lưu.

Đối chiếu [loop, machineStatus và reportStatus](../PzemReconnect/PzemReconnect.ino) cùng [các mốc thời gian](../PzemReconnect/Config.h). Trong dự án server, xem `app/modules/machine/runtime.py`, `app/modules/machine/lifecycle.py`, `app/api/routes/machine.py` và `config.yml`.

## Gửi bù trong firmware

| API | Vai trò | Ảnh hưởng tới dashboard |
|---|---|---|
| `POST /sensor` | Nhận trạng thái hiện tại và heartbeat như hiện nay | Cập nhật màu và thời điểm liên lạc gần nhất |
| `POST /sensor-history` | Nhận sự kiện cũ theo lô, kèm mã sự kiện duy nhất và giờ xảy ra theo UTC | Chỉ bổ sung lịch sử, không đổi màu hiện tại hoặc gia hạn thời gian online |

Firmware đã có phần gửi. Server cần bổ sung API nhận. Khi kết nối lại, bo ưu tiên gửi trạng thái hiện tại rồi chờ ngẫu nhiên trước khi gửi lịch sử. Heartbeat và thay đổi mới được ưu tiên giữa các lô.

Hai API vẫn có thể dùng chung tài nguyên. Server cần giới hạn số sự kiện mỗi lô và số lô xử lý đồng thời, dành kết nối cơ sở dữ liệu cho luồng hiện tại. Khi quá tải, trả HTTP 429. Bo chờ ngẫu nhiên 60–120 giây rồi thử lại.

Server chỉ xác nhận lô sau khi giao dịch lưu thành công. Nếu mất phản hồi, bo gửi lại cùng mã sự kiện. Server bỏ qua bản trùng và xác nhận lại. Bo chỉ xóa các sự kiện đã được xác nhận.

### Hợp đồng POST /sensor-history

```json
{"sensor_id":"PZEM0020","events":[{"event_id":"00000001-1797811200000","status":"running","event_time_ms":1797811200000}]}
```

- Tối đa 16 sự kiện mỗi lần. Thời điểm là mili giây Unix UTC. Khóa chống trùng là cặp `sensor_id` và `event_id`. Mã sự kiện ghép số lần khởi động lưu trong NVS và thời điểm mẫu.
- Server phải lưu nguyên lô trong giao dịch rồi trả **204 No Content**. Nếu nhận lại sự kiện đã lưu, xác nhận như thành công. Không cập nhật heartbeat từ lịch sử. HTTP 200 của API realtime không có tác dụng xác nhận lịch sử.
- Sau khi realtime hoạt động trở lại, chờ 5–30 giây rồi gửi. Các lô thành công cách nhau khoảng 3–8 giây. Mã 404/405 chờ 15–20 phút. Các lỗi khác chờ 60–120 giây. Một yêu cầu đang gửi có thể làm chậm lần gửi realtime kế tiếp.
- Tác vụ đọc cảm biến lấy mẫu khoảng mỗi giây. Bo ghi trạng thái ban đầu khi chưa kết nối, mốc phát hiện mất liên lạc và các thay đổi trong thời gian lỗi. NaN không tạo sự kiện sản xuất. Thời gian lỗi cảm biến không được tự suy diễn là thời gian chạy.
- Mỗi lần khởi động, bo dùng HTTP Date từ phản hồi 200 đầu tiên có giờ hợp lệ của /sensor làm mốc UTC. Các mẫu cùng phiên khởi động được tính giờ theo thời gian chạy. Độ chính xác phụ thuộc đồng hồ server, độ trễ và độ trôi. Trước khi có giờ, tối đa 128 mẫu chờ trong RAM, mất điện sẽ mất các mẫu này.
- LittleFS chỉ tự định dạng phân vùng spiffs còn trắng. Nếu phân vùng có dữ liệu mà không gắn được, bo báo storage unavailable và vẫn gửi realtime. Tệp theo ID tối đa 512 KiB (32.768 bản ghi 16 byte nếu đủ chỗ). Con trỏ xác nhận nằm trong NVS. Tệp chỉ được giải phóng khi gửi hết. Khi đầy, bo giữ bản cũ và dùng RAM hữu hạn. Xem log RAM full nếu mất mẫu.
- Chưa kiểm chứng trên bo thật. Trước khi triển khai, thử mất LAN, đổi trạng thái, cấp lại mạng, kiểm tra giờ, thử mất phản hồi và khởi động lại. Đối chiếu lịch sử và trạng thái hiện tại trên server.
