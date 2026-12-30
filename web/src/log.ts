// Reads the board's logs. firmware/src/log.h describes the layout.
import { CC, KEYPAD, marks, NONE, ON, type Kind, type Mark, type Row } from './rows';

export const SECTORS = 250, SECTOR = 4096, HEAD = 32, SLOT = 16, SLOTS = (SECTOR - HEAD) / SLOT;
const BRIDGE = 3; // seconds without a reading that are no gap: the board was busy with a command

/** The head of a sector. nth: sectors of its log before it. rows: rows in them. */
interface Part { sector: number; seq: number; start: number; rows: number; every: number; nth: number }
/** A log and the parts of it that still exist, oldest first. */
export interface Log { id: number; start: number; every: number; parts: Part[] }

const TABLE = Uint16Array.from({ length: 256 }, (_, c) => {
  for (let k = 0; k < 8; k++) c = c & 1 ? (c >> 1) ^ 0xa001 : c >> 1;
  return c;
});
/** zero: the place of a byte that counts as 0. */
export function crc16(b: Uint8Array, zero = -1) {
  let c = 0xffff;
  for (let k = 0; k < b.length; k++) c = (c >> 8) ^ TABLE[(c ^ (k == zero ? 0 : b[k])) & 255];
  return c;
}

const view = (b: Uint8Array) => new DataView(b.buffer, b.byteOffset, b.byteLength);

function part(b: Uint8Array, sector: number): Part | undefined {
  const d = view(b), n = (at: number) => d.getUint32(at, true);
  if (n(0) != 0x32474c52 || n(4) != crc16(b.subarray(8, HEAD))) return;
  return { sector, seq: n(8), start: n(12), rows: n(16), every: d.getUint16(20, true), nth: d.getUint16(22, true) };
}

/** Every log in the heads of all sectors, newest first. */
export function list(index: Uint8Array): Log[] {
  const logs = new Map<number, Log>();
  for (let k = 0; k < SECTORS; k++) {
    const p = part(index.subarray(k * HEAD, (k + 1) * HEAD), k);
    if (!p) continue;
    const id = p.seq - p.nth, log = logs.get(id) ?? { id, start: p.start * 1000, every: p.every * 1000, parts: [] };
    log.parts.push(p);
    logs.set(id, log);
  }
  for (const l of logs.values()) l.parts.sort((a, b) => a.seq - b.seq);
  return [...logs.values()].sort((a, b) => b.id - a.id);
}

/** How many sectors a new log can use before it takes one from an older log, and from which. */
export function free(logs: Log[]): { sectors: number; next?: Log } {
  const owner = new Map(logs.flatMap(l => l.parts.map(p => [p.sector, l] as const))), last = logs[0]?.parts.at(-1)?.sector ?? -1;
  for (let k = 0; k < SECTORS; k++) {
    const next = owner.get((last + 1 + k) % SECTORS);
    if (next) return { sectors: k, next };
  }
  return { sectors: SECTORS };
}

/** Whether nothing more can be added to this sector, so it needs no second look. */
export const full = (b: Uint8Array) => b[SECTOR - SLOT] != 0xff;
/** Whether a sector still holds what it did when the logs were listed. */
export const same = (b: Uint8Array, p: Part) => part(b, p.sector)?.seq == p.seq;

const EVENT: (Kind | undefined)[] = [, 'on', 'off', 'trip', 'set', 'step', 'silent', 'keypad', 'back', 'mark', 'dropped', , 'cc', 'cv'];
const END = 11;

function event(d: DataView, start: number): Mark {
  const n = d.getUint16(2, true), kind = EVENT[d.getUint8(0) & 0x7f] ?? 'trip', trip = kind == 'trip' ? (['ovp', 'ocp'] as Kind[])[n - 1] : undefined;
  return { t: start + d.getUint32(4, true) * 1000, kind: trip ?? kind, n, set: [d.getUint16(8, true) / 100, d.getUint16(10, true) / 1000], now: [d.getUint16(12, true) / 100, d.getUint16(14, true) / 1000] };
}

function reading(d: DataView, t: number): Row {
  const f = d.getUint8(0);
  if (f & 8) return { t, f: NONE | (f & 16 ? KEYPAD : 0), v: [0, 0, 0], i: [0, 0, 0], p: 0 };
  const bits = (at: number, wide = 13) => Math.floor(d.getUint32(Math.min(at >> 3, 12), true) / 2 ** (at - 8 * Math.min(at >> 3, 12))) % 2 ** wide;
  const [vmin, v, vmax, imin, i, imax, mean] = Array.from({ length: 7 }, (_, k) => bits(16 + 13 * k));
  return { t, f: (f & 1 && ON) | (f & 2 && CC), v: [vmin / 100, v / 100, vmax / 100], i: [imin / 1000, i / 1000, imax / 1000], p: (v * i) / 1e5,
    mean: { i: mean / 1000, p: bits(107, 16) / 100 } };
}

/** end: why it ended, 0 = it is running or the board lost power. */
export interface Content { rows: Row[]; marks: Mark[]; end: number }

/** What is in the sectors, by seq. A sector that is not there leaves a gap, all other times stay right. */
export function decode(log: Log, sectors: Map<number, Uint8Array>): Content {
  const rows: Row[] = [], events: Mark[] = [];
  let end = 0, short: Row[] = [];
  const add = (r: Row) => {
    if (r.f == NONE && !((rows.at(-1)?.f ?? 0) & NONE) && (short.length + 1) * log.every <= BRIDGE * 1000) return void short.push(r);
    if (r.f & NONE) rows.push(...short);
    short = [];
    rows.push(r);
  };
  const slot = (b: Uint8Array, t: number) => { // whether it was a row
    const d = view(b), isRow = !(b[0] & 0x80);
    if ((crc16(b, 1) & 0xff) != b[1]) return isRow;
    if (isRow) add(reading(d, t));
    else if ((b[0] & 0x7f) == END) end = d.getUint16(2, true);
    else events.push(event(d, log.start));
    return isRow;
  };
  for (const p of log.parts) {
    const b = sectors.get(p.seq);
    if (!b || !same(b, p)) continue;
    let n = p.rows;
    for (let at = HEAD; at < SECTOR && b[at] != 0xff; at += SLOT) if (slot(b.subarray(at, at + SLOT), log.start + (n + 1) * log.every)) n++;
  }
  // The board noted the rest itself, to the second.
  const seen = marks(rows).filter(m => m.kind == 'power');
  return { rows, marks: [...seen, ...events].sort((a, b) => a.t - b.t), end };
}
