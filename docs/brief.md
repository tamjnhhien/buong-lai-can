# Buồng Lái CAN: Vehicles

Đọc log CAN bus và dựng lại bảng đồng hồ xe theo từng khung tin.

> Sinh từ `web-ci/catalog`. Muốn đổi bản sắc thì sửa catalog rồi sinh lại, đừng sửa tay ở đây.

## Lát cắt đầu tiên (làm xong mới được mở rộng)
Phát chuyến log 60 giây qua lõi C++: hai đồng hồ, hàng bit và phép tính chạy theo; rút dây ABS hoặc làm sai kiểm tổng thì số mất chứ không đứng yên

## Tính năng chữ ký
Bấm vào đồng hồ để thấy đúng những bit nào đang quay kim, và phép tính từ bit ra số

Hành động đầu tiên người dùng làm khi mở trang: **Phát một chuyến log**.

## Business
Hãng xe và garage trả tiền để biết xe hỏng gì trước khi khách phàn nàn.

Luật nghiệp vụ, mỗi luật phải có ít nhất một test mang đúng tên luật:
1. Giá trị thật = giá trị thô × hệ số + offset theo DBC
2. Mất tin quá hạn chu kỳ thì báo tín hiệu cũ, không giữ số cũ
3. Mã lỗi chỉ xác nhận sau nhiều chu kỳ liên tiếp

Thuật ngữ cần học: CAN frame, DBC, DTC, Endianness

## Tính năng
- Phát, tua, dừng log
- Soi từng bit của một khung
- Đồng hồ kim và cảnh báo
- Tiêm lỗi: mất tin, sai checksum

## Kỹ thuật
| Phần | Chọn |
|---|---|
| Ngôn ngữ chính | C++ |
| Frontend | SVG + JavaScript thuần, không framework |
| Backend | C++20 giải mã khung CAN, build bằng CMake + Conan, sang WASM bằng Emscripten |
| Nơi chạy | Trình duyệt (WASM hoặc JS) |
| Database | File log candump + DBC |
| Mô hình dữ liệu | CanFrame, Signal, DbcMessage, FaultCode |
| Kiến trúc | Ring buffer: luồng giải mã và luồng vẽ tách rời |
| Dữ liệu | trip.log và cluster.dbc tự sinh, có sẵn trong docs/design; về sau nối với repo mini-ecu |

## Thiết kế
| Phần | Chọn |
|---|---|
| Ẩn dụ | Cụm đồng hồ ban đêm |
| Bố cục | Hai đồng hồ tròn lớn, bên dưới là hàng 64 bit của khung đang chọn |
| Điều hướng | Bấm thẳng vào đồng hồ, tua bằng vệt tốc độ |
| Font | Saira Condensed |
| Màu nền, chữ, chính, nhấn | #0b0d0f · #e9eef0 · #ff7a1a · #35d0ba |
| Chuyển động | Kim có quán tính, 60 khung hình mỗi giây |

Học UX từ: comma.ai cabana (bit vừa đổi thì sáng lên; điểm dở là toàn bảng số); CANviz (giá trị giải mã nằm ngay cạnh khung thô)

## Cấm ở trang này
Không làm trang bán xe hay so sánh xe

## Học được gì
Template, span, bit manipulation, GoogleTest, Emscripten
