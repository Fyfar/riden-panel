import { beforeEach, expect, test, vi } from 'vitest';
import file from './log.bin?url&inline'; // written by firmware/test/test_log
import { crc16, decode, free, HEAD, INDEX, list, newest, SECTOR, SECTORS, SLOT, type Log } from '../src/log';
import { csv, figures, KEYPAD, NONE } from '../src/rows';
import { deleteLog, follow, loading, logs, news, open, opened } from '../src/state/logs';
import { dev, error } from '../src/state/supply';

const FILE = Uint8Array.from(atob(file.split(',')[1]), c => c.charCodeAt(0));
let area: Uint8Array;
const index = () => Uint8Array.from({ length: SECTORS * INDEX }, (_, k) => area[Math.floor(k / INDEX) * SECTOR + (k % INDEX)]);
const sectors = (l: Log) => new Map(l.parts.map(p => [p.seq, area.slice(p.sector * SECTOR, (p.sector + 1) * SECTOR)]));
/** The same log as another one, somewhere else. */
function copy(to: number, seq: number, start: number) {
  for (let k = 0; k < 2; k++) {
    const b = FILE.slice(k * SECTOR, (k + 1) * SECTOR), d = new DataView(b.buffer);
    d.setUint32(8, seq + k, true);
    d.setUint32(12, start, true);
    d.setUint32(4, crc16(b.subarray(8, HEAD)), true);
    area.set(b, (to + k) % SECTORS * SECTOR);
  }
}

beforeEach(() => {
  area = new Uint8Array(SECTORS * SECTOR).fill(0xff);
  area.set(FILE);
});

test('a log of a supply with more than 8 A', () => {
  const rows = () => { const [log] = list(index()); return decode(log, sectors(log)).rows; }, one = rows()[20];
  for (let k = 0; k < 2; k++) {
    const b = area.subarray(k * SECTOR, (k + 1) * SECTOR), d = new DataView(b.buffer, b.byteOffset);
    d.setUint32(24, 10, true);
    d.setUint32(4, crc16(b.subarray(8, HEAD)), true);
  }
  const ten = rows()[20];
  expect(ten.v).toEqual(one.v);
  [ten.i[1] / one.i[1], ten.p / one.p, ten.mean!.i / one.mean!.i, ten.mean!.p / one.mean!.p].forEach(x => expect(x).toBeCloseTo(10, 6));
});
test('a log written by the firmware', () => {
  const [log, ...more] = list(index()), { rows, marks, end } = decode(log, sectors(log));
  expect([more.length, log.id, log.start, log.every, log.parts.length]).toEqual([0, 1, 1767100000000, 10000, 2]);
  expect([rows.length, end, rows[0].t - log.start]).toEqual([276, 1, 10000]);
  expect(rows.every((r, k) => !k || r.t - rows[k - 1].t == 10000)).toBe(true);
  expect(marks.map(m => m.kind + (m.n || ''))).toEqual(['on', 'cc', 'cv', 'set', 'mark1', 'silent', 'back', 'off2']);
  expect(marks.find(m => m.kind == 'set')).toMatchObject({ set: [12, 1] });
  expect(rows[20].v[0]).toBeGreaterThanOrEqual(10);
  expect(rows[20].i[2]).toBeGreaterThan(rows[20].i[0]);
  const r = rows[20]; // 20 readings of about 10 V, the current rising by 1 mA each
  expect([r.i[2] - r.i[0], r.i[2] - r.i[1], r.mean!.i - r.i[0]].map(x => +x.toFixed(3))).toEqual([0.019, 0, 0.01]);
  expect(r.mean!.p).toBeCloseTo(r.mean!.i * 10, 1);
  const f = figures(rows, -Infinity, Infinity, log.every);
  expect([f.time + f.missing, f.missing]).toEqual([2760000, rows.filter(r => r.f & NONE).length * 10000]);
  const lines = csv(rows, log.every, marks).trim().split('\r\n');
  const at = (event: string) => lines.map(x => x.split(',')).find(x => x[8].split(' ').includes(event))!;
  expect(lines[0]).toBe('time,elapsed_s,voltage_V,current_A,power_W,charge_Ah,energy_Wh,mode,event');
  expect(lines.at(-1)!.split(',')[1]).toBe('2750');
  expect([at('cc')[7], at('cv')[7], at('off')[7]]).toEqual(['CC', 'CV', 'OFF']);
  expect(+at('cc')[2]).toBeGreaterThan(9); // the reading at that moment
  expect(at('silent').slice(2, 5)).toEqual(['', '', '']);
  expect(lines.filter(x => /mark1/.test(x)).length).toBe(1);
});

test('damaged and missing parts are gaps, the other times stay right', () => {
  area[HEAD + 50 * SLOT + 6] ^= 1;
  let [log] = list(index()), { rows } = decode(log, sectors(log));
  expect(rows.length).toBe(275);
  expect(rows.at(-1)!.t - log.start).toBe(2760000);
  const only = decode(log, new Map([...sectors(log)].slice(1)));
  expect(only.rows.at(-1)!.t - log.start).toBe(2760000);
  area[8] ^= 1; // the first head
  [log] = list(index());
  expect([log.id, log.parts.length, log.parts[0].nth]).toEqual([1, 1, 1]);
});

test('a second without a reading at 1 s is no gap, five are', () => {
  const slot = (kind: number) => {
    const b = new Uint8Array(SLOT);
    b[0] = kind;
    b[1] = crc16(b);
    return b;
  };
  const log = { id: 1, name: '', start: 0, every: 1000, parts: [{ ...list(index())[0].parts[0], every: 1 }] };
  const b = area.slice(0, SECTOR).fill(0xff, HEAD);
  [5, 8, 8, 5, 8, 8, 8, 8, 8, 5, 24, 5].forEach((k, n) => b.set(slot(k), HEAD + n * SLOT));
  const { rows } = decode(log, new Map([[1, b]]));
  expect(rows.map(r => [r.t / 1000, r.f & (NONE | KEYPAD)])).toEqual([[1, 0], [4, 0], [5, 4], [6, 4], [7, 4], [8, 4], [9, 4], [10, 0], [11, 12], [12, 0]]);
});

test('which log is replaced first', () => {
  expect(newest(index().fill(0))).toBe(-1);
  expect(free([], -1)).toEqual({ sectors: 250 });
  copy(100, 3, 7), copy(249, 5, 8);
  const all = list(index());
  expect(all.map(l => l.id)).toEqual([5, 3, 1]);
  expect(all[0].parts.map(p => p.sector)).toEqual([249, 0]); // over the start of the oldest
  expect(newest(index())).toBe(0);
  expect(free(all, 0)).toMatchObject({ sectors: 0, next: { id: 1 } });
  expect(free(all.slice(1), 101)).toMatchObject({ sectors: 148 + 1, next: { id: 1 } });
});

test('names and deleted logs', () => {
  const name = (text: string, sector: number) => {
    const all = new TextEncoder().encode(text);
    for (let k = 0; k * 14 < all.length; k++) {
      const b = new Uint8Array(SLOT);
      b[0] = 0x8e;
      b.set(all.subarray(k * 14, k * 14 + 14), 2);
      b[1] = crc16(b) & 0xff;
      area.set(b, sector * SECTOR + HEAD + k * SLOT);
    }
  };
  copy(100, 3, 7);
  name('Akku 3, zweite Entladung é', 100); // é lies in the second part
  let all = list(index());
  expect(all.map(l => l.name)).toEqual(['Akku 3, zweite Entladung é', '']);
  expect(decode(all[0], sectors(all[0])).marks.map(m => m.kind)).not.toContain('trip');
  area[100 * SECTOR + HEAD + 5] ^= 1;
  expect(list(index())[0].name).toBe(' Entladung é'); // a damaged half is left out
  area[100 * SECTOR + 3] = area[101 * SECTOR + 3] = 0; // as the board deletes
  all = list(index());
  expect(all.map(l => l.id)).toEqual([1]);
  expect(newest(index())).toBe(101); // the next one goes on behind it all the same
});

test('deleting leaves the running log', async () => {
  const log = (id: number): Log => ({ id, name: '', start: 0, every: 1000, parts: [] }), asked: string[] = [];
  vi.stubGlobal('fetch', async (url: string, o: RequestInit) => {
    asked.push(`${url} ${o.body}`);
    return new Response(JSON.stringify({ ...dev.value, released: true }));
  });
  logs.value = [log(3), log(2), log(1)];
  dev.value = { ...dev.value, log: { ...dev.value.log, id: 3, on: true } };
  opened.value = { log: log(2), content: { rows: [], marks: [], end: 0 } };
  await deleteLog(1);
  expect([logs.value.map(l => l.id), opened.value?.log.id]).toEqual([[3, 2], 2]);
  await deleteLog(0);
  expect([logs.value.map(l => l.id), opened.value]).toEqual([[3], null]);
  expect(asked).toEqual(['/api/log/delete id=1', '/api/log/delete id=0']);
});

test('loading: in parts, only what is new, and it can be left', async () => {
  copy(10, 3, 1767200000);
  const asked: string[] = [];
  let during = () => {};
  vi.stubGlobal('document', { hidden: false });
  vi.stubGlobal('fetch', async (url: string) => {
    asked.push(url.replace('/api/log/', ''));
    if (url.endsWith('index')) return new Response(index());
    during();
    const q = new URLSearchParams(url.split('?')[1]), a = +q.get('sector')! * SECTOR;
    return new Response(area.slice(a, a + +q.get('count')! * SECTOR));
  });
  await open(3);
  expect(asked).toEqual(['index', 'data?sector=10&count=2']);
  expect([opened.value!.log.id, opened.value!.content.rows.length, loading.value, logs.value.length]).toEqual([3, 276, null, 2]);
  dev.value = { ...dev.value, log: { ...dev.value.log, id: 3, on: true, rows: 276 } };
  await follow();
  await follow(); // nothing has changed since
  expect(asked.slice(2)).toEqual(['index', 'data?sector=11&count=1']);
  during = () => void open(0);
  await open(1);
  expect([opened.value, loading.value]).toEqual([null, null]);
  during = () => copy(0, 9, 5); // a new log takes the place while it loads
  await open(1);
  expect(opened.value!.content.rows).toEqual([]);
  during = () => {};
  await open(77);
  expect(error.value).toMatch(/not there any more/);
});

test('a long log is read again only after 1 % more rows', () => {
  const was = { rows: 10000, marks: 1, on: true };
  expect(news(was, { ...was, rows: 10100 })).toBe(false);
  expect(news(was, { ...was, rows: 10101 })).toBe(true);
  expect(news(was, { ...was, marks: 2 })).toBe(true);
  expect(news(was, { ...was, on: false })).toBe(true);
  expect(news({ rows: 0, marks: 0, on: true }, { rows: 1, marks: 0, on: true })).toBe(true);
});
