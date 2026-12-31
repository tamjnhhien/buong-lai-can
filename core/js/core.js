// Module ES đúng hình contract/core.d.ts: bọc lớp Engine của Embind thành Player.
import createModule from "./core-wasm.mjs";

export async function createPlayer() {
  const wasm = await createModule();
  const engine = new wasm.Engine();
  return {
    load: (dbcText, logText) => engine.load(dbcText, logText),
    snapshot: (atMs, faults) => engine.snapshot(atMs, faults),
    trace: (signalName, messageId, points) => engine.trace(signalName, messageId, points),
  };
}
