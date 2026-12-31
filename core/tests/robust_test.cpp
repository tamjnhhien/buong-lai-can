#include "helpers.hpp"

// ---------- Dòng log hỏng ----------
TEST(DongLogHong, BoQuaDongHongVaGhiSoThuTu) {
  std::string log =
      "(0.000000) can0 064#0000000000000000\n"   // 1 tốt
      "rác rưởi\n"                                // 2
      "(abc) can0 064#0000000000000000\n"         // 3 thời gian sai
      "\n"                                        // 4 dòng trống không phải lỗi
      "(0.010000) can0 064#000000000000000\n"     // 5 số hex lẻ
      "(0.020000) can0 064#00ZZ\n"                // 6 ký tự không phải hex
      "(0.030000) can0\n"                         // 7 thiếu khung
      "(0.040000) can0 064#000000000000000000\n"  // 8 quá 8 byte
      "(0.050000) can0 064#0000000000000000 dư\n" // 9 thừa chữ
      "(0.060000) can0 064#0000000000000000\n";   // 10 tốt
  Player p;
  auto r = p.load(kDbc, log);
  ASSERT_EQ(r.error, LoadError::None);
  EXPECT_EQ(r.badLines, (std::vector<int>{2, 3, 5, 6, 7, 8, 9}));
  EXPECT_EQ(r.frames, 2u);
  EXPECT_DOUBLE_EQ(r.durationMs, 60);
}

TEST(DongLogHong, ToanDongHongThiEmptyLog) {
  Player p;
  auto r = p.load(kDbc, "xin chào\nhỏng\n");
  EXPECT_EQ(r.error, LoadError::EmptyLog);
  EXPECT_EQ(p.load(kDbc, "").error, LoadError::EmptyLog);
}

TEST(DongLogHong, MocKhongLaKhungDauTienVaKhungLonXon) {
  Player p;
  auto r = p.load(kDbc, line(5000, 0x64, speedFrame(0)) + line(4000, 0x64, speedFrame(10)));
  ASSERT_EQ(r.error, LoadError::None);
  EXPECT_DOUBLE_EQ(r.durationMs, 1000);  // sắp xếp lại theo thời gian, mốc 0 là khung sớm nhất
}

TEST(DongLogHong, KhungKhongCoTrongDbcBiBoQuaNhungVanDem) {
  Player p;
  auto r = p.load(kDbc, line(0, 0x7FF, {}) + line(10, 0x64, speedFrame(10)));
  ASSERT_EQ(r.error, LoadError::None);
  EXPECT_EQ(r.frames, 2u);
}

// ---------- DBC hỏng ----------
TEST(DbcHong, ThieuDlcBaoDungDong) {
  int err = -1;
  EXPECT_FALSE(parseDbc("VERSION \"\"\n\nBO_ 1 A: X\n", err));
  EXPECT_EQ(err, 3);
}

TEST(DbcHong, TinHieuMoCoiKhongThuocThongDiepNao) {
  int err = -1;
  EXPECT_FALSE(parseDbc("SG_ S : 0|8@1+ (1,0) [0|0] \"\" X\n", err));
  EXPECT_EQ(err, 1);
}

TEST(DbcHong, HeSoKhongPhaiSo) {
  int err = -1;
  EXPECT_FALSE(parseDbc("BO_ 1 A: 8 X\n SG_ S : 0|8@1+ (abc,0) [0|0] \"\" X\n", err));
  EXPECT_EQ(err, 2);
}

TEST(DbcHong, TrungIdVaChuKyAm) {
  int err = -1;
  EXPECT_FALSE(parseDbc("BO_ 1 A: 8 X\nBO_ 1 B: 8 X\n", err));
  EXPECT_EQ(err, 2);
  EXPECT_FALSE(parseDbc("BO_ 1 A: 8 X\nBA_ \"GenMsgCycleTime\" BO_ 1 -5;\n", err));
  EXPECT_EQ(err, 2);
}

TEST(DbcHong, KhongCoThongDiepNaoThiLoiDongKhong) {
  int err = -1;
  EXPECT_FALSE(parseDbc("VERSION \"\"\n", err));
  EXPECT_EQ(err, 0);
}

TEST(DbcHong, LoadTraLoiBadDbcVaGiuNguyenPlayerCu) {
  auto p = loaded(makeLog(3000));
  auto before = dump(p.snapshot(1000, {}));
  EXPECT_EQ(p.load("BO_ 1 A:\n", makeLog(10)).error, LoadError::BadDbc);
  EXPECT_EQ(dump(p.snapshot(1000, {})), before);
}

TEST(DbcHong, DbcKhongCoThuocTinhThiChuKyBangKhong) {
  int err;
  auto m = *parseDbc("BO_ 1 A: 8 X\n SG_ S : 0|8@1+ (1,0) [0|0] \"\" X\n", err);
  EXPECT_EQ(m[0].periodMs, 0);
}
