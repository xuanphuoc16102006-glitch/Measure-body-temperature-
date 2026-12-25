# Hệ Thống Đo Và Giám Sát Thân Nhiệt Trực Tuyến (BLE – Cloud Web)

Hệ thống kết hợp đo nhiệt độ hồng ngoại không tiếp xúc (**MLX90614**), phân loại và cảnh báo kết quả bằng đèn LED/còi, hiển thị thông tin trên màn hình **OLED**, tự động kích hoạt đo bằng cảm biến khoảng cách (**VL53L0X**), điều khiển bơm sát khuẩn tự động và truyền dữ liệu thời gian thực qua **Bluetooth Low Energy (HM-10)** lên **Hệ Thống Đo Và Giám Sát Thân Nhiệt Trực Tuyến (GitHub Pages + Firebase Cloud)** để giám sát tại chỗ và từ xa.

🌐 **Link Web giám sát trực tuyến:** [https://xuanphuoc16102006-glitch.github.io/Measure-body-temperature-/](https://xuanphuoc16102006-glitch.github.io/Measure-body-temperature-/)

---

## 1. Chức năng tổng quát

Thiết bị đo nhiệt độ bằng cảm biến hồng ngoại **MLX90614**, hiển thị kết quả trên màn hình OLED, đồng thời cảnh báo bằng đèn LED và còi khi nhiệt độ vượt ngưỡng. Thiết bị có thể bắt đầu đo bằng nút nhấn hoặc tự kích hoạt khi cảm biến khoảng cách phát hiện người đến gần. Ngoài ra, hệ thống có chức năng điều khiển bơm nước sát khuẩn tự động, quản lý định danh người đo, tra cứu lịch sử đo và truyền dữ liệu qua Bluetooth BLE lên giao diện Web trực tuyến.

## 2. Đo và xử lý nhiệt độ

Cảm biến MLX90614 đọc nhiệt độ vật thể và nhiệt độ môi trường. Nếu nhiệt độ môi trường nằm ngoài khoảng **16–35 °C**, thiết bị vẫn đo và gửi kết quả, đồng thời kèm cảnh báo trên OLED và trên web vì số đo có thể kém chính xác.

Mỗi lần đo lấy **8 mẫu trong khoảng 400 ms**. Chương trình sắp xếp các mẫu, loại bỏ giá trị cao nhất và thấp nhất, rồi tính trung bình 6 mẫu còn lại. Nếu độ chênh giữa mẫu cao nhất và thấp nhất vượt **1 °C**, kết quả được xem là chưa ổn định và yêu cầu đo lại.

Nhiệt độ sau đó được hiệu chỉnh theo hệ số hiệu chuẩn lưu trong EEPROM, theo công thức:

`Nhiệt độ hiệu chỉnh = nhiệt độ da + K1 × (nhiệt độ da − nhiệt độ môi trường) + K2`

Kết quả được phân loại thành bình thường, cảnh báo, cần đo lại hoặc lỗi đo. Ngưỡng cảnh báo mặc định là **38 °C** và có thể thay đổi trong khoảng **35–40 °C**.

| Nhiệt độ | Màn hình OLED |
| :--- | :--- |
| Dưới 35 °C | Số đo + `THAP - DO LAI` |
| Từ 35 °C đến dưới ngưỡng | Số đo + `BINH THUONG` |
| Từ ngưỡng đến 42,5 °C | Số đo + `CANH BAO: SOT` |
| Trên 42,5 °C | Số đo + `CAO - DO LAI` |
| Các mẫu chênh nhau quá 1 °C | Số đo + `CHUA ON DINH` |

Mọi số đo đọc được đều gửi lên web, kể cả khi thấp, quá cao hoặc chưa ổn định. Các trường hợp này được gắn nhãn cần đo lại, không tính là bình thường hay sốt. Chỉ khi cảm biến lỗi thì không có số.

Mặc định `K1 = K2 = 0`, tức là thiết bị hiển thị nhiệt độ da. Cần so với nhiệt kế chuẩn để hiệu chuẩn trước khi dùng kết quả làm thân nhiệt.

## 3. Khởi động và tự kiểm tra

Khi bật nguồn, thiết bị kiểm tra các thành phần chính: cảm biến MLX90614, màn hình OLED, dữ liệu EEPROM, module BLE và cảm biến khoảng cách VL53L0X. Nếu phát hiện vấn đề, chương trình hiển thị mã lỗi tương ứng trên màn hình để hỗ trợ kiểm tra phần cứng:

| Mã | Ý nghĩa |
| :---: | :--- |
| E1 | Không tìm thấy MLX90614 |
| E2 | Không tìm thấy OLED |
| E3 | Dữ liệu EEPROM không hợp lệ (tự ghi lại giá trị mặc định) |
| E4 | Module BLE không phản hồi lệnh AT (có thể do điện thoại/máy tính đang kết nối sẵn) |
| E5 | Không tìm thấy VL53L0X (chỉ đo được bằng nút nhấn) |

Dữ liệu ngưỡng và hệ số hiệu chuẩn được lưu trong EEPROM kèm mã kiểm tra CRC8. Nếu dữ liệu lưu không hợp lệ, chương trình sử dụng các giá trị mặc định.

## 4. Hiển thị và cảnh báo

Màn hình OLED hiển thị nhiệt độ, trạng thái đo, ngưỡng cảnh báo, trạng thái kết nối BLE và trạng thái bộ phận sát khuẩn. Cách báo bằng đèn và còi được điều khiển trong `indicators.cpp`:

- **LED xanh:** sáng sau kết quả bình thường.
- **LED đỏ và còi:** cảnh báo khi nhiệt độ đạt hoặc vượt ngưỡng.
- **LED đỏ nhấp nháy:** báo kết quả chưa ổn định hoặc xảy ra lỗi đo.

| Kết quả | Tiếng còi |
| :--- | :--- |
| Bình thường | 1 tiếng tít ngắn |
| Cần đo lại (thấp, quá cao, chưa ổn định) | 2 tiếng tít ngắn |
| Sốt | 3 tiếng tít nhanh rồi nghỉ, lặp lại trong 5 giây |
| Lỗi cảm biến | 1 tiếng dài 0,8 giây |

Theo `config.h`, còi được nối **D10 (PB2)**, LED đỏ **D11 (PB3)** và LED xanh **D12 (PB4)**.

## 5. Đo thủ công và đo tự động

Nút FUNCTION dùng để bắt đầu đo bằng thao tác nhấn ngắn. Nhấn giữ nút khoảng **3 giây** để bật hoặc tắt chế độ hiệu chuẩn. Nút RESET khởi động lại thiết bị và chạy lại quá trình tự kiểm tra.

Cảm biến VL53L0X hỗ trợ kích hoạt đo tự động khi đối tượng ở **dưới 10 cm** và giữ yên **1 giây**. Kết quả được giữ trên màn hình **5 giây**, tổng chu trình là **6 giây**. Người đo phải lùi ra khỏi tầm đo thì hệ thống mới nhận lượt tiếp theo.

## 6. Điều khiển bộ phận sát khuẩn

Cảm biến hồng ngoại **E18-D80NK** phát hiện tay đưa vào. Khi tay được phát hiện ổn định, chương trình bật bơm (D6 = HIGH) trong khoảng **2,5 giây**, sau đó chờ **1 giây** trước chu kỳ kế tiếp. Người dùng phải rút tay ra trước khi hệ thống chấp nhận lần kích hoạt mới. Phần điều khiển này được triển khai trong `sanitizer.cpp`.

## 7. Giao tiếp Bluetooth BLE & Giám sát Web trực tuyến

Module BLE kết nối với Arduino qua UART phần cứng (`D0, D1`). Thiết bị gửi kết quả đo và trạng thái bộ phận sát khuẩn; nhiệt độ da và nhiệt độ môi trường chỉ được gửi trong chế độ hiệu chuẩn. Các lệnh hỗ trợ:

| Lệnh | Chức năng |
| :--- | :--- |
| `GET_STATUS` | Xem ngưỡng sốt hiện tại |
| `SET_THRESH=38.0` | Đặt ngưỡng sốt (35–40 °C), lưu vào EEPROM |
| `CALIBRATE=<k1>,<k2>` | Đặt hệ số hiệu chuẩn (K1: 0–1, K2: −5 đến 5), lưu vào EEPROM |
| `CAL_MODE=1` / `CAL_MODE=0` | Bật / tắt chế độ hiệu chuẩn |

**Kiến trúc truyền dữ liệu lên hệ thống Web:**

```text
[Cảm biến MLX90614 + VL53L0X + E18-D80NK]
                    │ (I2C / Digital)
                    ▼
         [Vi điều khiển ATmega328P] ──► [OLED SSD1306 / LED / Buzzer / Bơm]
                    │ (UART 9600 bps - D0, D1)
                    ▼
          [Module BLE HM-10 (0xFFE0)]
                    │ (Web Bluetooth API)
                    ▼
   [Trạm thu phát Web (Hệ Thống Đo & Giám Sát)] ◄── [Định danh: Chọn nhanh / Thêm-Xóa / Quét QR]
                    │ (HTTPS REST API - history.json)
                    ▼
      [Firebase Realtime Database (Cloud)]
                    │ (Đồng bộ tự động 1.5s)
                    ▼
    [Thiết bị giám sát từ xa (Điện thoại / PC)]
```

- **Kết nối tại chỗ (Web Bluetooth API):** Mở trang Web bằng trình duyệt **Google Chrome** hoặc **Microsoft Edge** trên máy tính có Bluetooth → bấm **🔗 Kết nối HM-10** để nhận dữ liệu trực tiếp qua giao thức GATT (`Service 0xFFE0`, `Characteristic 0xFFE1`) mà không cần cài App trung gian.
- **Giao diện hiện đại & Tiện ích trực quan:** Hỗ trợ **Giao diện Sáng / Tối (Light / Dark Mode)**, **Đa ngôn ngữ Việt – Anh (`VI / EN`)**, **Đồng hồ điện tử thời gian thực** trên thanh điều hướng, cùng **Còi báo động âm thanh (Web Audio API)** và hiệu ứng nháy viền đỏ trên Web ngay khi phát hiện ca sốt vượt ngưỡng (kèm nút **🔔 Thử còi**).

## 8. Quản lý định danh sinh viên / người đo trên Web

Trước khi thực hiện phép đo, hệ thống cho phép quản lý và gán danh tính người đo trực tiếp trên giao diện Web:

- **Chọn nhanh 1 chạm & Danh sách thả xuống:** Tích hợp sẵn danh sách thành viên nhóm (**Xuân Phước**, **Minh Nhân**, **Gia Phúc**, **Khách vãng lai**) để chọn nhanh chỉ với một lần bấm.
- **Thêm, Xóa & Khôi phục danh bạ tùy chỉnh:** Cho phép nhập mới họ tên/MSSV để lưu vào bộ nhớ trình duyệt (`localStorage`), bấm nút **✕** ngay trên thẻ tên (hoặc nút **🗑️ Xóa tên**) để xóa sinh viên khỏi danh sách, và hỗ trợ nút **🔄 Khôi phục mặc định** khi cần.
- **Chỉnh ngưỡng cảnh báo sốt ngay trên Web:** Khi đã kết nối Bluetooth, nhập ngưỡng (35–40 °C) rồi bấm **Lưu vào máy**. Web gửi lệnh `SET_THRESH`, chờ thiết bị xác nhận và thiết bị lưu vào EEPROM, nên ngưỡng vẫn giữ sau khi tắt nguồn. Khi vừa kết nối, Web tự đọc ngưỡng đang lưu trong thiết bị. Máy chỉ xem từ xa qua Cloud không đổi được ngưỡng của thiết bị.

## 9. Điểm danh tự động bằng mã QR qua Webcam

- **Quét mã QR trực tiếp bằng camera laptop:** Tích hợp thư viện `html5-qrcode` ngay trên trình duyệt mà không cần đầu đọc mã vạch rời.
- **Nhận diện mã QR văn bản tĩnh (Static Text):** Khi đưa mã QR chứa tên hoặc MSSV vào trước camera, hệ thống tự động giải mã, điền tên người đo vào phiên đo hiện tại và phát âm thanh *bíp* xác nhận (tự động lọc bỏ các mã chứa đường link URL để tránh nhận diện nhầm).

## 10. Đồng bộ đám mây đa thiết bị, Tìm kiếm & Xuất báo cáo Excel

- **Đồng bộ toàn bộ nhật ký đo qua Firebase Cloud (`history.json`):** Máy tính nối Bluetooth đóng vai trò trạm phát (`Host Station`), tự động ghép cặp `[Thời gian + Tên người đo + Nhiệt độ + Trạng thái]` đẩy lên **Firebase Realtime Database**. Mọi điện thoại hoặc máy tính khác ở xa khi mở link Web sẽ tự động tải toàn bộ bảng lịch sử đo mới nhất mỗi **1,5 giây** (`Xem từ xa`). Nhật ký giữ tối đa **50 lượt đo** gần nhất.
- **Tìm kiếm nhanh & Bộ lọc ca sốt:** Tích hợp thanh tìm kiếm tức thì theo tên sinh viên, MSSV hoặc thời gian đo; kèm nút lọc **🔥 Chỉ hiện ca sốt** (hiển thị bộ đếm số lượng ca sốt trực tiếp) giúp trích xuất nhanh các trường hợp cần lưu ý.
- **Quản lý bản ghi & Xuất báo cáo Excel (`.csv`):** Hỗ trợ xóa lẻ từng dòng đo bị nhầm (tự động đồng bộ xóa lên Cloud), xóa làm mới toàn bộ nhật ký và xuất dữ liệu ra tệp CSV chuẩn UTF-8 hiển thị đầy đủ tiếng Việt trên Microsoft Excel.

## 11. Chân kết nối chính

| Chức năng | Chân Arduino |
| :--- | :---: |
| Nút FUNCTION | D8 |
| Nút RESET | D9 |
| Còi | D10 / PB2 |
| LED đỏ | D11 / PB3 |
| LED xanh | D12 / PB4 |
| Cảm biến phát hiện tay | D4 |
| Điều khiển bơm (MOSFET IRLZ44N, mức HIGH = bật) | D6 |
| Giao tiếp BLE | D0, D1 |
| I2C cho MLX90614, OLED và VL53L0X | A4 (SDA), A5 (SCL) |

## 12. Biên dịch và nạp firmware

1. Cài **Arduino IDE** và thư viện **U8g2** (Library Manager).
2. Mở `Measure_body_temperature/Measure_body_temperature.ino`, chọn board **Arduino Uno**.
3. Rút module BLE khỏi **D0/D1** trước khi nạp, vì hai chân này dùng chung với cổng nạp. Nếu dùng chip ATmega328P rời, nạp trên bo Uno trước rồi mới cắm chip vào mạch chính.

## 13. Cấu trúc thư mục dự án

```text
Measure-body-temperature-/
├── Measure_body_temperature/   # Mã nguồn firmware C/C++ (Measure_body_temperature.ino, config.h, indicators.cpp, sanitizer.cpp, ...)
├── index.html                  # Giao diện Hệ Thống Đo Và Giám Sát Thân Nhiệt Trực Tuyến (BLE + QR + Cloud)
└── README.md                   # Tài liệu mô tả chức năng, sơ đồ chân và hướng dẫn vận hành
```
