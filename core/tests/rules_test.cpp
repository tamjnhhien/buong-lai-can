#include "helpers.hpp"

// ---------- Luật 1 ----------
TEST(Luat1_GiaTriThatBangGiaTriThoNhanHeSoCongOffset, DungTheoDbc) {
  auto p = loaded(makeLog(3000));
  auto s = p.snapshot(1000, {});  // khung lúc 1000 ms: byte 0 = 100, TEMP thô = 112
  EXPECT_EQ(sig(s, "SPEED").raw, 100);
  EXPECT_DOUBLE_EQ(*sig(s, "SPEED").value, 100 * 0.01);
  EXPECT_DOUBLE_EQ(*sig(s, "TEMP").value, 112 * 1 + -40);
}

TEST(Luat1_GiaTriThatBangGiaTriThoNhanHeSoCongOffset, CoTinhVaPhamLaTraSoThoKhongNhanHeSo) {
  auto p = loaded(makeLog(3000));
  auto s = p.snapshot(1000, {});
  EXPECT_NE(*sig(s, "SPEED").value, double(sig(s, "SPEED").raw));
  EXPECT_NE(*sig(s, "TEMP").value, double(sig(s, "TEMP").raw));
}

// ---------- Luật 2: đúng 5 chu kỳ còn OK, quá mới STALE ----------
TEST(Luat2_MatTinQuaHanChuKyThiBaoTinHieuCuKhongGiuSoCu, DungBaChuKyConOk) {
  auto p = loaded(makeLog(100));  // khung tốt cuối cùng lúc 100 ms, chu kỳ 10 ms
  auto at150 = p.snapshot(150, {});
  EXPECT_EQ(msg(at150, 100).status, Status::Ok);
  EXPECT_TRUE(sig(at150, "SPEED").value.has_value());
  EXPECT_TRUE(at150.dtcs.empty());
}

TEST(Luat2_MatTinQuaHanChuKyThiBaoTinHieuCuKhongGiuSoCu, QuaNamChuKyThiStaleVaMatSo) {
  auto p = loaded(makeLog(100));
  auto s = p.snapshot(150.001, {});  // vượt biên 1 micro giây
  EXPECT_EQ(msg(s, 100).status, Status::Stale);
  EXPECT_FALSE(sig(s, "SPEED").value.has_value());
  EXPECT_FALSE(sig(s, "TEMP").value.has_value());
  auto last = speedFrame(100);
  EXPECT_EQ(msg(s, 100).bytes, std::vector<uint8_t>(last.begin(), last.end()));  // vẫn hiện khung cuối để soi
}

TEST(Luat2_MatTinQuaHanChuKyThiBaoTinHieuCuKhongGiuSoCu, TiemLoiDropThiSoMatChuKhongDungYen) {
  auto p = loaded(makeLog(3000));
  Fault drop{100, FaultKind::Drop, 500};
  EXPECT_EQ(msg(p.snapshot(540, std::array{drop}), 100).status, Status::Ok);
  auto s = p.snapshot(541, std::array{drop});
  EXPECT_EQ(msg(s, 100).status, Status::Stale);
  EXPECT_FALSE(sig(s, "SPEED").value.has_value());
  EXPECT_EQ(msg(p.snapshot(2000, std::array{drop}), 200).status, Status::Ok);  // thông điệp khác không bị ảnh hưởng
}

TEST(Luat2_MatTinQuaHanChuKyThiBaoTinHieuCuKhongGiuSoCu, ChuKyBangKhongKhongBaoGioStale) {
  auto p = loaded(line(0, 0xC8, {}) + line(3000, 0xC8, {}), R"(BO_ 200 CLOCK: 8 X
 SG_ TICK : 0|8@1+ (1,0) [0|0] "" X
)");
  EXPECT_EQ(msg(p.snapshot(2500, {}), 200).status, Status::Ok);
}

TEST(Luat2_MatTinQuaHanChuKyThiBaoTinHieuCuKhongGiuSoCu, ChuaTungCoKhungThiNeverSeen) {
  std::string log = line(0, 0xC8, {});
  for (int t = 500; t <= 1000; t += 10) log += line(t, 0x64, speedFrame(t));
  auto p = loaded(log);
  auto s = p.snapshot(100, {});
  EXPECT_EQ(msg(s, 100).status, Status::NeverSeen);
  EXPECT_TRUE(msg(s, 100).bytes.empty());
  EXPECT_FALSE(sig(s, "SPEED").value.has_value());
  EXPECT_TRUE(s.dtcs.empty());
}

// ---------- Luật 3: mã lỗi đủ 1000 ms liên tục mới CONFIRMED ----------
TEST(Luat3_MaLoiChiXacNhanSauNhieuChuKyLienTiep, HaiMocBienMotNghinMiliGiay) {
  auto p = loaded(makeLog(100));  // OK tới 150 ms, từ đó không OK liên tục
  EXPECT_TRUE(p.snapshot(150, {}).dtcs.empty());

  auto pending = p.snapshot(150.001, {});
  ASSERT_EQ(pending.dtcs.size(), 1u);
  EXPECT_EQ(pending.dtcs[0].code, "U0001");  // DtcLost cho STALE
  EXPECT_EQ(pending.dtcs[0].state, DtcState::Pending);
  EXPECT_DOUBLE_EQ(pending.dtcs[0].sinceMs, 150);

  EXPECT_EQ(p.snapshot(1149.999, {}).dtcs.at(0).state, DtcState::Pending);   // thiếu 1 micro giây
  EXPECT_EQ(p.snapshot(1150, {}).dtcs.at(0).state, DtcState::Confirmed);     // đủ 1000 ms
}

TEST(Luat3_MaLoiChiXacNhanSauNhieuChuKyLienTiep, CoTinhVaPhamKhungVeKipThiMaLoiBiXoa) {
  std::string log;
  for (int t = 0; t <= 3000; t += 10)
    if (t <= 100 || t >= 1200) log += line(t, 0x64, speedFrame(t));
  auto p = loaded(log + line(0, 0xC8, {}) + line(3000, 0xC8, {}));
  EXPECT_EQ(p.snapshot(1199, {}).dtcs.at(0).state, DtcState::Confirmed);
  auto back = p.snapshot(1200, {});  // khung về: hết lỗi, không giữ mã cũ
  EXPECT_EQ(msg(back, 100).status, Status::Ok);
  EXPECT_TRUE(back.dtcs.empty());
}

TEST(Luat3_MaLoiChiXacNhanSauNhieuChuKyLienTiep, SaiKiemTongDungMaDtcInvalid) {
  auto p = loaded(makeLog(3000));
  Fault bad{100, FaultKind::BadChecksum, 500};
  auto pending = p.snapshot(541, std::array{bad});
  EXPECT_EQ(msg(pending, 100).status, Status::BadChecksum);
  EXPECT_EQ(pending.dtcs.at(0).code, "U0002");
  EXPECT_EQ(pending.dtcs.at(0).state, DtcState::Pending);
  EXPECT_EQ(p.snapshot(1540, std::array{bad}).dtcs.at(0).state, DtcState::Confirmed);
}

// ---------- Kiểm tổng lẻ loi ----------
TEST(KiemTong, MotKhungSaiLeLoiThiBoKhungVaVanOk) {
  auto p = loaded(makeLog(3000, {500}));
  auto s = p.snapshot(500, {});
  EXPECT_EQ(msg(s, 100).status, Status::Ok);
  EXPECT_EQ(sig(s, "SPEED").raw, 49);              // số của khung lúc 490 ms, không phải khung hỏng lúc 500
  EXPECT_EQ(msg(s, 100).bytes[0], 50);             // nhưng khung vừa tới vẫn hiện nguyên bản để soi bit
  EXPECT_EQ(sig(p.snapshot(510, {}), "SPEED").raw, 51);
}

TEST(KiemTong, NamKhungSaiLienTiepVanOkNhungSauNamChuKyThiBaoLoi) {
  auto p = loaded(makeLog(3000, {500, 510, 520, 530, 540, 550}));
  EXPECT_EQ(msg(p.snapshot(540, {}), 100).status, Status::Ok);  // khung tốt lúc 490 còn đúng 50 ms
  EXPECT_EQ(msg(p.snapshot(541, {}), 100).status, Status::BadChecksum);
  EXPECT_EQ(msg(p.snapshot(560, {}), 100).status, Status::Ok);  // khung 560 tốt trở lại
}

TEST(KiemTong, KhungDauTienSaiChuaDuDeKetLuan) {
  std::vector<int> all;
  for (int t = 0; t <= 3000; t += 10) all.push_back(t);
  auto p = loaded(makeLog(3000, all));
  EXPECT_EQ(msg(p.snapshot(50, {}), 100).status, Status::NeverSeen);
  EXPECT_EQ(msg(p.snapshot(51, {}), 100).status, Status::BadChecksum);
}

// ---------- snapshot là hàm thuần ----------
TEST(SnapshotThuan, TuaLuiVeTruocLucRutDayThiChayBinhThuong) {
  auto p = loaded(makeLog(3000));
  Fault drop{100, FaultKind::Drop, 500};
  auto before = dump(p.snapshot(400, std::array{drop}));
  p.snapshot(2500, std::array{drop});  // đi qua chỗ rút dây, tới DTC đã xác nhận
  p.snapshot(1500, std::array{drop});
  EXPECT_EQ(dump(p.snapshot(400, std::array{drop})), before);

  auto fresh = loaded(makeLog(3000));
  EXPECT_EQ(dump(fresh.snapshot(400, std::array{drop})), before);
  EXPECT_EQ(msg(p.snapshot(400, std::array{drop}), 100).status, Status::Ok);
  EXPECT_TRUE(p.snapshot(400, std::array{drop}).dtcs.empty());
}

TEST(SnapshotThuan, ThoiDiemNgoaiKhoangDuocKep) {
  auto p = loaded(makeLog(3000));
  EXPECT_EQ(dump(p.snapshot(-5, {})), dump(p.snapshot(0, {})));
  EXPECT_EQ(dump(p.snapshot(99999, {})), dump(p.snapshot(3000, {})));
  EXPECT_EQ(p.snapshot(99999, {}).atMs, 3000);
}

TEST(SnapshotThuan, VetTocDoChiLayMauOkVaNanChoNoiMatTin) {
  auto p = loaded(makeLog(1000));  // SPEEDO dừng sau 1000 ms trong log 3000 ms
  auto v = p.trace("SPEED", 100, 31);  // mỗi điểm cách 100 ms
  ASSERT_EQ(v.size(), 31u);
  EXPECT_FALSE(std::isnan(v[10]));
  EXPECT_TRUE(std::isnan(v[30]));
  EXPECT_TRUE(p.trace("KHONG_CO", 100, 5).empty());
}
