#include "can_core.hpp"

#include <algorithm>
#include <charconv>
#include <cctype>
#include <cmath>
#include <cstring>
#include <cstdlib>
#include <limits>

namespace can {
namespace {

constexpr int kStaleCycles = 5;
constexpr int64_t kConfirmUs = 1'000'000;
constexpr uint8_t kBadChecksumMask = 0x5A;
constexpr int64_t kNever = std::numeric_limits<int64_t>::max();

std::string_view trim(std::string_view s) {
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r')) s.remove_prefix(1);
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
  return s;
}

// Con trỏ đọc nhỏ cho DBC; mọi hàm trả false khi gặp ký tự không đúng chỗ.
struct Cursor {
  std::string_view s;
  void skipSpace() { while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1); }
  bool eat(char c) { skipSpace(); if (s.empty() || s.front() != c) return false; s.remove_prefix(1); return true; }
  bool peek(char c) { skipSpace(); return !s.empty() && s.front() == c; }
  std::string_view word(std::string_view stops) {
    skipSpace();
    size_t n = 0;
    while (n < s.size() && stops.find(s[n]) == std::string_view::npos) ++n;
    auto w = s.substr(0, n);
    s.remove_prefix(n);
    return w;
  }
  bool integer(int64_t& out) {
    skipSpace();
    auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), out);
    if (ec != std::errc()) return false;
    s.remove_prefix(size_t(p - s.data()));
    return true;
  }
  bool number(double& out) {
    skipSpace();
    // strtod cần chuỗi kết thúc bằng NUL, nên chép một đoạn ngắn ra trước.
    size_t n = 0;
    while (n < s.size() && (std::isdigit((unsigned char)s[n]) || std::strchr("+-.eE", s[n]))) ++n;
    if (n == 0 || n > 40) return false;
    std::string tmp(s.substr(0, n));
    char* end = nullptr;
    out = std::strtod(tmp.c_str(), &end);
    if (end != tmp.c_str() + n || !std::isfinite(out)) return false;
    s.remove_prefix(n);
    return true;
  }
};

bool parseSignalLine(std::string_view rest, uint32_t msgId, int dlc, Signal& sg) {
  Cursor c{rest};
  auto name = c.word(" \t:");
  if (name.empty()) return false;
  if (!c.peek(':')) c.word(" \t:");  // bỏ cờ multiplexer (M, m0) nếu có
  if (!c.eat(':')) return false;
  int64_t start, len;
  if (!c.integer(start) || !c.eat('|') || !c.integer(len) || !c.eat('@')) return false;
  c.skipSpace();
  if (c.s.size() < 2) return false;
  char ord = c.s[0], sign = c.s[1];
  c.s.remove_prefix(2);
  if ((ord != '0' && ord != '1') || (sign != '+' && sign != '-')) return false;
  double factor, offset;
  if (!c.eat('(') || !c.number(factor) || !c.eat(',') || !c.number(offset) || !c.eat(')')) return false;
  if (len < 1 || len > 64 || start < 0) return false;

  sg.name = std::string(name);
  sg.messageId = msgId;
  sg.startBit = int(start);
  sg.length = int(len);
  sg.order = ord == '1' ? ByteOrder::Intel : ByteOrder::Motorola;
  sg.isSigned = sign == '-';
  sg.factor = factor;
  sg.offset = offset;
  if (auto q = c.s.find('"'); q != std::string_view::npos) {
    auto end = c.s.find('"', q + 1);
    if (end == std::string_view::npos) return false;
    sg.unit = std::string(c.s.substr(q + 1, end - q - 1));
  }

  // Intel đếm bit lên từ bit thấp nhất; Motorola đi xuống rồi nhảy sang byte kế tiếp ở bit 0.
  sg.cells.clear();
  int limit = dlc * 8;
  auto cell = [](int b) { return (b / 8) * 8 + (7 - b % 8); };
  if (sg.order == ByteOrder::Intel) {
    for (int i = sg.length - 1; i >= 0; --i) sg.cells.push_back(cell(sg.startBit + i));
  } else {
    int b = sg.startBit;
    for (int i = 0; i < sg.length; ++i) {
      sg.cells.push_back(cell(b));
      b = (b % 8 == 0) ? b + 15 : b - 1;
    }
  }
  return std::all_of(sg.cells.begin(), sg.cells.end(), [&](int x) { return x >= 0 && x < limit; });
}

bool hexValue(char c, int& v) {
  if (c >= '0' && c <= '9') v = c - '0';
  else if (c >= 'a' && c <= 'f') v = c - 'a' + 10;
  else if (c >= 'A' && c <= 'F') v = c - 'A' + 10;
  else return false;
  return true;
}

bool checksumOk(const DbcMessage& m, const CanFrame& f, bool flipped) {
  if (m.checksumSignal < 0) return true;
  if (f.dlc < 8) return false;
  uint8_t x = 0;
  for (int i = 0; i < 7; ++i) x ^= f.data[i];
  uint8_t b7 = flipped ? uint8_t(f.data[7] ^ kBadChecksumMask) : f.data[7];
  return b7 == x;
}

}  // namespace

std::optional<std::vector<DbcMessage>> parseDbc(std::string_view text, int& errLine) {
  std::vector<DbcMessage> msgs;
  int lineNo = 0;
  bool inMessage = false;
  auto fail = [&](int l) { errLine = l; return std::nullopt; };
  auto find = [&](uint32_t id) -> DbcMessage* {
    for (auto& m : msgs) if (m.id == id) return &m;
    return nullptr;
  };

  while (!text.empty()) {
    auto nl = text.find('\n');
    auto line = trim(text.substr(0, nl));
    text = nl == std::string_view::npos ? std::string_view{} : text.substr(nl + 1);
    ++lineNo;

    if (line.starts_with("BO_ ")) {
      Cursor c{line.substr(4)};
      int64_t id, dlc;
      if (!c.integer(id)) return fail(lineNo);
      auto name = c.word(" \t:");
      if (name.empty() || !c.eat(':') || !c.integer(dlc)) return fail(lineNo);
      if (id < 0 || id > 0xFFFFFFFFLL || dlc < 0 || dlc > 8 || find(uint32_t(id))) return fail(lineNo);
      DbcMessage m;
      m.id = uint32_t(id);
      m.name = std::string(name);
      m.dlc = int(dlc);
      msgs.push_back(std::move(m));
      inMessage = true;
    } else if (line.starts_with("SG_ ")) {
      if (!inMessage) return fail(lineNo);
      auto& m = msgs.back();
      Signal sg;
      if (!parseSignalLine(line.substr(4), m.id, m.dlc, sg)) return fail(lineNo);
      if (sg.name == "CHECKSUM") m.checksumSignal = int(m.signals.size());
      m.signals.push_back(std::move(sg));
    } else if (line.starts_with("BA_ ")) {
      Cursor c{line.substr(4)};
      if (!c.eat('"')) continue;
      auto attr = c.word("\"");
      if (!c.eat('"')) return fail(lineNo);
      bool isCycle = attr == "GenMsgCycleTime", isLost = attr == "DtcLost", isInvalid = attr == "DtcInvalid";
      if (!isCycle && !isLost && !isInvalid) continue;
      if (c.word(" \t") != "BO_") continue;  // thuộc tính của tín hiệu hay nút: bỏ qua
      int64_t id;
      if (!c.integer(id)) return fail(lineNo);
      std::string value;
      if (isCycle) {
        int64_t ms;
        if (!c.integer(ms) || ms < 0) return fail(lineNo);
        if (auto* m = find(uint32_t(id))) m->periodMs = int(ms);
      } else {
        if (!c.eat('"')) return fail(lineNo);
        auto code = c.word("\"");
        if (!c.eat('"')) return fail(lineNo);
        if (auto* m = find(uint32_t(id))) (isLost ? m->dtcLost : m->dtcInvalid) = std::string(code);
      }
    }
  }
  if (msgs.empty()) return fail(0);
  return msgs;
}

std::optional<LogLine> parseLogLine(std::string_view line) {
  line = trim(line);
  if (line.empty() || line.front() != '(') return std::nullopt;
  size_t close = line.find(')');
  if (close == std::string_view::npos) return std::nullopt;

  auto stamp = line.substr(1, close - 1);
  size_t dot = stamp.find('.');
  auto secs = stamp.substr(0, dot);
  auto frac = dot == std::string_view::npos ? std::string_view{} : stamp.substr(dot + 1);
  int64_t sec = 0;
  if (secs.empty() || frac.size() > 9) return std::nullopt;
  auto [p, ec] = std::from_chars(secs.data(), secs.data() + secs.size(), sec);
  if (ec != std::errc() || p != secs.data() + secs.size()) return std::nullopt;
  int64_t micro = 0;
  for (size_t i = 0; i < 6; ++i) {
    micro *= 10;
    if (i < frac.size()) {
      if (frac[i] < '0' || frac[i] > '9') return std::nullopt;
      micro += frac[i] - '0';
    }
  }
  for (size_t i = 6; i < frac.size(); ++i) if (frac[i] < '0' || frac[i] > '9') return std::nullopt;

  Cursor c{line.substr(close + 1)};
  if (c.word(" \t").empty()) return std::nullopt;  // tên giao diện, ví dụ can0
  auto frame = c.word(" \t");
  c.skipSpace();
  if (!c.s.empty() || frame.empty()) return std::nullopt;
  size_t hash = frame.find('#');
  if (hash == std::string_view::npos || hash == 0 || hash > 8) return std::nullopt;

  LogLine out{};
  out.tUs = sec * 1'000'000 + micro;
  uint32_t id = 0;
  for (char ch : frame.substr(0, hash)) {
    int v;
    if (!hexValue(ch, v)) return std::nullopt;
    id = id << 4 | uint32_t(v);
  }
  out.id = id;
  auto data = frame.substr(hash + 1);
  if (data.size() % 2 != 0 || data.size() > 16) return std::nullopt;
  for (size_t i = 0; i < data.size(); i += 2) {
    int hi, lo;
    if (!hexValue(data[i], hi) || !hexValue(data[i + 1], lo)) return std::nullopt;
    out.frame.data[i / 2] = uint8_t(hi << 4 | lo);
  }
  out.frame.dlc = uint8_t(data.size() / 2);
  return out;
}

int64_t extractRaw(const Signal& s, std::span<const uint8_t> data) {
  uint64_t u = 0;
  for (int cell : s.cells) {
    size_t byte = size_t(cell / 8);
    int bit = byte < data.size() ? (data[byte] >> (7 - cell % 8)) & 1 : 0;
    u = u << 1 | uint64_t(bit);
  }
  if (s.isSigned && s.length < 64 && (u >> (s.length - 1) & 1)) u |= ~uint64_t(0) << s.length;
  return int64_t(u);
}

LoadResult Player::load(std::string_view dbcText, std::string_view logText) {
  LoadResult res;
  int errLine = 0;
  auto dbc = parseDbc(dbcText, errLine);
  if (!dbc) {
    res.error = LoadError::BadDbc;
    res.line = errLine;
    return res;
  }

  std::vector<LogLine> lines;
  int lineNo = 0;
  while (!logText.empty()) {
    auto nl = logText.find('\n');
    auto line = logText.substr(0, nl);
    logText = nl == std::string_view::npos ? std::string_view{} : logText.substr(nl + 1);
    ++lineNo;
    if (trim(line).empty()) continue;
    if (auto parsed = parseLogLine(line)) lines.push_back(*parsed);
    else res.badLines.push_back(lineNo);
  }
  if (lines.empty()) {
    res.error = LoadError::EmptyLog;
    return res;
  }

  std::stable_sort(lines.begin(), lines.end(), [](auto& a, auto& b) { return a.tUs < b.tUs; });
  int64_t t0 = lines.front().tUs;

  messages_ = std::move(*dbc);
  streams_.assign(messages_.size(), {});
  for (auto& l : lines) {
    for (size_t i = 0; i < messages_.size(); ++i) {
      if (messages_[i].id != l.id) continue;
      l.frame.tUs = l.tUs - t0;
      streams_[i].frames.push_back(l.frame);
      break;
    }
  }
  for (size_t i = 0; i < messages_.size(); ++i) {
    auto& st = streams_[i];
    int good = -1, flip = -1;
    for (size_t k = 0; k < st.frames.size(); ++k) {
      if (checksumOk(messages_[i], st.frames[k], false)) good = int(k);
      if (checksumOk(messages_[i], st.frames[k], true)) flip = int(k);
      st.prevGood.push_back(good);
      st.prevFlipGood.push_back(flip);
    }
  }
  durationUs_ = lines.back().tUs - t0;
  res.frames = lines.size();
  res.durationMs = durationUs_ / 1000.0;
  return res;
}

struct Player::View {
  Status status = Status::NeverSeen;
  int last = -1, good = -1;
  bool lastFlipped = false, goodFlipped = false;
  int64_t ageUs = 0;
  int64_t sinceUs = 0;
};

Player::View Player::view(size_t msg, int64_t atUs, std::span<const Fault> faults) const {
  const auto& m = messages_[msg];
  const auto& st = streams_[msg];
  int64_t dropFrom = kNever, badFrom = kNever;
  for (const auto& f : faults) {
    if (f.messageId != m.id) continue;
    int64_t from = std::llround(f.fromMs * 1000);
    int64_t& target = f.kind == FaultKind::Drop ? dropFrom : badFrom;
    target = std::min(target, from);
  }
  auto firstAtOrAfter = [&](int64_t t) {
    return int(std::lower_bound(st.frames.begin(), st.frames.end(), t, [](const CanFrame& f, int64_t v) { return f.tUs < v; }) - st.frames.begin());
  };

  View v;
  int last = int(std::upper_bound(st.frames.begin(), st.frames.end(), atUs, [](int64_t t, const CanFrame& f) { return t < f.tUs; }) - st.frames.begin()) - 1;
  if (dropFrom != kNever) last = std::min(last, firstAtOrAfter(dropFrom) - 1);
  if (last < 0) return v;

  int badIdx = badFrom == kNever ? int(st.frames.size()) : firstAtOrAfter(badFrom);
  int good;
  if (badIdx > last) {
    good = st.prevGood[last];
  } else {
    int flipped = st.prevFlipGood[last];
    good = flipped >= badIdx ? flipped : (badIdx > 0 ? st.prevGood[badIdx - 1] : -1);
  }
  v.last = last;
  v.good = good;
  v.lastFlipped = last >= badIdx;
  v.goodFlipped = good >= badIdx;
  v.ageUs = atUs - st.frames[last].tUs;

  const int64_t limit = int64_t(kStaleCycles) * m.periodMs * 1000;
  int64_t goodAge = good >= 0 ? atUs - st.frames[good].tUs : 0;
  if (m.periodMs == 0) v.status = good >= 0 ? Status::Ok : Status::BadChecksum;
  else if (good >= 0 && goodAge <= limit) v.status = Status::Ok;
  // Khung đầu tiên đã sai kiểm tổng thì chưa đủ 5 chu kỳ để kết luận: coi như chưa có khung tốt nào.
  else if (good < 0 && atUs - st.frames[0].tUs <= limit) v.status = Status::NeverSeen;
  else v.status = v.ageUs <= limit ? Status::BadChecksum : Status::Stale;

  // Không OK liên tục kể từ lúc khung tốt cuối cùng quá hạn.
  v.sinceUs = m.periodMs == 0 ? 0 : (good >= 0 ? st.frames[good].tUs : st.frames[0].tUs) + limit;
  return v;
}

void Player::fillSignals(size_t msg, const View& v, std::vector<SignalState>& out) const {
  const auto& m = messages_[msg];
  std::array<uint8_t, 8> data{};
  if (v.good >= 0) {
    data = streams_[msg].frames[v.good].data;
    if (v.goodFlipped) data[7] ^= kBadChecksumMask;
  }
  for (const auto& sg : m.signals) {
    SignalState s;
    s.name = sg.name;
    s.messageId = sg.messageId;
    s.cells = sg.cells;
    if (v.good >= 0) {
      s.raw = extractRaw(sg, data);
      // Chỉ trả số khi thông điệp còn OK: số cũ không được giữ lại.
      if (v.status == Status::Ok) s.value = double(s.raw) * sg.factor + sg.offset;
    }
    out.push_back(std::move(s));
  }
}

Snapshot Player::snapshot(double atMs, std::span<const Fault> faults) const {
  Snapshot snap;
  if (!(atMs > 0)) atMs = 0;
  atMs = std::min(atMs, durationMs());
  snap.atMs = atMs;
  int64_t atUs = std::llround(atMs * 1000);

  for (size_t i = 0; i < messages_.size(); ++i) {
    const auto& m = messages_[i];
    View v = view(i, atUs, faults);
    MessageState ms;
    ms.id = m.id;
    ms.name = m.name;
    ms.status = v.status;
    if (v.last >= 0) {
      const auto& f = streams_[i].frames[v.last];
      ms.bytes.assign(f.data.begin(), f.data.begin() + f.dlc);
      if (v.lastFlipped && f.dlc >= 8) ms.bytes[7] ^= kBadChecksumMask;
      ms.ageMs = v.ageUs / 1000.0;
    }
    snap.messages.push_back(std::move(ms));
    fillSignals(i, v, snap.signals);

    if (v.status == Status::Stale || v.status == Status::BadChecksum) {
      const auto& code = v.status == Status::Stale ? m.dtcLost : m.dtcInvalid;
      if (!code.empty()) {
        snap.dtcs.push_back({code, m.id, atUs - v.sinceUs >= kConfirmUs ? DtcState::Confirmed : DtcState::Pending, v.sinceUs / 1000.0});
      }
    }
  }
  return snap;
}

std::vector<double> Player::trace(std::string_view signal, uint32_t messageId, int points) const {
  std::vector<double> out;
  for (size_t i = 0; i < messages_.size(); ++i) {
    if (messages_[i].id != messageId) continue;
    auto it = std::find_if(messages_[i].signals.begin(), messages_[i].signals.end(), [&](auto& s) { return s.name == signal; });
    if (it == messages_[i].signals.end() || points <= 0) return out;
    for (int p = 0; p < points; ++p) {
      int64_t at = points == 1 ? 0 : durationUs_ * p / (points - 1);
      View v = view(i, at, {});
      if (v.status != Status::Ok) { out.push_back(std::nan("")); continue; }
      auto data = streams_[i].frames[v.good].data;
      out.push_back(double(extractRaw(*it, data)) * it->factor + it->offset);
    }
    return out;
  }
  return out;
}

}  // namespace can
