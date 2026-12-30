import { beforeEach, expect, test, vi } from 'vitest';
import { api, Refused, scpi } from '../src/api';
import { crc32, imageVersion, newer } from '../src/update';
import { fmt, hms, nice, num, quart } from '../src/format';
import { commit, draft, held, setAsk, stage, undo, waiting } from '../src/state/draft';
import { dev, error } from '../src/state/supply';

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
test('versions', () => {
  expect(newer('0.2.0', '0.1.9')).toBe(true);
  expect(newer('0.10.0', '0.9.0')).toBe(true);
  expect(newer('0.1.0', '0.1.0')).toBe(false);
  expect(newer('0.1.0', '1.0.0')).toBe(false);
});
test('firmware files', () => {
  const bytes = (s: string) => new TextEncoder().encode(s), image = (s: string) => new Uint8Array([0xe9, ...bytes(s)]);
  expect(crc32(bytes('123456789'))).toBe(0x0376e6e7); // the published check value of CRC-32/MPEG-2
  expect(imageVersion(image('..riden-panel:esp8266:1.2.0:..'))).toBe('1.2.0');
  expect(imageVersion(image('..riden-panel:esp32c3:1.2.0:..'))).toBe(null);
  expect(imageVersion(bytes('riden-panel:esp8266:1.2.0:'))).toBe(null);
});
test('errors from the board', async () => {
  reply = () => new Response('-240,"Hardware error;did not take it"\n', { status: 502 });
  const e = await scpi('VOLT 1').catch(e => e);
  expect([e.message, e instanceof Refused]).toEqual(['did not take it', false]);
  await expect(api('state')).resolves.toBeTruthy();
});
