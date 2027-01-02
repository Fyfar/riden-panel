// The board's event list, in the layout of firmware/src/events.h.
interface Given { who?: number; ip?: number; value?: number; a?: number; b?: number; count?: number; lasted?: number; text?: string }
const SLOTS = 64;
let all: { bytes: Uint8Array; text: boolean }[] = [], first = 0, count = 0, boot = 1, began = Date.now() - 8040e3;

const age = () => Math.round((Date.now() - began) / 1000);
export const changes = () => count;
/** kind: a number of EventKind. ip: the last part of the address. */
export function add(kind: number, { who = 0, ip = 0, value = 0, a = 0, b = 0, count: times = 1, lasted = 0, text }: Given = {}) {
  const e = new DataView(new ArrayBuffer(20));
  [kind, who].forEach((x, k) => e.setUint8(k, x));
  e.setInt16(2, value, true);
  e.setUint32(4, age(), true);
  if (ip) [192, 168, 1, ip].forEach((x, k) => e.setUint8(8 + k, x));
  [times, lasted, Math.round(a), Math.round(b)].forEach((x, k) => e.setUint16(12 + 2 * k, x, true));
  all.push({ bytes: new Uint8Array(e.buffer), text: false });
  if (text != undefined) {
    const s = new Uint8Array(20);
    s.set(new TextEncoder().encode(text).slice(0, 19), 1);
    all.push({ bytes: s, text: true });
  }
  while (all.length > SLOTS) {
    do all.shift(); while (all[0].text);
    first++;
  }
  count++;
}
export function restart() {
  all = [];
  first = count = 0;
  boot++;
  began = Date.now();
  add(1, { value: 4 });
}
export function bytes() {
  const out = new Uint8Array(44 + 20 * all.length);
  out.set(new Uint8Array(Uint32Array.of(0x31545645, boot, age(), first, all.length, count, 5000, 4, 0, 1, 0).buffer));
  all.forEach((e, k) => out.set(e.bytes, 44 + 20 * k));
  return out;
}
add(1);
add(17);
