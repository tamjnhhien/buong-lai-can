// Lõi giải mã khung CAN. Thuần C++20: không gọi giao diện, mạng hay đồng hồ hệ thống.
#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace can {

enum class ByteOrder { Intel, Motorola };
enum class FaultKind { Drop, BadChecksum };
enum class Status { Ok, Stale, BadChecksum, NeverSeen };
enum class DtcState { Pending, Confirmed };

struct Signal {
  std::string name;
  uint32_t messageId = 0;
  int startBit = 0;
  int length = 0;
  ByteOrder order = ByteOrder::Intel;
  bool isSigned = false;
  double factor = 1;
  double offset = 0;
  std::string unit;
  std::vector<int> cells;  // ô bit, bit cao nhất trước (xem contract/core.d.ts)
};

struct DbcMessage {
  uint32_t id = 0;
  std::string name;
  int dlc = 8;
  int periodMs = 0;
  std::string dtcLost, dtcInvalid;
  std::vector<Signal> signals;
  int checksumSignal = -1;  // chỉ số tín hiệu CHECKSUM, -1 nếu không có
};

struct CanFrame {
  int64_t tUs = 0;  // micro giây tính từ khung đầu tiên
  std::array<uint8_t, 8> data{};
  uint8_t dlc = 0;
};

struct Fault {
  uint32_t messageId = 0;
  FaultKind kind = FaultKind::Drop;
  double fromMs = 0;
};

struct FaultCode {
  std::string code;
  uint32_t messageId = 0;
  DtcState state = DtcState::Pending;
  double sinceMs = 0;
};

struct MessageState {
  uint32_t id = 0;
  std::string name;
  Status status = Status::NeverSeen;
  std::vector<uint8_t> bytes;
  double ageMs = -1;  // -1 khi chưa từng thấy khung nào
};

struct SignalState {
  std::string name;
  uint32_t messageId = 0;
  int64_t raw = 0;
  std::optional<double> value;
  std::vector<int> cells;
};

struct Snapshot {
  double atMs = 0;
  std::vector<MessageState> messages;
  std::vector<SignalState> signals;
  std::vector<FaultCode> dtcs;
};

enum class LoadError { None, BadDbc, EmptyLog };

struct LoadResult {
  LoadError error = LoadError::None;
  int line = 0;  // dòng DBC hỏng (BadDbc)
  size_t frames = 0;
  double durationMs = 0;
  std::vector<int> badLines;  // dòng log không đọc được, tính từ 1
};

// Giải mã DBC. Trả về dòng hỏng (từ 1) qua errLine khi thất bại.
std::optional<std::vector<DbcMessage>> parseDbc(std::string_view text, int& errLine);

// Đọc một dòng candump `(giây.micro) can0 2B4#C816...`. Dòng hỏng thì trả nullopt.
struct LogLine { int64_t tUs; uint32_t id; CanFrame frame; };
std::optional<LogLine> parseLogLine(std::string_view line);

// Giá trị thô của tín hiệu trong khung; không nhìn ra ngoài dlc.
int64_t extractRaw(const Signal& s, std::span<const uint8_t> data);

class Player {
 public:
  LoadResult load(std::string_view dbcText, std::string_view logText);
  // Hàm thuần: kết quả chỉ phụ thuộc atMs và faults, không phụ thuộc lần gọi trước.
  Snapshot snapshot(double atMs, std::span<const Fault> faults) const;
  std::vector<double> trace(std::string_view signal, uint32_t messageId, int points) const;
  double durationMs() const { return durationUs_ / 1000.0; }
  const std::vector<DbcMessage>& messages() const { return messages_; }

 private:
  struct Stream {
    std::vector<CanFrame> frames;
    std::vector<int> prevGood;      // chỉ số khung đúng kiểm tổng gần nhất tới i, -1 nếu chưa có
    std::vector<int> prevFlipGood;  // như trên nhưng khi byte 7 bị XOR 0x5A
  };
  struct View;  // một thông điệp tại một thời điểm, sau khi áp lỗi
  View view(size_t msg, int64_t atUs, std::span<const Fault> faults) const;
  void fillSignals(size_t msg, const View& v, std::vector<SignalState>& out) const;

  std::vector<DbcMessage> messages_;
  std::vector<Stream> streams_;
  int64_t durationUs_ = 0;
};

}  // namespace can
