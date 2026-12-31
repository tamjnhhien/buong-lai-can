// Kim có quán tính: lò xo tắt dần. Chỉ ảnh hưởng hình kim; số và bit luôn là giá trị thật của lõi.
const STIFFNESS = 140;
const DAMPING = 17; // ζ ≈ 0,72: vọt nhẹ rồi vào chỗ
const SUBSTEP = 1 / 240;

/** Đi tiếp `dt` giây. Chia bước nhỏ để lò xo không nổ khi khung hình bị trễ. */
export function stepSpring(state, target, dt, reduceMotion) {
  if (reduceMotion) return { angle: target, velocity: 0 };
  let { angle, velocity } = state;
  for (let left = Math.min(dt, 0.1); left > 0; left -= SUBSTEP) {
    const h = Math.min(SUBSTEP, left);
    velocity += (STIFFNESS * (target - angle) - DAMPING * velocity) * h;
    angle += velocity * h;
  }
  return { angle, velocity };
}

export const isSettled = (state, target) => Math.abs(state.angle - target) < 0.02 && Math.abs(state.velocity) < 0.05;
