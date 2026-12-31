# Nguồn dữ liệu và tài nguyên

- `docs/design/trip.log` và `docs/design/cluster.dbc`: tự sinh cho mục đích học, bởi `docs/design/make_trip.py`.
  ID và cách xếp bit không thuộc hãng xe nào. Makefile chép chúng vào `dist/data/`.
- Phông Saira và Saira Condensed: giấy phép SIL OFL, tải từ Google Fonts, đặt trong `web/fonts/`.
- Thư viện chạy: Emscripten (Embind) để dịch C++20 sang WASM; GoogleTest (qua Conan) chỉ dùng khi kiểm thử.
