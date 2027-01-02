// Hình học đồng hồ: kim quay -130° → +130° quanh tâm (240, 230) trong khung 480×440.
const NS = "http://www.w3.org/2000/svg";
const CX = 240, CY = 230;
export const SWEEP = 130;

const dir = (deg) => [Math.sin((deg * Math.PI) / 180), -Math.cos((deg * Math.PI) / 180)];
const pt = (deg, r) => { const [x, y] = dir(deg); return `${(CX + x * r).toFixed(1)} ${(CY + y * r).toFixed(1)}`; };
export const arc = (from, to, r) => (to - from < 0.3 ? "M0 0" : `M${pt(from, r)}A${r} ${r} 0 ${to - from > 180 ? 1 : 0} 1 ${pt(to, r)}`);

function ticks(count, majorEvery, redFrom) {
  let out = "";
  for (let i = 0; i <= count; i++) {
    const deg = -SWEEP + (2 * SWEEP * i) / count, [x, y] = dir(deg), major = i % majorEvery === 0;
    const inner = major ? 166 : 176;
    const color = i >= redFrom ? "#ff8d86" : major ? "#ffffff" : "#8d979c";
    out += `<line x1="${(CX + x * 190).toFixed(1)}" y1="${(CY + y * 190).toFixed(1)}" x2="${(CX + x * inner).toFixed(1)}" y2="${(CY + y * inner).toFixed(1)}" stroke="${color}" stroke-width="${major ? 4 : 2}"/>`;
  }
  return out;
}

function labels(count, step, size) {
  let out = "";
  for (let i = 0; i <= count; i++) {
    const [x, y] = dir(-SWEEP + (2 * SWEEP * i) / count);
    out += `<text x="${(CX + x * 139).toFixed(1)}" y="${(CY + 11 + y * 139).toFixed(1)}" text-anchor="middle" font-family="'Saira Condensed',sans-serif" font-weight="500" font-size="${size}" fill="#e9eef0">${i * step}</text>`;
  }
  return out;
}

/** Dựng một đồng hồ vào `button`. Trả về các nút SVG cần cập nhật mỗi khung hình. */
export function buildGauge(button, spec) {
  const id = spec.id;
  button.innerHTML = `<svg viewBox="0 0 480 440" role="img" aria-label="" focusable="false">
<defs>
<radialGradient id="mat-${id}" cx=".5" cy=".36" r=".72"><stop offset="0" stop-color="#262c30"/><stop offset=".62" stop-color="#15191c"/><stop offset="1" stop-color="#0d1012"/></radialGradient>
<linearGradient id="vien-${id}" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#8d979c"/><stop offset=".3" stop-color="#343b3f"/><stop offset="1" stop-color="#14181a"/></linearGradient>
</defs>
<circle cx="${CX}" cy="${CY}" r="206" fill="url(#vien-${id})"/><circle cx="${CX}" cy="${CY}" r="197" fill="url(#mat-${id})"/>
${spec.redArc ? `<path d="${arc(spec.redArc[0], spec.redArc[1], 184)}" fill="none" stroke="#e0322b" stroke-width="12"/>` : ""}
<path class="cung" d="M0 0" fill="none" stroke="${spec.color}" stroke-width="7"/>
${ticks(spec.ticks, 4, spec.redFrom)}${labels(spec.labelCount, spec.labelStep, spec.labelSize)}
<g class="kim"><path d="M235 262L237.5 62L240 50L242.5 62L245 262Z" fill="${spec.color}"/><path d="M240 50L242.5 62L245 262H240Z" fill="${spec.shade}"/></g>
<circle cx="${CX}" cy="${CY}" r="27" fill="#0b0d0f"/><circle cx="${CX}" cy="${CY}" r="21" fill="url(#vien-${id})"/>
<text class="so" x="${CX}" y="354" text-anchor="middle" font-family="'Saira Condensed',sans-serif" font-weight="600" font-size="74" fill="#ffffff">--</text>
<text x="${CX}" y="384" text-anchor="middle" font-family="Saira,sans-serif" font-size="18" fill="#b9c3c7">${spec.unit}</text>
</svg>`;
  const q = (sel) => button.querySelector(sel);
  return { svg: q("svg"), arc: q(".cung"), needle: q(".kim"), number: q(".so") };
}

export function drawGauge(refs, angle, selected, text) {
  refs.needle.setAttribute("transform", `rotate(${angle.toFixed(2)} ${CX} ${CY})`);
  refs.arc.setAttribute("d", arc(-SWEEP, angle, 197));
  refs.arc.setAttribute("stroke-opacity", selected ? 1 : 0.35);
  if (refs.number.textContent !== text) refs.number.textContent = text;
}

export const SPEED_SPEC = { id: "toc", color: "#ff7a1a", shade: "#c4530a", ticks: 40, redFrom: 99, labelCount: 10, labelStep: 20, labelSize: 31, unit: "km/h" };
export const RPM_SPEC = { id: "vong", color: "#35d0ba", shade: "#1c8e7f", ticks: 32, redFrom: 26, labelCount: 8, labelStep: 1, labelSize: 34, unit: "vòng/phút", redArc: [81.25, SWEEP] };
export const angleFor = (value, max) => -SWEEP + (2 * SWEEP * Math.min(Math.max(value, 0), max)) / max;
