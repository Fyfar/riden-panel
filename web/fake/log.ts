// The board's log area with a few logs in it, byte for byte as firmware/src/log.h describes it.
import { crc16, HEAD, SECTOR, SECTORS, SLOT, SLOTS } from '../src/log';

export const area = new Uint8Array(SECTORS * SECTOR).fill(0xff);
export const log = { on: false, id: 0, every: 0, start: 0, rows: 0, room: SECTORS * SLOTS, marks: 0, end: 0, waits: 0 };
let seq = 0, sector = -1, used = SLOTS, nth = 0, stopWithOutput = false, first = -1;

function put(slot: Uint8Array) {
  if (used == SLOTS) {
    sector = (sector + 1) % SECTORS;
    if (first < 0) first = sector;
    const h = area.subarray(sector * SECTOR, (sector + 1) * SECTOR).fill(0xff).subarray(0, HEAD).fill(0), d = new DataView(h.buffer, h.byteOffset);
    [0x32474c52, 0, ++seq, log.start, log.rows].forEach((x, k) => d.setUint32(k * 4, x, true));
    d.setUint16(20, log.every, true);
    d.setUint16(22, nth++, true);
    d.setUint32(4, crc16(h.subarray(8)), true);
    used = 0;
  }
  slot[1] = crc16(slot) & 0xff;
  area.set(slot, sector * SECTOR + HEAD + used++ * SLOT);
}
const slot = (kind: number, ...words: number[]) => {
  const b = new Uint8Array(SLOT), d = new DataView(b.buffer);
  b[0] = kind;
  words.forEach((x, k) => d.setUint16(2 + 2 * k, x, true));
  return b;
};

/** flags as in LogFlags. v, i: min, reading, max. */
export function addRow(flags: number, v = [0, 0, 0], i = [0, 0, 0], p = 0) {
  const b = slot(flags), all = [...v.map(x => x * 100), ...i.map(x => x * 1000), i[1] * 1000, p * 100];
  all.forEach((x, k) => { for (let n = 0; n < (k < 7 ? 13 : 16); n++) if (Math.round(x) >> n & 1) b[(16 + 13 * k + n) >> 3] |= 1 << ((k * 13 + n) & 7); });
  put(b);
  log.rows++;
  log.room--;
}
/** type as in LogEvent. */
function addEvent(type: number, value = 0, v = 12, i = 2) {
  if (!log.on) return;
  const at = log.rows * log.every + 1;
  put(slot(0x80 | type, value, at & 0xffff, at >> 16, Math.round(v * 100), Math.round(i * 1000), Math.round(v * 100), 500));
}
export function start(every: number, time: number, output: boolean, name = '') {
  Object.assign(log, { on: true, id: seq + 1, every, start: time, rows: 0, room: SECTORS * SLOTS, marks: 0, end: 0 });
  used = SLOTS;
  nth = 0;
  stopWithOutput = output;
  const text = new TextEncoder().encode(name);
  for (let at = 0; at < text.length; at += SLOT - 2) {
    const b = slot(0x8e);
    b.set(text.subarray(at, at + SLOT - 2), 2);
    put(b);
  }
}
/** id 0: all but the running one. */
export function remove(id: number) {
  for (let k = 0; k < SECTORS; k++) {
    const d = new DataView(area.buffer, k * SECTOR, HEAD), of = d.getUint32(8, true) - d.getUint16(22, true);
    if (d.getUint32(0, true) == 0x32474c52 && (!id || of == id) && !(log.on && of == log.id)) d.setUint32(0, 0x00474c52, true);
  }
}
export function stop(why = 1) {
  if (!log.on) return;
  addEvent(11, why);
  Object.assign(log, { on: false, end: why });
}
export const limit = (cc: boolean) => addEvent(cc ? 12 : 13);
export const mark = () => addEvent(9, ++log.marks);
export function output(on: boolean, why = 0, resting = false) {
  addEvent(on ? 1 : 2, why);
  if (!on && !resting && stopWithOutput) stop(2);
}

// Two days ago: 2 hours at 10 s with every kind of event. Yesterday: a night at 1 min that a power cut ended.
const now = Math.floor(Date.now() / 1000), wave = (k: number, n: number) => 1 + Math.sin(k / n) / 3;
start(10, now - 2 * 86400, false);
for (let k = 0; k < 720; k++) {
  const a = 1.2 * wave(k, 40), none = k >= 300 && k < 330, keypad = k >= 400 && k < 420, on = k >= 20 && k < 600, cc = on && k >= 200 && k < 260;
  const said = ({ 20: [1], 100: [4, 0, 12, 2], 150: [9, 1], 200: [12], 260: [13], 300: [6], 330: [8], 400: [7], 420: [8], 450: [5, 2], 500: [10, 7], 600: [3, 2] } as Record<number, number[]>)[k];
  if (said) addEvent(...said as [number]);
  if (none || keypad) addRow(keypad ? 24 : 8);
  else if (on) addRow(cc ? 3 : 1, cc ? [7.9, 8, 8.2] : [11.98, 12, 12.02], cc ? [1.99, 2, 2.004] : [a * .8, a, k == 170 ? 2.9 : a * 1.2], cc ? 16 : 12 * a);
  else addRow(0);
}
stop();
start(60, now - 86400, false);
addEvent(1);
for (let k = 0; k < 700; k++) addRow(1, [4.99, 5, 5.01], [.1, .3 * wave(k, 90), .7], 1.5 * wave(k, 90));
Object.assign(log, { on: false, id: 0, every: 0, start: 0, rows: 0, room: SECTORS * SLOTS, marks: 0 });
