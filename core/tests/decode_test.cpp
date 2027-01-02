#include "helpers.hpp"

// ---------- Giải mã bit ----------
TEST(GiaiMaBit, IntelVaMotorolaCungMotChuoiByteNhungKhacThuTu) {
  auto dbc = R"(BO_ 1 A: 8 X
 SG_ I : 0|16@1+ (1,0) [0|0] "" X
 SG_ M : 7|16@0+ (1,0) [0|0] "" X
)";
  std::array<uint8_t, 8> d{0x12, 0x34, 0, 0, 0, 0, 0, 0};
  Player p;
  ASSERT_EQ(p.load(dbc, line(0, 1, d)).error, LoadError::None);
  auto s = p.snapshot(0, {});
  EXPECT_EQ(sig(s, "I").raw, 0x3412);  // Intel: byte thấp đứng trước
  EXPECT_EQ(sig(s, "M").raw, 0x1234);  // Motorola: byte cao đứng trước
}

TEST(GiaiMaBit, ONhoBitDanhSoTraiSangPhaiBitCaoTruoc) {
  int err;
  auto m = *parseDbc(R"(BO_ 1 A: 8 X
 SG_ I : 0|16@1+ (1,0) [0|0] "" X
 SG_ M : 7|16@0+ (1,0) [0|0] "" X
 SG_ Q : 4|4@1+ (1,0) [0|0] "" X
)", err);
  EXPECT_EQ(m[0].signals[0].cells.front(), 8);  // Intel: bit 15 là bit cao nhất, nằm ở byte 1
  EXPECT_EQ(m[0].signals[0].cells.back(), 7);
  EXPECT_EQ(m[0].signals[1].cells.front(), 0);  // Motorola: bit 7 của byte 0 đứng đầu
  EXPECT_EQ(m[0].signals[1].cells.back(), 15);
  EXPECT_EQ(m[0].signals[2].cells, (std::vector<int>{0, 1, 2, 3}));  // bit 7 là ô đầu tiên bên trái
}

TEST(GiaiMaBit, SoCoDauIntelVaMotorola) {
  auto dbc = R"(BO_ 1 A: 8 X
 SG_ I8 : 0|8@1- (1,0) [0|0] "" X
 SG_ M16 : 15|16@0- (1,0) [0|0] "" X
 SG_ I4 : 12|4@1- (2,10) [0|0] "" X
)";
  std::array<uint8_t, 8> d{0xFF, 0xFF, 0xFE, 0x00, 0, 0, 0, 0};
  Player p;
  ASSERT_EQ(p.load(dbc, line(0, 1, d)).error, LoadError::None);
  auto s = p.snapshot(0, {});
  EXPECT_EQ(sig(s, "I8").raw, -1);
  EXPECT_EQ(sig(s, "M16").raw, -2);  // byte 1 = 0xFF đứng trước, byte 2 = 0xFE: 0xFFFE
  EXPECT_EQ(sig(s, "I4").raw, -1);   // nửa cao byte 1 là 0xF
  EXPECT_DOUBLE_EQ(*sig(s, "I4").value, -1 * 2 + 10);  // mở rộng dấu trước, nhân hệ số sau
}

TEST(GiaiMaBit, TinHieuVatQuaNhieuByte) {
  auto dbc = R"(BO_ 1 A: 8 X
 SG_ I : 4|12@1+ (1,0) [0|0] "" X
 SG_ M : 11|12@0+ (1,0) [0|0] "" X
)";
  std::array<uint8_t, 8> d{0xAB, 0xCD, 0xEF, 0, 0, 0, 0, 0};
  Player p;
  ASSERT_EQ(p.load(dbc, line(0, 1, d)).error, LoadError::None);
  auto s = p.snapshot(0, {});
  EXPECT_EQ(sig(s, "I").raw, 0xCDA);  // nửa cao byte 0 làm 4 bit thấp, byte 1 làm 8 bit cao
  EXPECT_EQ(sig(s, "M").raw, 0xDEF);  // nửa thấp byte 1 rồi cả byte 2
}

TEST(GiaiMaBit, TinHieuDaiHonDlcBiTuChoi) {
  int err = 0;
  EXPECT_FALSE(parseDbc("BO_ 1 A: 2 X\n SG_ T : 8|16@1+ (1,0) [0|0] \"\" X\n", err));
  EXPECT_EQ(err, 2);
}
