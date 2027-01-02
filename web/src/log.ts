// Reads the board's logs. firmware/src/log.h describes the layout.
import { CC, KEYPAD, NONE, ON, tripped, type Kind, type Mark, type Row } from './rows';

export const SECTORS = 250, SECTOR = 4096, HEAD = 32, SLOT = 16, SLOTS = (SECTOR - HEAD) / SLOT;
/** Bytes per sector in the index: its head and the two slots that can hold a name. */
export const INDEX = HEAD + 2 * SLOT;
const BRIDGE = 3; // seconds without a reading that are no gap: the board was busy with a command

/** The head of a sector. nth: sectors of its log before it. rows: rows in them. unit: of the currents, in mA. */
interface Part { sector: number; seq: number; start: number; rows: number; every: number; nth: number; unit: number }
/** A log and the parts of it that still exist, oldest first. */
export interface Log { id: number; name: string; start: number; every: number; parts: Part[] }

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

const MAGIC = 0x32474c52, DELETED = 0x00474c52, NAME = 0x8e;
function part(b: Uint8Array, sector: number, magic = MAGIC): Part | undefined {
  const d = view(b), n = (at: number) => d.getUint32(at, true);
  if (n(0) != magic || n(4) != crc16(b.subarray(8, HEAD))) return;
  return { sector, seq: n(8), start: n(12), rows: n(16), every: d.getUint16(20, true), nth: d.getUint16(22, true), unit: n(24) || 1 };
}

/** The name at the start of a log, if it has one. */
function named(b: Uint8Array) {
  const parts = [0, 1].map(k => b.subarray(HEAD + k * SLOT, HEAD + (k + 1) * SLOT)).filter(s => s[0] == NAME && (crc16(s, 1) & 0xff) == s[1]);
  return new TextDecoder().decode(Uint8Array.from(parts.flatMap(s => [...s.subarray(2)]).filter(x => x)));
}

/** Every log in the index, newest first. */
export function list(index: Uint8Array): Log[] {
  const logs = new Map<number, Log>();
  for (let k = 0; k < SECTORS; k++) {
    const b = index.subarray(k * INDEX, (k + 1) * INDEX), p = part(b.subarray(0, HEAD), k);
    if (!p) continue;
    const id = p.seq - p.nth, log = logs.get(id) ?? { id, name: '', start: p.start * 1000, every: p.every * 1000, parts: [] };
    if (!p.nth) log.name = named(b);
    log.parts.push(p);
    logs.set(id, log);
  }
  for (const l of logs.values()) l.parts.sort((a, b) => a.seq - b.seq);
  return [...logs.values()].sort((a, b) => b.id - a.id);
}

/** The sector used last, also if its log is deleted: the next log goes on behind it. -1 = none. */
export function newest(index: Uint8Array) {
  let sector = -1, seq = 0;
  for (let k = 0; k < SECTORS; k++) {
    const b = index.subarray(k * INDEX, k * INDEX + HEAD), p = part(b, k) ?? part(b, k, DELETED);
    if (p && p.seq > seq) [sector, seq] = [k, p.seq];
  }
  return sector;
}

/** How many sectors a new log can use before it takes one from an older log, and from which. last: the sector used last. */
export function free(logs: Log[], last: number): { sectors: number; next?: Log } {
  const owner = new Map(logs.flatMap(l => l.parts.map(p => [p.sector, l] as const)));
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
  const n = d.getUint16(2, true), kind = EVENT[d.getUint8(0) & 0x7f] ?? 'trip';
  return { t: start + d.getUint32(4, true) * 1000, kind: kind == 'trip' ? tripped(n) : kind, n, set: [d.getUint16(8, true) / 100, d.getUint16(10, true) / 1000], now: [d.getUint16(12, true) / 100, d.getUint16(14, true) / 1000] };
}

function reading(d: DataView, t: number, unit: number): Row {
  const f = d.getUint8(0);
  if (f & 8) return { t, f: NONE | (f & 16 ? KEYPAD : 0), v: [0, 0, 0], i: [0, 0, 0], p: 0 };
  const bits = (at: number, wide = 13) => Math.floor(d.getUint32(Math.min(at >> 3, 12), true) / 2 ** (at - 8 * Math.min(at >> 3, 12))) % 2 ** wide;
  const amps = (x: number) => (x * unit) / 1000;
  const [vmin, v, vmax, imin, i, imax, mean] = Array.from({ length: 7 }, (_, k) => bits(16 + 13 * k));
  return { t, f: (f & 1 && ON) | (f & 2 && CC), v: [vmin / 100, v / 100, vmax / 100], i: [amps(imin), amps(i), amps(imax)], p: (v * i * unit) / 1e5,
    mean: { i: amps(mean), p: (bits(107, 16) * unit) / 100 } };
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
  const slot = (b: Uint8Array, t: number, unit: number) => { // whether it was a row
    const d = view(b), isRow = !(b[0] & 0x80);
    if ((crc16(b, 1) & 0xff) != b[1]) return isRow;
    if (isRow) add(reading(d, t, unit));
    else if ((b[0] & 0x7f) == END) end = d.getUint16(2, true);
    else if (b[0] != NAME) events.push(event(d, log.start));
    return isRow;
  };
  for (const p of log.parts) {
    const b = sectors.get(p.seq);
    if (!b || !same(b, p)) continue;
    let n = p.rows;
    for (let at = HEAD; at < SECTOR && b[at] != 0xff; at += SLOT) if (slot(b.subarray(at, at + SLOT), log.start + (n + 1) * log.every, p.unit)) n++;
  }
  return { rows, marks: events, end };
}
