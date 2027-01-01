import { expect, test } from 'vitest';
import raw from './events.bin?url&inline'; // written by firmware/test/test_events
import { decode, file, join, own, type Batch, type Entry } from '../src/events';
import { t } from '../src/text/en';

const FILE = Uint8Array.from(atob(raw.split(',')[1]), c => c.charCodeAt(0)).buffer, NOW = 1767100000000;
const event = (n: number, at = n, boot = 1): Entry => ({ ...own('set', at * 1000), boot, n });
const batch = (first: number, all: Entry[], boot = 1, start = 0): Batch => ({ boot, changes: 0, start, first, counts: [0, 0, 0, 0, 0], all });
const numbers = (all: Entry[]) => all.map(e => e.n ?? e.kind);

test('reads what the board writes', () => {
  const b = decode(FILE, NOW);
  expect(b).toMatchObject({ boot: 0x12345678, changes: 123, first: 0, start: NOW - 100000, counts: [5000, 4, 3, 2, 1] });
  expect(b.all.map(t.events.say)).toEqual([
    'Board started: crash, exception 28 at 0x40201234',
    'Output on by the panel at 192.168.1.20, set to 12.00 V, 0.250 A',
    'Wrong command <b>x</b> 5, from a SCPI client at 192.168.1.30: unknown command (-113)',
    'Protection tripped, code 4. 12.10 V, 0.090 A, 71 °C',
  ]);
  expect(b.all[1]).toMatchObject({ t: NOW - 39000, n: 1 });
  expect(b.all[2]).toMatchObject({ count: 120, lasted: 24 });
});

test('another format or a cut answer is refused', () => {
  expect(() => decode(FILE.slice(0, 100), NOW)).toThrow();
  expect(() => decode(new ArrayBuffer(44), NOW)).toThrow();
});

test('what the board has forgotten stays', () => {
  const all = join([event(0), event(1), event(2)], batch(1, [event(1), { ...event(2), count: 5 }, event(3)]));
  expect(numbers(all)).toEqual([0, 1, 2, 3]);
  expect(all[2].count).toBe(5);
});

test('missed events are counted, once', () => {
  let all = join([event(0), event(1)], batch(5, [event(5), event(6)]));
  expect(numbers(all)).toEqual([0, 1, 'gap', 5, 6]);
  expect(all[2].count).toBe(3);
  all = join(all, batch(5, [event(5), event(6), event(7)]));
  expect(numbers(all)).toEqual([0, 1, 'gap', 5, 6, 7]);
  expect(numbers(join([], batch(9, [event(9)])))).toEqual(['gap', 9]);
});

test('a restart leaves the older list', () => {
  const all = join([event(0), event(1), own('boardLost', 2000)], batch(0, [event(0, 5, 2)], 2, 5000));
  expect(all.map(e => [e.boot, e.kind])).toEqual([[1, 'set'], [1, 'set'], [undefined, 'boardLost'], [2, 'set']]);
});

test('times do not wander with each answer', () => {
  const late = batch(0, [{ ...event(0), t: 700 }], 1, 700);
  expect(join([event(0)], late, 0)[0].t).toBe(0);
});

test('keeps 1000 at most', () => {
  const all = join(Array.from({ length: 1000 }, (_, n) => event(n)), batch(1000, [event(1000), event(1001)]));
  expect(all.length).toBe(1000);
  expect(all.at(-1)!.n).toBe(1001);
});

test('the file has one line for each', () => {
  const lines = file([event(0), event(1)], () => 'x', ['head']).split('\r\n');
  expect(lines.length).toBe(5);
  expect(lines[2]).toMatch(/^\d{4}-\d\d-\d\d \d\d:\d\d:\d\d {2}x$/);
});
