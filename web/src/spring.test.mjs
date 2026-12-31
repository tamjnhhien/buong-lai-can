import test from "node:test";
import assert from "node:assert/strict";
import { stepSpring, isSettled } from "./spring.js";

test("kim chạy tới đích và dừng, có vọt nhẹ", () => {
  let s = { angle: -130, velocity: 0 };
  let peak = -130;
  for (let i = 0; i < 300; i++) { s = stepSpring(s, 0, 1 / 60, false); peak = Math.max(peak, s.angle); }
  assert.ok(peak > 0, "quán tính: vượt đích một chút");
  assert.ok(isSettled(s, 0));
});

test("giảm chuyển động thì nhảy thẳng tới đích", () => {
  const s = stepSpring({ angle: -130, velocity: 50 }, 40, 1 / 60, true);
  assert.deepEqual(s, { angle: 40, velocity: 0 });
});

test("khung hình trễ 2 giây không làm lò xo nổ", () => {
  const s = stepSpring({ angle: -130, velocity: 0 }, 100, 2, false);
  assert.ok(Math.abs(s.angle) < 400);
});
