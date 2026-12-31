// File duy nhất giao tiếp với lõi C++/WASM. Phần còn lại của giao diện chỉ nhận đối tượng thuần.
import { createPlayer } from "../core.js";

export const SPEED_SIGNAL = { name: "VEHICLE_SPEED", messageId: 692 };
export const RPM_SIGNAL = { name: "ENGINE_RPM", messageId: 416 };
export const GEAR_SIGNAL = "GEAR";
export const COOLANT_SIGNAL = "COOLANT_TEMP";

const fetchText = async (url) => {
  const res = await fetch(url);
  if (!res.ok) throw new Error(`${url}: ${res.status}`);
  return res.text();
};

export async function openTrip() {
  const [dbc, log, player] = await Promise.all([fetchText("data/cluster.dbc"), fetchText("data/trip.log"), createPlayer()]);
  const result = player.load(dbc, log);
  if (!result.ok) throw new Error(`Lõi không đọc được dữ liệu: ${result.error} (dòng ${result.line})`);
  return {
    messages: result.messages,
    frames: result.frames,
    durationMs: result.durationMs,
    snapshot: (atMs, faults) => player.snapshot(atMs, faults),
    trace: (signal, points) => player.trace(signal.name, signal.messageId, points),
  };
}
