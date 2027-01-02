import { openTrip, SPEED_SIGNAL, RPM_SIGNAL, GEAR_SIGNAL, COOLANT_SIGNAL } from "./core-client.js";
import { buildGauge, drawGauge, angleFor, SPEED_SPEC, RPM_SPEC, SWEEP } from "./gauge.js";
import { stepSpring, isSettled } from "./spring.js";

// Mọi con số hiển thị đều lấy từ lõi. File này chỉ xếp chúng lên màn hình.
const $ = (id) => document.getElementById(id);
const vn = (n, digits = 0) => n.toLocaleString("vi-VN", { minimumFractionDigits: digits, maximumFractionDigits: digits });
const hex = (n, width = 2) => n.toString(16).toUpperCase().padStart(width, "0");

const BYTE_LABEL = { COUNTER: "đếm", CHECKSUM: "tổng", COOLANT_TEMP: "nước", GEAR: "số" };
const STATUS_WORD = { STALE: "cũ", BAD_CHECKSUM: "sai kiểm tổng" };
const UNIT_VI = { rpm: "vòng/phút" };
const FLASH_MS = 300;

const reduceQuery = matchMedia("(prefers-reduced-motion: reduce)");
let reduceMotion = reduceQuery.matches;
reduceQuery.addEventListener("change", () => { reduceMotion = reduceQuery.matches; wake(); });

const els = {
  cau: $("cau"), bao: $("bao"), so: $("so"), nuoc: $("nuoc"), maLoi: $("ma-loi"), tenKhung: $("ten-khung"), pt1: $("pt1"), pt2: $("pt2"),
  bits: $("bits"), phat: $("phat"), rut: $("rut"), sai: $("sai"), gio: $("gio"), ghiLoi: $("ghi-loi"), tua: $("tua"),
  khung: $("khung"), vet: $("vet"), vetQua: $("vet-qua"), quaRect: $("qua-rect"), nutToc: $("nut-toc"), nutVong: $("nut-vong"),
};
const gauges = {
  toc: { button: els.nutToc, refs: buildGauge(els.nutToc, SPEED_SPEC), spring: { angle: -SWEEP, velocity: 0 }, max: 200, text: "" },
  vong: { button: els.nutVong, refs: buildGauge(els.nutVong, RPM_SPEC), spring: { angle: -SWEEP, velocity: 0 }, max: 8000, text: "" },
};

const state = { t: 21.4, playing: false, selected: "toc", fault: null };
let dragging = false;
let trip = null, raf = 0, lastFrame = 0, dirty = true, flashUntil = 0;
const textCache = new Map();
const setText = (el, text) => { if (textCache.get(el) !== text) { textCache.set(el, text); el.textContent = text; } };
const setClass = (el, name, on) => { if (el.classList.contains(name) !== on) el.classList.toggle(name, on); };

const faultList = () => (state.fault ? [{ messageId: SPEED_SIGNAL.messageId, kind: state.fault.kind, fromMs: state.fault.fromMs }] : []);
const signalOf = (snap, name, messageId) => snap.signals.find((s) => s.name === name && (messageId === undefined || s.messageId === messageId));
const infoOf = (sig) => trip.messages.find((m) => m.id === sig.messageId).signals.find((s) => s.name === sig.name);

/* ---------- dựng phần tĩnh ---------- */

function buildBits() {
  els.bits.textContent = "";
  return Array.from({ length: 8 }, () => {
    const col = document.createElement("div");
    col.innerHTML = `<div class="byte-dau"><b></b><span></span></div><div class="tam-bit"></div>`;
    const cells = Array.from({ length: 8 }, () => { const s = document.createElement("span"); s.className = "bit"; col.lastChild.append(s); return s; });
    els.bits.append(col);
    return { hex: col.querySelector("b"), label: col.querySelector("span"), cells };
  });
}
const bitCols = buildBits();
const lastBits = { messageId: null, bytes: [], changedAt: new Array(64).fill(-1e9) };

let rows = [];
function buildRows() {
  rows = trip.messages.map((m) => {
    const tr = document.createElement("tr");
    const cls = m.id === SPEED_SIGNAL.messageId ? "id-toc" : m.id === RPM_SIGNAL.messageId ? "id-vong" : "";
    tr.innerHTML = `<td class="${cls}">0x${hex(m.id, 3)}</td><td class="khung-ten">${m.name}</td><td class="hex"></td><td class="ck">${m.periodMs ? `${m.periodMs} ms` : "—"}</td><td class="tuoi"></td>`;
    els.khung.append(tr);
    return { id: m.id, hex: tr.children[2], age: tr.children[4] };
  });
}

function drawTrace() {
  const points = trip.trace(SPEED_SIGNAL, 601);
  let d = "M0 96";
  points.forEach((v, i) => { d += `L${((i / (points.length - 1)) * 600).toFixed(1)} ${(92 - (Number.isNaN(v) ? 0 : v) * 0.86).toFixed(1)}`; });
  d += "L600 96Z";
  els.vet.setAttribute("d", d);
  els.vetQua.setAttribute("d", d);
}

/* ---------- vẽ một khung hình ---------- */

function render(snap, now) {
  const speed = signalOf(snap, SPEED_SIGNAL.name, SPEED_SIGNAL.messageId);
  const rpm = signalOf(snap, RPM_SIGNAL.name, RPM_SIGNAL.messageId);
  const gear = signalOf(snap, GEAR_SIGNAL), coolant = signalOf(snap, COOLANT_SIGNAL);

  // Mất tin hoặc sai kiểm tổng: lõi trả value = null, kim về 0 và số thành "--".
  const speedText = speed.value === null ? "--" : vn(Math.round(speed.value));
  const rpmText = rpm.value === null ? "--" : vn(Math.round(rpm.value / 10) * 10);
  gauges.toc.target = angleFor(speed.value ?? 0, gauges.toc.max);
  gauges.vong.target = angleFor(rpm.value ?? 0, gauges.vong.max);
  gauges.toc.text = speedText;
  gauges.vong.text = rpmText;
  gauges.toc.refs.svg.setAttribute("aria-label", `Đồng hồ tốc độ ${speedText} ki lô mét giờ, bấm để xem bit`);
  gauges.vong.refs.svg.setAttribute("aria-label", `Đồng hồ vòng tua ${rpmText} vòng phút, bấm để xem bit`);

  setText(els.so, gear.value === null ? "–" : gear.value === 0 ? "N" : String(gear.value));
  setText(els.nuoc, `${coolant.value === null ? "--" : vn(coolant.value)}°`);

  const dtc = snap.dtcs[0];
  els.maLoi.hidden = !dtc;
  if (dtc) {
    const name = snap.messages.find((m) => m.id === dtc.messageId).name;
    setText(els.maLoi, `${dtc.code} · ${name} · ${dtc.state === "CONFIRMED" ? "đã xác nhận" : "chờ xác nhận"}`);
    setClass(els.maLoi, "cho", dtc.state !== "CONFIRMED");
  }

  const bad = snap.messages.find((m) => m.status !== "OK" && m.status !== "NEVER_SEEN");
  let sentence = "Bấm vào một đồng hồ để thấy những bit đang quay kim.";
  if (bad) {
    sentence = bad.status === "STALE"
      ? `${bad.name} im lặng ${vn(bad.ageMs / 1000, 1)} giây. Số cũ không còn đáng tin nên kim về 0.`
      : `${bad.name} sai kiểm tổng. Khung bị bỏ, kim về 0.`;
  }
  setText(els.cau, sentence);
  // Câu trên đổi số liên tục. Trình đọc màn hình chỉ cần nghe một lần khi tình trạng đổi.
  setText(els.bao, bad ? `${bad.name} ${bad.status === "STALE" ? "mất tin" : "sai kiểm tổng"}, kim về 0.` : "");
  setClass(els.cau, "sai", Boolean(bad));

  renderFrame(snap, state.selected === "toc" ? speed : rpm, now);
  renderRows(snap);

  const sec = snap.atMs / 1000;
  setText(els.gio, `${vn(sec, 1)} / ${vn(trip.durationMs / 1000, 1)} giây`);
  if (Number(els.tua.value) !== Number(sec.toFixed(1)) && !dragging) els.tua.value = sec.toFixed(1);
  els.tua.setAttribute("aria-valuetext", `${vn(sec, 1)} giây`);
  els.quaRect.setAttribute("width", ((sec / (trip.durationMs / 1000)) * 600).toFixed(1));

  if (state.fault) {
    const what = state.fault.kind === "DROP" ? "Dây ABS rút" : "Kiểm tổng ABS sai";
    setText(els.ghiLoi, `${what} từ ${vn(state.fault.fromMs / 1000, 1)} giây. Tua về trước mốc này thì xe chạy bình thường.`);
  } else setText(els.ghiLoi, "");
}

function renderFrame(snap, sig, now) {
  const info = infoOf(sig);
  const msg = snap.messages.find((m) => m.id === sig.messageId);
  const color = state.selected === "toc" ? "toc" : "vong";
  const mine = new Set(sig.cells);

  // Thứ tự byte theo bit cao → thấp cho thấy Intel hay Motorola: byte nào đứng trước thì mang bit cao.
  const byteOrder = [...new Set(sig.cells.map((c) => c >> 3))];
  setText(els.tenKhung, `0x${hex(msg.id, 3)} ${msg.name}, ${info.byteOrder === "INTEL" ? "byte thấp" : "byte cao"} đứng trước`);

  const sameMessage = lastBits.messageId === msg.id;
  bitCols.forEach((col, i) => {
    const byte = msg.bytes[i] ?? 0;
    const used = byteOrder.includes(i);
    setText(col.hex, hex(byte));
    col.hex.style.color = i === 7 && msg.status === "BAD_CHECKSUM" ? "#ff8d86" : used ? (color === "toc" ? "#ff7a1a" : "#35d0ba") : "";
    let label = "";
    if (used) label = byteOrder.length < 2 ? "" : i === byteOrder[0] ? "cao" : i === byteOrder.at(-1) ? "thấp" : "giữa";
    else {
      const other = snap.signals.find((s) => s.messageId === msg.id && BYTE_LABEL[s.name] && s.cells.some((c) => c >> 3 === i));
      label = other ? BYTE_LABEL[other.name] : "";
    }
    setText(col.label, label);
    col.cells.forEach((cell, k) => {
      const idx = i * 8 + k, bit = (byte >> (7 - k)) & 1;
      if (sameMessage && (lastBits.bytes[i] ?? 0) !== byte && ((lastBits.bytes[i] ?? 0) >> (7 - k) & 1) !== bit) lastBits.changedAt[idx] = now;
      setText(cell, String(bit));
      setClass(cell, "mot", bit === 1);
      setClass(cell, color, mine.has(idx));
      setClass(cell, color === "toc" ? "vong" : "toc", false);
      const flashing = now - lastBits.changedAt[idx] < FLASH_MS;
      setClass(cell, "doi", flashing);
      if (flashing) flashUntil = Math.max(flashUntil, lastBits.changedAt[idx] + FLASH_MS);
    });
  });
  lastBits.messageId = msg.id;
  lastBits.bytes = msg.bytes.slice();

  const width = Math.ceil(info.length / 4);
  const unit = UNIT_VI[info.unit] ?? info.unit;
  let formula = `0x${hex(Math.abs(sig.raw), width)} = ${vn(sig.raw)} × ${info.factor.toLocaleString("vi-VN", { maximumFractionDigits: 6 })}`;
  if (info.offset) formula += ` ${info.offset < 0 ? "−" : "+"} ${vn(Math.abs(info.offset))}`;
  setText(els.pt1, `${formula} =`);
  setText(els.pt2, sig.value === null ? "bỏ, không dùng" : `${vn(sig.value, 2)} ${unit}`);
  els.pt2.style.color = state.selected === "toc" ? "#ff7a1a" : "#35d0ba";
}

function renderRows(snap) {
  rows.forEach((row) => {
    const m = snap.messages.find((x) => x.id === row.id);
    setText(row.hex, m.bytes.map((b) => hex(b)).join(" ") || "—");
    const ok = m.status === "OK";
    setText(row.age, m.status === "NEVER_SEEN" ? "—" : `${vn(Math.round(m.ageMs))} ms${ok ? "" : ` · ${STATUS_WORD[m.status] ?? "chưa rõ"}`}`);
    setClass(row.age, "loi", !ok && m.status !== "NEVER_SEEN");
  });
}

/* ---------- vòng lặp ---------- */

function frame(now) {
  raf = 0;
  const dt = Math.min((now - lastFrame) / 1000, 0.1);
  lastFrame = now;
  if (state.playing) {
    state.t += dt;
    if (state.t >= trip.durationMs / 1000) state.t = 0;
    dirty = true;
  }
  const snap = trip.snapshot(state.t * 1000, faultList());
  render(snap, now);

  let moving = false;
  for (const [name, g] of Object.entries(gauges)) {
    g.spring = stepSpring(g.spring, g.target, dt, reduceMotion);
    drawGauge(g.refs, g.spring.angle, state.selected === name, g.text);
    if (!isSettled(g.spring, g.target)) moving = true;
  }
  dirty = false;
  if (state.playing || moving || now < flashUntil) raf = requestAnimationFrame(frame);
}

function wake() {
  if (!trip || raf) return;
  lastFrame = performance.now();
  raf = requestAnimationFrame(frame);
}

/* ---------- thao tác ---------- */

function select(which) {
  state.selected = which;
  els.nutToc.setAttribute("aria-pressed", String(which === "toc"));
  els.nutVong.setAttribute("aria-pressed", String(which === "vong"));
  wake();
}
els.nutToc.addEventListener("click", () => select("toc"));
els.nutVong.addEventListener("click", () => select("vong"));

els.phat.addEventListener("click", () => {
  state.playing = !state.playing;
  els.phat.textContent = state.playing ? "Dừng" : "Phát";
  wake();
});

function toggleFault(kind) {
  state.fault = state.fault?.kind === kind ? null : { kind, fromMs: Math.round(state.t * 1000) };
  els.rut.setAttribute("aria-pressed", String(state.fault?.kind === "DROP"));
  els.sai.setAttribute("aria-pressed", String(state.fault?.kind === "BAD_CHECKSUM"));
  els.rut.textContent = state.fault?.kind === "DROP" ? "Cắm lại dây ABS" : "Rút dây ABS";
  els.sai.textContent = state.fault?.kind === "BAD_CHECKSUM" ? "Sửa kiểm tổng" : "Làm sai kiểm tổng";
  wake();
}
els.rut.addEventListener("click", () => toggleFault("DROP"));
els.sai.addEventListener("click", () => toggleFault("BAD_CHECKSUM"));

// Chỉ nhường thanh tua cho người dùng khi đang giữ tay; buông ra thì nó chạy tiếp theo chuyến đi.
els.tua.addEventListener("pointerdown", () => { dragging = true; });
for (const type of ["pointerup", "pointercancel"]) addEventListener(type, () => { dragging = false; });
els.tua.addEventListener("input", () => { state.t = Number(els.tua.value); wake(); });

/* ---------- khởi động ---------- */

try {
  trip = await openTrip();
  els.tua.max = String(trip.durationMs / 1000);
  buildRows();
  drawTrace();
  wake();
} catch (err) {
  els.cau.textContent = `Không nạp được lõi: ${err.message}`;
  els.cau.classList.add("sai");
}
