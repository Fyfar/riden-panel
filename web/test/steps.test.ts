import { expect, test } from 'vitest';
import type { Step } from '../src/api';
import { csv, ON, row } from '../src/rows';
import { canShift, highest, insert, problem, fromZero, MOST, remove, set, setKind, shift, startOf, sum, total, valid, widths } from '../src/steps';
import { read, write } from '../src/stepsfile';
import guide from '../../docs/guide.md?raw';

const ALL: Step[] = [['HOLD', 5, 1, 10], ['OFF', 0, 0, 5], ['RAMP', 12.5, 0.25, 3600]];

test('editing keeps the first step on', () => {
  expect(insert(ALL, 0)).toEqual([ALL[0], ...ALL]);
  expect(shift(ALL, 2, -1)).toEqual([ALL[0], ALL[2], ALL[1]]);
  expect([0, 1, 2].map(n => [canShift(ALL, n, -1), canShift(ALL, n, 1)])).toEqual([[false, false], [false, true], [true, false]]);
  expect([valid(remove(ALL, 0)), valid(remove(ALL, 1)), valid([]), valid(Array(MOST + 1).fill(ALL[0]))]).toEqual([false, true, true, false]);
  expect(set(ALL, 0, 2, 2)[0]).toEqual(['HOLD', 5, 2, 10]);
  expect(setKind(ALL, 2, 'HOLD')[2]).toEqual(['HOLD', 12.5, 0.25, 3600]);
  expect(setKind(ALL, 2, 'OFF')[2]).toEqual(['OFF', 0, 0, 3600]);
  expect(setKind(setKind(ALL, 2, 'OFF'), 2, 'RAMP')[2]).toEqual(['RAMP', 5, 1, 3600]); // the one before it that is on
  expect(ALL[1][0]).toBe('OFF'); // nothing is changed in place
});

test('what the supply can run', () => {
  const now = { ovp: 12, vmax: 19 };
  expect([11.99, 12, 19.5].map(v => problem(['RAMP', v, 1, 1], now))).toEqual([undefined, 'cutoff', 'supply']);
  expect(problem(['OFF', 0, 0, 1], now)).toBeUndefined();
  expect([total(ALL), highest(ALL), highest(ALL, 2)]).toEqual([3615, 12.5, 1]);
});

test('where a ramp begins', () => {
  const all: Step[] = [['RAMP', 5, 1, 10], ['RAMP', 12, 2, 10], ['HOLD', 3, 1, 1], ['OFF', 0, 0, 5], ['RAMP', 4, 0.5, 1]];
  expect(all.map((_, n) => [startOf(all, n, 1), startOf(all, n, 2)])).toEqual([[0, 1], [5, 1], [3, 1], [0, 0], [0, 0.5]]);
  expect(all.map((_, n) => fromZero(all, n))).toEqual([true, false, false, false, true]);
  expect(fromZero([], 0)).toBe(false);
});

test('the checksum is the one of the board', () => { // the same steps and numbers as in test_control
  expect([sum([]), sum([['HOLD', 5, 1, 10], ['RAMP', 12.34, 0.057, 86400], ['OFF', 0, 0, 1.5]])]).toEqual([65535, 49748]);
});

test('every step is wide enough to see', () => {
  const w = widths(ALL);
  expect(Math.min(...w)).toBeGreaterThan(0.04);
  expect(w.reduce((a, b) => a + b)).toBeCloseTo(1);
  expect(widths([['HOLD', 1, 1, 10], ['HOLD', 2, 1, 30]])).toEqual([0.25, 0.75]);
});

test('a file there and back', () => {
  expect(write(ALL)).toBe('type,volts,amps,seconds\r\nhold,5,1,10\r\noff,,,5\r\nramp,12.5,0.25,3600\r\n');
  expect(read(write(ALL))).toEqual({ steps: ALL });
});

test('files from spreadsheets', () => {
  const want = { steps: [['HOLD', 3.3, 0.5, 10], ['OFF', 0, 0, 2]] };
  expect(read('type;volts;amps;seconds\nhold;3,3;0,5;10\noff;;;2')).toEqual(want);
  expect(read('\uFEFFType\tVolts\tAmps\tSeconds\r\nHold\t3.3\t0.50\t10\r\nOFF\t\t\t2\r\n\t\t\t\r\n')).toEqual(want);
  expect(read('note,seconds,amps,volts,type\n"a, b",10,"0,5",3.30,hold\n,2,,,off\n,,,,\n')).toEqual(want); // other columns, another order
});

test('mistakes are named, nothing is corrected', () => {
  const bad = (...lines: string[]) => read(['type,volts,amps,seconds', ...lines].join('\n'));
  expect(bad('hold,5,1,10', '', 'hold,75,1,10')).toEqual({ mistakes: [{ line: 4, kind: 'range', what: 0 }] });
  expect(bad('hold,5,7,0', 'jump,5,1,1', 'hold,-1,x,')).toEqual({ mistakes: [
    { line: 2, kind: 'range', what: 1 }, { line: 2, kind: 'range', what: 2 }, { line: 3, kind: 'type', text: 'jump' },
    { line: 4, kind: 'range', what: 0 }, { line: 4, kind: 'range', what: 1 }, { line: 4, kind: 'range', what: 2 }] });
  expect(bad('hold,5.005,1,1.0005')).toEqual({ mistakes: [{ line: 2, kind: 'digits', what: 0 }, { line: 2, kind: 'digits', what: 2 }] });
  expect(bad('off,,,5', 'hold,5,1,1')).toEqual({ mistakes: [{ line: 2, kind: 'first' }] });
  expect(bad(...Array(MOST + 1).fill('hold,5,1,1'))).toEqual({ wrong: 'many' });
  expect(bad()).toEqual({ wrong: 'empty' });
  for (const text of ['', '\x89PNG\r\n\x1a\n\0\0\0', csv([row(0, ON, 5, 1, 5)])]) expect(read(text)).toEqual({ wrong: 'file' });
});

test('the example in the guide', () => {
  expect(read(guide.match(/type,volts[^`]*/)![0].replace(/^ +/gm, ''))).toMatchObject({ steps: [['HOLD', 5, 1, 10], ['RAMP', 12, 1, 60], ['OFF', 0, 0, 5], ['HOLD', 12, 0.5, 60]] });
});
