// Test lõi qua đúng đường người dùng đi: C++ → WASM → module core.js.
import test from "node:test";
import assert from "node:assert/strict";
import fs from "node:fs";
import { createPlayer } from "../build/core.js";

const read = (f) => fs.readFileSync(new URL(`../docs/design/${f}`, import.meta.url), "utf8");
const dbc = read("cluster.dbc"), log = read("trip.log");
const expected = JSON.parse(read("expected.json"));
const SPEED = 692, ENGINE = 416, BODY = 976;

async function loaded() {
  const p = await createPlayer();
  const r = p.load(dbc, log);
  assert.equal(r.ok, true);
  return { p, r };
}
const value = (s, name) => s.signals.find((x) => x.name === name).value;

test("load: 9603 khung, 60 giây, ba thông điệp có chu kỳ", async () => {
  const { r } = await loaded();
  assert.equal(r.frames, 9603);
  assert.equal(r.durationMs, 60000);
  assert.deepEqual(r.badLines, []);
  assert.deepEqual(r.messages.map((m) => [m.id, m.periodMs]), [[ENGINE, 10], [SPEED, 20], [BODY, 100]]);
});

test("khớp expected.json do cantools giải", async () => {
  const { p } = await loaded();
  for (const { atMs, ...want } of expected) {
    const s = p.snapshot(atMs, []);
    for (const [name, v] of Object.entries(want)) {
      assert.ok(Math.abs(value(s, name) - v) < 1e-9, `${name} tại ${atMs} ms: ${value(s, name)} ≠ ${v}`);
    }
  }
});

test("Luật 2: tín hiệu cũ thì value là null, không phải số cũ", async () => {
  const { p } = await loaded();
  const drop = [{ messageId: SPEED, kind: "DROP", fromMs: 20000 }];
  assert.equal(p.snapshot(20100, drop).signals.find((x) => x.name === "VEHICLE_SPEED").value, null);
  assert.equal(p.snapshot(20100, drop).messages.find((m) => m.id === SPEED).status, "STALE");
  assert.notEqual(value(p.snapshot(20100, []), "VEHICLE_SPEED"), null);
});

test("Luật 3: mã lỗi ABS PENDING rồi CONFIRMED đúng mốc 1000 ms", async () => {
  const { p } = await loaded();
  const drop = [{ messageId: SPEED, kind: "DROP", fromMs: 20000 }];
  const since = 20000 - 20 + 100; // khung cuối lúc 19980, OK thêm 5 chu kỳ = 100 ms
  assert.deepEqual(p.snapshot(since + 999.5, drop).dtcs, [{ code: "U0121", messageId: SPEED, state: "PENDING", sinceMs: since }]);
  assert.equal(p.snapshot(since + 1000, drop).dtcs[0].state, "CONFIRMED");
});

test("snapshot là hàm thuần: tua lui về trước lúc rút dây thì chạy bình thường", async () => {
  const { p } = await loaded();
  const drop = [{ messageId: SPEED, kind: "DROP", fromMs: 20000 }];
  const before = JSON.stringify(p.snapshot(15000, drop));
  p.snapshot(40000, drop);
  assert.equal(JSON.stringify(p.snapshot(15000, drop)), before);
  const s = p.snapshot(15000, drop);
  assert.equal(s.messages.find((m) => m.id === SPEED).status, "OK");
  assert.deepEqual(s.dtcs, []);
});

test("sai kiểm tổng: byte 7 đảo 0x5A, báo BAD_CHECKSUM, mã U0415", async () => {
  const { p } = await loaded();
  const bad = [{ messageId: SPEED, kind: "BAD_CHECKSUM", fromMs: 30000 }];
  const s = p.snapshot(30500, bad);
  assert.equal(s.messages.find((m) => m.id === SPEED).status, "BAD_CHECKSUM");
  assert.equal(s.dtcs[0].code, "U0415");
  assert.equal(value(s, "VEHICLE_SPEED"), null);
});

test("ô bit của tốc độ (Intel) và vòng tua (Motorola)", async () => {
  const { p } = await loaded();
  const s = p.snapshot(0, []);
  const cells = (n) => s.signals.find((x) => x.name === n).cells;
  assert.deepEqual(cells("VEHICLE_SPEED"), [8, 9, 10, 11, 12, 13, 14, 15, 0, 1, 2, 3, 4, 5, 6, 7]); // Intel: byte 1 mang bit cao
  assert.deepEqual(cells("ENGINE_RPM"), [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15]); // Motorola: byte 0 trước
});

test("đầu vào hỏng trả mã lỗi, không ném ngoại lệ", async () => {
  const p = await createPlayer();
  assert.deepEqual(p.load("BO_ 1 A:\n", log), { ok: false, error: "BAD_DBC", line: 1 });
  assert.deepEqual(p.load(dbc, "hỏng\n"), { ok: false, error: "EMPTY_LOG", line: 0 });
});

test("trace: vệt tốc độ cả chuyến, NaN chỗ mất tin", async () => {
  const { p } = await loaded();
  const t = p.trace("VEHICLE_SPEED", SPEED, 61);
  assert.equal(t.length, 61);
  assert.ok(Math.abs(t[34] - 92) < 1e-9);
});

test("đo snapshot: trung bình dưới 1 ms trên cả chuyến log", async () => {
  const { p } = await loaded();
  const faults = [{ messageId: SPEED, kind: "BAD_CHECKSUM", fromMs: 30000 }];
  const N = 6000;
  for (let i = 0; i < 300; i++) p.snapshot(i * 10, faults); // khởi động JIT
  const t0 = performance.now();
  for (let i = 0; i < N; i++) p.snapshot((i * 10) % 60001, i % 2 ? faults : []);
  const avg = (performance.now() - t0) / N;
  console.log(`snapshot trung bình ${(avg * 1000).toFixed(1)} µs (${N} lần, cả chuyến log, qua WASM + Embind)`);
  assert.ok(avg < 1, `trung bình ${avg} ms`);
});
