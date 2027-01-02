import { beforeEach, expect, test, vi } from 'vitest';
import { api, Refused, scpi } from '../src/api';
import { crc32, imageVersion, newer } from '../src/update';
import { CC, columns, csv, figures, inside, KEYPAD, labels, marks, move, nearest, NONE, ON, places, row, unpack, type Kind } from '../src/rows';
import { fmt, hms, nice, num, quart } from '../src/format';
import { commit, draft, held, setAsk, stage, top, undo, waiting } from '../src/state/draft';
import { total } from '../src/steps';
import { t } from '../src/text/en';
import { connect, dev, error, hist } from '../src/state/supply';

let sent: string[], reply: () => Response;
const settle = () => new Promise(r => setTimeout(r, 5));
const state = (over = {}) => ({ ...dev.value, online: true, released: false, ...over });

beforeEach(() => {
  sent = [];
  reply = () => new Response('');
  dev.value = state({ on: 1, vset: 5, iset: 1, ovp: 12, ocp: 2, vmax: 19.03, vin: 20.08 });
  undo();
  setAsk(false);
  vi.stubGlobal('fetch', async (url: string, o: RequestInit = {}) => {
    if (url != '/scpi') return new Response(url == '/api/state' ? JSON.stringify(dev.value) : '[]');
    const cmd = (o.body as URLSearchParams).get('cmd')!;
    sent.push(cmd);
    const r = reply();
    const v = cmd.match(/:VOLT (\S+?)(;|$)/)?.[1];
    if (r.ok && v) dev.value = state({ vset: +v });
    return r;
  });
});

test('numbers', () => {
  expect([num('6,5'), num(' 7 '), num('.5'), num('1x'), num('')]).toEqual([6.5, 7, 0.5, NaN, NaN]);
  expect([nice(0.1), nice(11), nice(24.2), quart(15), quart(21)].map(x => +x.toFixed(3))).toEqual([0.1, 15, 30, 16, 40]);
  expect([hms(3725), fmt('vset', 5), fmt('iset', 1)]).toEqual(['01:02:05', '5.00', '1.000']);
});

test('a change goes out at once, as SCPI', async () => {
  stage({ vset: 6.004, iset: 1.5 });
  await settle();
  expect(sent).toEqual([':VOLT 6;:CURR 1.5']);
});
test('times are free of rounding noise', () => {
  expect(t.seq.time(total([['HOLD', 5, 1, 90.1], ['OFF', 0, 0, 1.5]]))).toBe('1 min 31.6 s');
  expect(t.seq.time(90.1)).toBe('1 min 30.1 s');
});
test('what the supply already has is not a change', () => {
  stage({ vset: 5 });
  expect([sent, draft.value]).toEqual([[], {}]);
});
test('changes made while one is under way go out together', async () => {
  stage({ vset: 6 });
  stage({ vset: 7 });
  stage({ vset: 8 });
  await settle();
  expect(sent).toEqual([':VOLT 6', ':VOLT 8']);
  expect(draft.value).toEqual({});
});
test('a preset asks on a live output only', async () => {
  stage({ vset: 6 }, 'preset');
  stage({ iset: 1.1 }); // a step must not release it
  expect([sent, waiting.value]).toEqual([[], true]);
  undo();
  dev.value = state({ on: 0 });
  stage({ vset: 6 }, 'preset');
  await settle();
  expect(sent).toEqual([':VOLT 6']);
});
test('impossible or tripping values are never sent on their own', () => {
  stage({ vset: 30 });
  stage({ vset: 12 });
  setAsk(true);
  stage({ vset: 6 });
  expect([sent, waiting.value]).toEqual([[], true]);
});
test('the voltage stops below the cutoff and at what the input allows', () => {
  const most = (over: object) => (dev.value = state(over), top('vset'));
  expect([most({ ovp: 12 }), most({ ovp: 21 }), most({ ovp: 62, vmax: 60 }), most({ ovp: 0 })]).toEqual([11.99, 19.03, 60, 0]);
  dev.value = state({ ovp: 21, vmax: 60 });
  stage({ ovp: 15 }, 'drag'); // a cutoff not applied yet counts
  expect(top('vset')).toBe(14.99);
});
test('dragging sends nothing', () => {
  stage({ vset: 6 }, 'drag');
  expect([sent, draft.value]).toEqual([[], { vset: 6 }]);
});
test('a refused change stays, with the reason', async () => {
  reply = () => new Response('-222,"Data out of range;voltage must be 0 to 5"\n', { status: 400 });
  stage({ vset: 6 });
  await settle();
  expect([held.value, draft.value, error.value]).toEqual([true, { vset: 6 }, 'Not changed: voltage must be 0 to 5.']);
  reply = () => new Response('');
  await commit();
  expect([held.value, draft.value, error.value]).toEqual([false, {}, '']);
});
test('a waiting change the supply gets another way does not keep later ones waiting', async () => {
  stage({ vset: 6 }, 'preset');
  dev.value = state({ vset: 6 });
  expect(waiting.value).toBe(false);
  stage({ vset: 7 });
  await settle();
  expect(sent).toEqual([':VOLT 7']);
});
test('a preset pressed while a change is under way still waits for Apply', async () => {
  stage({ vset: 6 });
  stage({ vset: 9, iset: 1.5 }, 'preset');
  await settle();
  expect([sent, draft.value, waiting.value]).toEqual([[':VOLT 6'], { vset: 9, iset: 1.5 }, true]);
  stage({ iset: 1.6 }); // a step must not release it
  await settle();
  expect(sent.length).toBe(1);
});
test('a step made while Apply is under way goes out afterwards', async () => {
  stage({ vset: 6 }, 'preset');
  commit();
  stage({ vset: 6.5 });
  await settle();
  expect([sent, draft.value, waiting.value]).toEqual([[':VOLT 6', ':VOLT 6.5'], {}, false]);
});
test('a drag that is not finished is not sent with the change before it', async () => {
  stage({ vset: 6 });
  stage({ vset: 8 }, 'drag');
  await settle();
  expect([sent, draft.value]).toEqual([[':VOLT 6'], { vset: 8 }]);
});
test('versions', () => {
  expect(newer('0.2.0', '0.1.9')).toBe(true);
  expect(newer('0.10.0', '0.9.0')).toBe(true);
  expect(newer('0.1.0', '0.1.0')).toBe(false);
  expect(newer('0.1.0', '1.0.0')).toBe(false);
});
test('firmware files', () => {
  const bytes = (s: string) => new TextEncoder().encode(s), image = (s: string) => new Uint8Array([0xe9, ...bytes(s)]);
  expect(crc32(bytes('123456789'))).toBe(0x0376e6e7); // the published check value of CRC-32/MPEG-2
  expect(imageVersion(image('..riden-panel:esp8266:1.2.0:..'), 'esp8266')).toBe('1.2.0');
  expect(imageVersion(image('..riden-panel:esp32c3:1.2.0:..'), 'esp32c3')).toBe('1.2.0');
  expect(imageVersion(image('..riden-panel:esp32c3:1.2.0:..'), 'esp8266')).toBe(null);
  expect(imageVersion(image('..riden-panel:esp8266:1.2.0:..'), 'esp32c3')).toBe(null);
  expect(imageVersion(bytes('riden-panel:esp8266:1.2.0:'), 'esp8266')).toBe(null);
});
test('errors from the board', async () => {
  reply = () => new Response('-240,"Hardware error;did not take it"\n', { status: 502 });
  const e = await scpi('VOLT 1').catch(e => e);
  expect([e.message, e instanceof Refused]).toEqual(['did not take it', false]);
  await expect(api('state')).resolves.toBeTruthy();
});
test('a busy board: reads and connecting wait, other commands do not', async () => {
  let asked = 0;
  vi.stubGlobal('fetch', async () => (++asked < 3 ? new Response('the board is busy, try again', { status: 429 }) : new Response('{}')));
  await api('state');
  expect(asked).toBe(3);
  asked = 0;
  await scpi('SYST:REM');
  expect(asked).toBe(3);
  asked = 0;
  const e = await scpi('OUTP ON').catch(e => e);
  expect([asked, e.message, e instanceof Refused]).toEqual([1, 'the board is busy, try again', true]);
});

const kinds = (rows: Parameters<typeof marks>[0]) => marks(rows).map(m => `${m.t / 1000} ${m.kind}`);
test('readings from the board', () => {
  expect(unpack(5, 6200 | 0x6000, 6200 | 2 << 13)).toEqual(row(5, ON | CC | 32, 62, 6.2));
  expect(unpack(5, 1000, 3010, 10)).toEqual(row(5, 0, 10, 30.1)); // of a supply with more than 8 A
  expect([unpack(5, 0xffff, 0).f, unpack(5, 0xffff, 1).f]).toEqual([NONE, NONE | KEYPAD]);
});
test('figures: averages by time, both ends cut, gaps and silence counted', () => {
  const rows = [row(1000, ON, 10, 1), row(2000, ON, 20, 2), row(12000, ON, 30, 3), row(13000, NONE)];
  const all = figures(rows, 0, 13000);
  expect([all.v, all.i, all.p, all.time, all.missing]).toEqual([[10, 20, 30], [1, 2, 3], [10, 140 / 3, 90], 3000, 10000]);
  expect([all.ah * 3600, all.wh * 3600].map(x => +x.toFixed(9))).toEqual([6, 140]);
  const part = figures(rows, 500, 1250);
  expect([part.time, part.missing, +(part.ah * 3600).toFixed(9)]).toEqual([750, 0, 1]);
  expect(figures([], 0, 1000).time).toBe(0);
});
test('cursors stand on readings, inside the visible part, A before B', () => {
  const all = places([row(2000, 0), row(3000, 0), row(9000, 0)], 1000), whole = inside(all, 0, 9999);
  expect([all, whole]).toEqual([[1000, 2000, 3000, 9000], [0, 3]]);
  expect([-5, 2400, 2600, 99999].map(t => nearest(all, t))).toEqual([0, 1, 2, 3]);
  expect([inside(all, 1500, 5000), inside(all, 4000, 5000), inside(all, 500, 1500), inside(all, 8000, 9500)]).toEqual([[1, 2], [2, 3], [0, 1], [2, 3]]);
  expect([move(all, [1000, 9000], 0, 9, whole), move(all, [2000, 9000], 1, -4, whole), move(all, [1000, 9000], 1, 3, [1, 2])]).toEqual([[3000, 9000], [2000, 3000], [1000, 3000]]);
  expect(places([], 1000)).toEqual([]);
});
test('a gap breaks the line', () => {
  expect(columns([row(1000, ON, 5, 1), row(9000, ON, 6, 1), row(10000, NONE)]).lines[0][1]).toEqual([5, null, 6, null]);
});
test('markers', () => {
  const cv = ON, cc = ON | CC, at = (...f: number[]) => kinds(f.map((x, k) => row(k * 1000, x, 5, 1)));
  expect(at(0, cv, cc, cc, cv, 0)).toEqual(['1 on', '2 cc', '4 cv', '5 off']);
  expect(at(0, cc)).toEqual(['1 on', '1 cc']);
  expect(at(cv, 1 << 4, 1 << 4, cv, 2 << 4)).toEqual(['1 ovp', '3 on', '4 ocp']);
  expect(at(cv, NONE, NONE, cc, NONE | KEYPAD, 0)).toEqual(['1 silent', '3 back', '3 cc', '4 keypad', '5 back', '5 off']);
});
test('markers that would overlap share a label', () => {
  const m = [0, 5, 200].map(t => ({ t, kind: 'cc' as Kind }));
  expect(labels(m, t => t, x => x.kind, s => s.length * 8, 210).map(l => [l.x, l.text])).toEqual([[0, 'cc +1'], [162, 'cc']]);
  const mixed = (['on', 'cc', 'ovp'] as Kind[]).map(kind => ({ t: 0, kind }));
  expect(labels(mixed, t => t, x => x.kind, s => s.length * 8, 210)[0].text).toBe('ovp +2'); // the trip, not the limit
});
test('CSV', () => {
  const rows = [row(1000, 0), row(2000, ON | CC, 5, 1.5), row(3000, NONE)], lines = csv(rows).split('\r\n'), f = figures(rows, 0, 3000);
  expect(lines[0].split(',').length).toBe(9);
  expect(lines[2].slice(20)).toBe(`1,5.00,1.500,7.50,${f.ah.toFixed(6)},${f.wh.toFixed(6)},CC,on cc`);
  expect(lines[3].slice(20)).toBe(`2,,,,${f.ah.toFixed(6)},${f.wh.toFixed(6)},,silent`);
});
test('a reload gives the same readings as watching', async () => {
  vi.stubGlobal('document', { addEventListener: () => {} });
  vi.stubGlobal('fetch', async (url: string) => (url == '/api/history' ? new Response(Uint16Array.from([1200 | 0x6000, 1500, 0xffff, 1]))
    : new Response(url == '/api/state' ? JSON.stringify(state({ on: 1, cc: 1, v: 12, i: 1.5, p: 18 })) : '[]')));
  hist.value = [];
  connect();
  await settle();
  const [a, b] = hist.value;
  expect([{ ...a, t: 0 }, b.f]).toEqual([row(0, ON | CC, 12, 1.5, 18), NONE | KEYPAD]);
});
test('readings missed while the board could not be reached are fetched later', async () => {
  let down = true;
  vi.stubGlobal('document', { addEventListener: () => {} });
  vi.stubGlobal('fetch', async (url: string) => {
    if (down) throw TypeError('offline');
    return url == '/api/history' ? new Response(Uint16Array.from([100, 1, 200, 2, 300, 3])) : new Response(url == '/api/state' ? JSON.stringify(state()) : '[]');
  });
  hist.value = [];
  connect();
  await settle();
  down = false;
  await new Promise(r => setTimeout(r, 1100));
  expect(hist.value.slice(0, 3).map(r => r.v[1])).toEqual([1, 2, 3]);
});
