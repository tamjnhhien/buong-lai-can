// Cầu nối Embind: chuyển kết quả của lõi thành đối tượng JavaScript đúng hình contract/core.d.ts.
#include <emscripten/bind.h>
#include <emscripten/val.h>

#include <cmath>

#include "can_core.hpp"

using emscripten::val;

namespace {

val toArray(const std::vector<int>& v) {
  val a = val::array();
  for (size_t i = 0; i < v.size(); ++i) a.set(i, v[i]);
  return a;
}

const char* statusName(can::Status s) {
  switch (s) {
    case can::Status::Ok: return "OK";
    case can::Status::Stale: return "STALE";
    case can::Status::BadChecksum: return "BAD_CHECKSUM";
    case can::Status::NeverSeen: return "NEVER_SEEN";
  }
  return "NEVER_SEEN";
}

class Engine {
 public:
  val load(const std::string& dbc, const std::string& log) {
    auto r = player_.load(dbc, log);
    val out = val::object();
    if (r.error != can::LoadError::None) {
      out.set("ok", false);
      out.set("error", r.error == can::LoadError::BadDbc ? "BAD_DBC" : "EMPTY_LOG");
      out.set("line", r.line);
      return out;
    }
    out.set("ok", true);
    val msgs = val::array();
    for (const auto& m : player_.messages()) {
      val mi = val::object();
      mi.set("id", m.id);
      mi.set("name", m.name);
      mi.set("dlc", m.dlc);
      mi.set("periodMs", m.periodMs);
      val sigs = val::array();
      for (const auto& s : m.signals) {
        val si = val::object();
        si.set("name", s.name);
        si.set("messageId", s.messageId);
        si.set("startBit", s.startBit);
        si.set("length", s.length);
        si.set("byteOrder", s.order == can::ByteOrder::Intel ? "INTEL" : "MOTOROLA");
        si.set("signed", s.isSigned);
        si.set("factor", s.factor);
        si.set("offset", s.offset);
        si.set("unit", s.unit);
        sigs.call<void>("push", si);
      }
      mi.set("signals", sigs);
      msgs.call<void>("push", mi);
    }
    out.set("messages", msgs);
    out.set("frames", double(r.frames));
    out.set("durationMs", r.durationMs);
    out.set("badLines", toArray(r.badLines));
    return out;
  }

  val snapshot(double atMs, const val& faultList) const {
    std::vector<can::Fault> faults;
    const unsigned n = faultList.isUndefined() || faultList.isNull() ? 0 : faultList["length"].as<unsigned>();
    for (unsigned i = 0; i < n; ++i) {
      val f = faultList[i];
      can::Fault c;
      c.messageId = f["messageId"].as<uint32_t>();
      c.kind = f["kind"].as<std::string>() == "DROP" ? can::FaultKind::Drop : can::FaultKind::BadChecksum;
      c.fromMs = f["fromMs"].as<double>();
      faults.push_back(c);
    }
    auto s = player_.snapshot(atMs, faults);

    val out = val::object();
    out.set("atMs", s.atMs);
    val msgs = val::array();
    for (const auto& m : s.messages) {
      val o = val::object();
      o.set("id", m.id);
      o.set("name", m.name);
      o.set("status", statusName(m.status));
      val bytes = val::array();
      for (size_t i = 0; i < m.bytes.size(); ++i) bytes.set(i, int(m.bytes[i]));
      o.set("bytes", bytes);
      o.set("ageMs", m.ageMs);
      msgs.call<void>("push", o);
    }
    out.set("messages", msgs);
    val sigs = val::array();
    for (const auto& g : s.signals) {
      val o = val::object();
      o.set("name", g.name);
      o.set("messageId", g.messageId);
      o.set("raw", double(g.raw));
      o.set("value", g.value ? val(*g.value) : val::null());
      o.set("cells", toArray(g.cells));
      sigs.call<void>("push", o);
    }
    out.set("signals", sigs);
    val dtcs = val::array();
    for (const auto& d : s.dtcs) {
      val o = val::object();
      o.set("code", d.code);
      o.set("messageId", d.messageId);
      o.set("state", d.state == can::DtcState::Confirmed ? "CONFIRMED" : "PENDING");
      o.set("sinceMs", d.sinceMs);
      dtcs.call<void>("push", o);
    }
    out.set("dtcs", dtcs);
    return out;
  }

  val trace(const std::string& name, uint32_t messageId, int points) const {
    auto v = player_.trace(name, messageId, points);
    val a = val::array();
    for (size_t i = 0; i < v.size(); ++i) a.set(i, v[i]);
    return a;
  }

 private:
  can::Player player_;
};

}  // namespace

EMSCRIPTEN_BINDINGS(can_core) {
  emscripten::class_<Engine>("Engine")
      .constructor<>()
      .function("load", &Engine::load)
      .function("snapshot", &Engine::snapshot)
      .function("trace", &Engine::trace);
}
