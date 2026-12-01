# Giám sát cửa ra vào: đếm người & cảnh báo bất thường (ESP32 · Wokwi)

## 1. Các file

| File | Vai trò |
|---|---|
| `sketch.ino` | Firmware chính: 3 task FreeRTOS (cảm biến, giao diện, mạng) |
| `door_logic.h` | Logic thuần C++: chống dội, máy trạng thái chiều vào/ra, hồ sơ z-score, bộ chạy 40 kịch bản |
| `config.h` | Wi-Fi, MQTT (TLS 8883), NTP, PIN (dạng băm), ngưỡng; chứng chỉ gốc ISRG Root X1 |
| `diagram.json` | Sơ đồ mạch Wokwi |
| `libraries.txt` | Thư viện: PubSubClient, ArduinoJson, LiquidCrystal I2C, Keypad |
| `dashboard.html` | Dashboard web, kết nối MQTT qua WSS (TLS) |

## 2. Chạy trên Wokwi

1. Tạo project **ESP32** mới trên wokwi.com, rồi tạo/ghi đè lần lượt 5 file: `sketch.ino`, `diagram.json`, `libraries.txt`, và thêm 2 file mới (nút ▾ → *New file*): `config.h`, `door_logic.h`.
2. Tạo broker **HiveMQ Cloud** (gói Serverless miễn phí). Trong *Access Management* tạo **2 tài khoản**:
   - `door01-dev`: thiết bị, cho phép publish `door/door01/#` và subscribe `door/door01/cmd`
   - `door01-dash`: dashboard, cho phép subscribe `door/door01/#` và publish `door/door01/cmd`
3. Điền `MQTT_HOST`, `MQTT_USER`, `MQTT_PASS` vào `config.h`. Bấm ▶.
4. Mở `dashboard.html` bằng trình duyệt. Nhập host, cổng **8884** (WSS), tài khoản dashboard, `door01`, rồi bấm **Kết nối**.

> Nếu project Wokwi để chế độ public thì `config.h` cũng bị lộ. Khi đó hãy để project private hoặc dùng tài khoản thiết bị chỉ có quyền tối thiểu như bước 2.

### Thao tác mô phỏng người đi qua

- **Cách nhanh:** dùng **phím 1** (cảm biến A, phía ngoài) và **phím 2** (cảm biến B, phía trong) trên bàn phím máy tính. Trước đó bấm chuột vào vùng mô phỏng một lần.
  - **Vào:** giữ 1 → giữ thêm 2 → nhả 1 → nhả 2
  - **Ra:** giữ 2 → giữ thêm 1 → nhả 2 → nhả 1
  - **2 người vào sát nhau:** giữ 1 → giữ 2 → nhả 1 → (vẫn giữ 2) nhấn lại 1 → nhả 1 → nhả 2
- **Cách thật hơn:** bấm vào HC-SR04 rồi kéo thanh khoảng cách. Dưới 50 cm được tính là có người.
- **Serial Monitor:** gõ `t` để chạy tự kiểm tra 40 lượt. Gõ `h2` để giả lập 2 giờ sáng, `h15` cho 15 giờ, `h-1` để tắt giả lập.

### Bàn phím 4×4

| Phím | Chức năng |
|---|---|
| `PIN` `#` | Tắt còi báo động; nếu không có báo động thì tạm ngắt chế độ đêm 30 phút (cho nhân viên vào làm khuya). PIN mặc định **2468** |
| `A` `PIN` `#` | Đổi chế độ đêm AUTO (22h–6h) → ON → OFF |
| `B` `PIN` `#` | Đặt lại số người = 0 |
| `C` | Đổi trang LCD (trạng thái mạng, tỷ lệ báo giả, kết quả test) |
| `D` | Chạy tự kiểm tra 40 lượt |
| `*` | Xoá phần đang nhập |

Sai PIN 3 lần liên tiếp → khoá bàn phím 60 giây và gửi cảnh báo `pin_lockout`.

## 3. Thiết kế chính

### 3.1 Máy trạng thái 2 cảm biến (chiều vào/ra)

Mỗi 25 ms, firmware đo luân phiên hai HC-SR04 (mỗi cảm biến được đo 50 ms/lần để tránh nhiễu chéo), rồi OR với nút nhấn. Ngưỡng có trễ: bật khi < 50 cm, tắt khi > 60 cm. Sau đó **Debouncer** chỉ đổi trạng thái khi giá trị mới lặp lại 3 mẫu liên tiếp, nên mọi xung nhiễu ngắn hơn 75 ms đều bị lọc.

Trạng thái được mã hoá `s = A·2 + B`. Một chuỗi bắt đầu khi rời `00` và kết thúc khi quay về `00`:

```
VÀO : 00 → 10 → 11 → 01 → 00        RA : 00 → 01 → 11 → 10 → 00
kin  = số lần 11→01   (người dịch từ ngoài vào)
kout = số lần 11→10   (người dịch từ trong ra)
lead = A, thoát qua B → vào = max(1, kin)
lead = A, thoát qua A → vào = max(0, kin − kout)   (quay lui → 0)
(đối xứng cho lead = B)
Chuỗi < 120 ms → nhiễu, bỏ qua.  Bị che > 8 s → cảnh báo sensor_blocked.
```

**Hai người đi sát nhau:** người thứ 2 chạm A khi người 1 còn ở B, tạo chuỗi `10,11,01,11,01,00`. Khi đó kin = 2, nên hệ thống đếm đúng 2 người.

Giới hạn vật lý: nếu hai người dính liền nhau, tức khe hở tại A < ~100 ms (khoảng 12 cm ở tốc độ đi bộ), thì 2 cảm biến tia không phân biệt được. Muốn xử lý trường hợp này cần cảm biến khác, ví dụ ToF dạng ma trận.

### 3.2 Hồ sơ lưu lượng và z-score (Ch.10)

- Với mỗi giờ h (0..23), x = số lượt VÀO trong giờ đó. Hồ sơ lưu μ_h, σ_h bằng thuật toán **Welford** online. Số mẫu n được chặn ở 60 để hồ sơ thích nghi dần. Hồ sơ được lưu vào NVS.
- Khi kết thúc một giờ, số đếm của giờ đó được học vào hồ sơ. **Riêng giờ đã có cảnh báo thì không học**, để hồ sơ không bị "nhiễm" dữ liệu bất thường. Giờ giả lập cũng không được học.
- Cứ 100 ms, firmware tính lại `z = (x_hiện_tại − μ_h) / max(σ_h, 0.25)`. Nếu z > 3:
  - μ_h ≥ 1 → cảnh báo `crowd` (đông bất thường)
  - μ_h < 1 → cảnh báo `night_presence` (có người lúc nửa đêm). Ví dụ μ = 0.05 thì 1 người cho z = 3.8.
- Hồ sơ ban đầu là dữ liệu mặc định (tương đương 14 ngày ảo, theo kiểu phòng lab) để demo được ngay trên Wokwi. Lệnh "Học lại từ đầu" xoá hồ sơ để học hoàn toàn từ dữ liệu thật.

### 3.3 Chế độ ban đêm

Chế độ AUTO hoạt động trong khung 22h–6h, theo giờ NTP hoặc giờ giả lập. Khi có lượt **VÀO**, `senseTask` bật còi và LED **ngay trong vòng lặp cảm biến**, không phụ thuộc mạng. Sau đó cảnh báo `intrusion` được đưa vào hàng đợi MQTT. Chỉ có thể tắt còi bằng PIN tại bàn phím.

### 3.4 MQTT

Kết nối dùng **TLS cổng 8883**, xác thực CA bằng ISRG Root X1, có tài khoản/mật khẩu. LWT được đặt retained `{"online":false}`.

| Topic `door/<id>/…` | Nội dung |
|---|---|
| `status` (retained) | online/offline |
| `event` | `{id, dir, n, occ, hour, pass_ms, ts, iso}` (ts = epoch ms NTP) |
| `alert` | `{id, type, sev, msg, z, mu, sd, count, detect_to_alarm_ms, ts}` |
| `stats` (retained, 15 s) | số người, vào/ra, today[24], z, mode, armed, alarms, l_false, l_true |
| `profile` (retained) | μ[24], σ[24], n[24] |
| `test` | kết quả tự kiểm tra 40 lượt |
| `audit` | mọi lệnh/PIN, kèm kết quả chấp nhận hay từ chối |
| `cmd` | dashboard → thiết bị: `mode`, `sim_hour`, `selftest`, `label`, `get`, `profile_reset` |

Topic và payload không bao giờ chứa PIN hay mã băm của PIN. Lệnh phải kèm `ts`; lệnh lệch quá 120 s bị từ chối (chống phát lại). Lệnh `disarm` từ xa luôn bị từ chối.

## 4. Bảng STRIDE cho thiết bị

| | Mối đe doạ | Ví dụ cụ thể | Biện pháp đã làm | Rủi ro còn lại |
|---|---|---|---|---|
| **S** Spoofing (giả mạo) | Giả broker, hoặc client giả làm thiết bị/dashboard | Wi-Fi giả chặn kết nối; client lạ publish `event` giả | TLS kiểm chứng CA (ISRG Root X1); tài khoản riêng cho thiết bị và dashboard; ACL theo topic | Lộ mật khẩu nếu project Wokwi public |
| **T** Tampering (sửa đổi) | Sửa lệnh/sự kiện trên đường truyền; phá cảm biến | Đổi `mode` thành `off`; che HC-SR04 | TLS bảo toàn dữ liệu; cảnh báo `sensor_blocked` khi bị che > 8 s; số người không thể âm (tự kẹp về 0, có ghi chú) | Xoay lệch cảm biến khó phát hiện; cần kiểm tra định kỳ |
| **R** Repudiation (chối bỏ) | "Tôi không tắt báo động" | Ai đó tắt chế độ đêm từ xa | Topic `audit` ghi mọi lệnh và mọi lần nhập PIN (cả đúng lẫn sai) kèm thời gian NTP | Chưa ký số log; PIN dùng chung, chưa gắn với từng người |
| **I** Information disclosure (lộ thông tin) | Lộ PIN, mật khẩu, lịch sinh hoạt | Đọc PIN trong topic; nghe lén | PIN chỉ lưu dạng SHA-256 có salt, so sánh thời gian hằng; không có PIN trong topic/payload; LCD hiện `****`; TLS | Lưu lượng theo giờ vẫn lộ thói quen nếu broker bị chiếm; salt cố định |
| **D** Denial of service (từ chối dịch vụ) | Mất Wi-Fi/broker; spam lệnh; làm hỏng NTP | Ngắt mạng ban đêm để không gửi được cảnh báo | Còi kêu cục bộ, không phụ thuộc mạng; hàng đợi 16 bản tin, đầy thì bỏ bản cũ và đếm `dropped`; tự kết nối lại; LWT báo offline | Mất NTP → chế độ AUTO không biết giờ (nên dùng ON, hoặc RTC có pin); flood `cmd` chưa giới hạn tốc độ |
| **E** Elevation of privilege (leo thang quyền) | Dùng tài khoản dashboard để tắt báo động; dò PIN | Gửi `{"cmd":"disarm"}`; thử PIN liên tục | Tắt báo động **chỉ bằng PIN tại chỗ**; khoá 60 s sau 3 lần sai và gửi cảnh báo; ACL không cho dashboard ghi các topic khác ngoài `cmd` | Lệnh `mode off` từ xa vẫn được phép (đã ghi audit); có thể yêu cầu thêm PIN/OTP |

## 5. Đo các chỉ tiêu

### 5.1 Đếm đúng ≥ 95 % trong 40 lượt

Có hai cách đo, nên báo cáo cả hai:

1. **Tự kiểm tra trên thiết bị** (phím D, lệnh Serial `t`, hoặc nút trên dashboard). Bộ chạy sinh 40 lượt có xáo trộn: 14 × 1 vào, 12 × 1 ra, 4 × 2 vào sát, 2 × 2 ra sát, 4 × quay lui, 4 × ngập ngừng. Tín hiệu thô có nhiễu lật mẫu ngẫu nhiên và chạy qua **đúng** Debouncer + DirectionCounter của firmware.

   Kết quả mình đã chạy trên máy tính, 200 lần × 40 lượt cho mỗi mức nhiễu:

   | Nhiễu / mẫu | Độ chính xác TB | Lần 40 lượt tệ nhất |
   |---|---|---|
   | 0 % | 100 % | 100 % |
   | 3 % | 99,9 % | 97,5 % |
   | 6 % | 99,3 % | 92,5 % |
   | 10 % | 97,0 % | 87,5 % |

   Ở mức nhiễu 3 % hệ thống đạt yêu cầu ≥ 95 % ở **mọi** lần chạy.
2. **Thủ công trên Wokwi**, dùng thẻ "Kiểm thử đếm" của dashboard. Chọn kịch bản, bấm *Bắt đầu lượt*, thao tác phím 1/2, rồi bấm *Kết thúc lượt*. Lặp đủ 40 lượt và xuất CSV để nộp.

### 5.2 Cảnh báo ≤ 2 s

- `detect_to_alarm_ms`: từ lúc nhận diện xong lượt đi qua đến khi còi/LED bật và bản tin vào hàng đợi. Thực tế chỉ vài ms, vì còi được bật ngay trong `senseTask`.
- `first_trigger_to_alarm_ms`: từ lúc cảm biến đầu tiên bị chạm. Giá trị này gồm cả thời gian người đi qua cửa (~0,5–1,5 s).
- Dashboard tính độ trễ mạng `= giờ nhận − ts` và hiển thị độ trễ tối đa, trung bình, cùng số cảnh báo đạt ≤ 2 s. Lưu ý: cách đo này đúng khi đồng hồ máy tính cũng đã đồng bộ NTP (mặc định trên Windows/macOS).

### 5.3 Tỷ lệ báo động giả

Mỗi cảnh báo có hai nút **Thật / Giả** trên dashboard. Lệnh `label` cập nhật bộ đếm `l_false` / `l_true` trên thiết bị (lưu NVS, giữ qua khởi động lại):

**FAR = số báo giả / số cảnh báo đã gán nhãn.** Xuất CSV để có danh sách chi tiết.

Gợi ý kịch bản đo: chạy 1 ngày (hoặc dùng giờ giả lập) với các lượt bình thường cộng một số lượt bất thường có chủ đích. Mọi cảnh báo phát ra ngoài các lượt chủ đích đều được gán "giả".

## 6. Ghi chú khi làm phần cứng thật

- ECHO của HC-SR04 ra mức 5 V, cần cầu chia áp (1 kΩ / 2 kΩ) trước khi vào ESP32.
- Hai cảm biến nên đặt cách nhau 15–25 cm theo chiều đi, cao ngang hông, chiếu ngang lối đi.
- GPIO 2, 12, 15 là chân strapping. Ở đây chúng chỉ nối LED (kéo xuống) hoặc làm cột bàn phím, không ảnh hưởng lúc khởi động.
