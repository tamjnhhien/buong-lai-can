#pragma once
#include <gtest/gtest.h>

#include <algorithm>
#include <array>

#include <cmath>
#include <cstdio>
#include <sstream>

#include "can_core.hpp"

using namespace can;

namespace testkit {

// Thông điệp 100 chu kỳ 10 ms có kiểm tổng; thông điệp 200 chu kỳ 0 chạy suốt để log dài đủ 3 giây.
inline const char* kDbc = R"(VERSION ""
BO_ 100 SPEEDO: 8 ECU
 SG_ SPEED : 0|16@1+ (0.01,0) [0|300] "km/h" X
 SG_ TEMP : 16|8@1+ (1,-40) [-40|215] "degC" X
 SG_ CHECKSUM : 56|8@1+ (1,0) [0|255] "" X
BO_ 200 CLOCK: 8 ECU
 SG_ TICK : 0|8@1+ (1,0) [0|255] "" X
BA_ "GenMsgCycleTime" BO_ 100 10;
BA_ "DtcLost" BO_ 100 "U0001";
BA_ "DtcInvalid" BO_ 100 "U0002";
)";

inline std::string hex(const std::array<uint8_t, 8>& d) {
  std::string s;
  char b[3];
  for (auto x : d) { std::snprintf(b, sizeof b, "%02X", x); s += b; }
  return s;
}

inline std::array<uint8_t, 8> speedFrame(int tMs, bool goodSum = true) {
  std::array<uint8_t, 8> d{};
  d[0] = uint8_t(tMs / 10 & 255);  // mỗi khung một số riêng để biết đang đọc khung nào
  d[2] = 112;
  uint8_t x = 0;
  for (int i = 0; i < 7; ++i) x ^= d[i];
  d[7] = goodSum ? x : uint8_t(x ^ 0x11);
  return d;
}

inline std::string line(int tMs, int id, const std::array<uint8_t, 8>& d) {
  char b[64];
  std::snprintf(b, sizeof b, "(%d.%06d) can0 %X#", tMs / 1000, tMs % 1000 * 1000, id);
  return b + hex(d) + "\n";
}

// Log: SPEEDO mỗi 10 ms trong [0, lastMs] (trừ các mốc hỏng), CLOCK mỗi 100 ms tới 3000.
inline std::string makeLog(int lastMs, std::vector<int> badSumAt = {}) {
  std::string out;
  for (int t = 0; t <= 3000; t += 10) {
    if (t <= lastMs) {
      bool bad = std::find(badSumAt.begin(), badSumAt.end(), t) != badSumAt.end();
      out += line(t, 0x64, speedFrame(t, !bad));
    }
    if (t % 100 == 0) out += line(t, 0xC8, {});
  }
  return out;
}

inline Player loaded(const std::string& log, const char* dbc = kDbc) {
  Player p;
  auto r = p.load(dbc, log);
  EXPECT_EQ(r.error, LoadError::None);
  return p;
}

inline const MessageState& msg(const Snapshot& s, uint32_t id) {
  for (auto& m : s.messages) if (m.id == id) return m;
  throw std::runtime_error("thiếu thông điệp");
}
inline const SignalState& sig(const Snapshot& s, const char* name) {
  for (auto& g : s.signals) if (g.name == name) return g;
  throw std::runtime_error("thiếu tín hiệu");
}

inline std::string dump(const Snapshot& s) {
  std::ostringstream o;
  o << s.atMs << '|';
  for (auto& m : s.messages) {
    o << m.id << ':' << int(m.status) << ':' << m.ageMs << ':';
    for (auto b : m.bytes) o << int(b) << ',';
    o << ';';
  }
  for (auto& g : s.signals) o << g.name << '=' << g.raw << '/' << (g.value ? *g.value : -9e9) << ';';
  for (auto& d : s.dtcs) o << d.code << int(d.state) << d.sinceMs << ';';
  return o.str();
}

}  // namespace testkit
using namespace testkit;

