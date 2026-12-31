import { expect, test } from 'vitest';
import type { Step } from '../src/api';
import { csv, ON, row } from '../src/rows';
import { canShift, highest, insert, problem, remove, set, setOff, shift, total, valid, widths } from '../src/steps';
import { read, write } from '../src/stepsfile';
import readme from '../../README.md?raw';

const ALL: Step[] = [[5, 1, 10], ['OFF', 1, 5], [12.5, 0.25, 3600]];

test('editing keeps the first step on', () => {
  expect(insert(ALL, 0)).toEqual([[5, 1, 10], ...ALL]);
  expect(shift(ALL, 2, -1)).toEqual([ALL[0], ALL[2], ALL[1]]);
  expect([0, 1, 2].map(n => [canShift(ALL, n, -1), canShift(ALL, n, 1)])).toEqual([[false, false], [false, true], [true, false]]);
  expect([valid(remove(ALL, 0)), valid(remove(ALL, 1)), valid([]), valid(Array(11).fill(ALL[0]))]).toEqual([false, true, false, false]);
  expect(set(ALL, 0, 1, 2)[0]).toEqual([5, 2, 10]);
  expect(setOff(setOff(ALL, 2, true), 2, false)[2]).toEqual([5, 0.25, 3600]); // the one before it that is on
  expect(ALL[1][0]).toBe('OFF'); // nothing is changed in place
});

test('what the supply can run', () => {
  const now = { ovp: 12, vmax: 19 };
  expect([11.99, 12, 19.5].map(v => problem([v, 1, 1], now))).toEqual([undefined, 'cutoff', 'supply']);
  expect(problem(['OFF', 1, 1], now)).toBeUndefined();
  expect([total(ALL), highest(ALL), highest(ALL, 1)]).toEqual([3615, 12.5, 1]);
});

test('every step is wide enough to see', () => {
  const w = widths(ALL);
  expect(Math.min(...w)).toBeGreaterThan(0.04);
  expect(w.reduce((a, b) => a + b)).toBeCloseTo(1);
  expect(widths([[1, 1, 10], [2, 1, 30]])).toEqual([0.25, 0.75]);
});

test('a file there and back', () => {
  expect(write(ALL)).toBe('type,volts,amps,seconds\r\nhold,5,1,10\r\noff,,,5\r\nhold,12.5,0.25,3600\r\n');
  expect(read(write(ALL))).toEqual({ steps: ALL });
});

test('files from spreadsheets', () => {
  const want = { steps: [[3.3, 0.5, 10], ['OFF', 0.5, 2]] };
  expect(read('type;volts;amps;seconds\nhold;3,3;0,5;10\noff;;;2')).toEqual(want);
  expect(read('\uFEFFType\tVolts\tAmps\tSeconds\r\nHold\t3.3\t0.50\t10\r\nOFF\t\t\t2\r\n\t\t\t\r\n')).toEqual(want);
  expect(read('note,seconds,amps,volts,type\n"a, b",10,"0,5",3.30,hold\n,2,,,off\n,,,,\n')).toEqual(want); // other columns, another order
});

test('mistakes are named, nothing is corrected', () => {
  const bad = (...lines: string[]) => read(['type,volts,amps,seconds', ...lines].join('\n'));
  expect(bad('hold,5,1,10', '', 'hold,75,1,10')).toEqual({ mistakes: [{ line: 4, kind: 'range', what: 0 }] });
  expect(bad('hold,5,7,0', 'ramp,5,1,1', 'hold,-1,x,')).toEqual({ mistakes: [
    { line: 2, kind: 'range', what: 1 }, { line: 2, kind: 'range', what: 2 }, { line: 3, kind: 'type', text: 'ramp' },
    { line: 4, kind: 'range', what: 0 }, { line: 4, kind: 'range', what: 1 }, { line: 4, kind: 'range', what: 2 }] });
  expect(bad('hold,5.005,1,1.5')).toEqual({ mistakes: [{ line: 2, kind: 'digits', what: 0 }, { line: 2, kind: 'digits', what: 2 }] });
  expect(bad('off,,,5', 'hold,5,1,1')).toEqual({ mistakes: [{ line: 2, kind: 'first' }] });
  expect(bad(...Array(12).fill('hold,5,1,1'))).toEqual({ wrong: 'many' });
  expect(bad()).toEqual({ wrong: 'empty' });
  for (const text of ['', '\x89PNG\r\n\x1a\n\0\0\0', csv([row(0, ON, 5, 1, 5)])]) expect(read(text)).toEqual({ wrong: 'file' });
});

test('the example in the README', () => {
  expect(read(readme.match(/type,volts[^`]*/)![0].replace(/^ +/gm, ''))).toMatchObject({ steps: [[5, 1, 10], ['OFF', 1, 5], [12, 0.5, 60]] });
});
