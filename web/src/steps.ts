import type { StepKind, Step } from './api';
import { FIELD } from './format';
import { crc16 } from './log';

/** The rules for the steps of a sequence. No DOM here, tested in steps.test.ts. */
export const MOST = 30; // as the board
/** Highest value and digits after the point: volts, amps, seconds. */
export const LIMITS = [{ min: 0, ...FIELD.vset }, { min: 0, ...FIELD.iset }, { min: 1, max: 86400, digits: 3 }];
/** In the board's order. */
export const KINDS: StepKind[] = ['HOLD', 'RAMP', 'OFF'];

export const off = (q: Step) => q[0] == 'OFF';
/** The first step is what the press switches on, so it can't be Off. */
export const valid = (all: Step[]) => all.length <= MOST && !(all[0] && off(all[0]));

export const remove = (all: Step[], n: number) => all.filter((_, m) => m != n);
/** A copy of step n below it. */
export const insert = (all: Step[], n: number) => [...all.slice(0, n + 1), [...all[n]] as Step, ...all.slice(n + 1)];
export function shift(all: Step[], n: number, by: number) {
  const rest = remove(all, n);
  rest.splice(n + by, 0, all[n]);
  return rest;
}
export const canShift = (all: Step[], n: number, by: number) => n + by >= 0 && n + by < all.length && valid(shift(all, n, by));

/** what: 1 to 3 for volts, amps and seconds. */
export const set = (all: Step[], n: number, what: number, value: number) => all.map((q, m) => (m == n ? (q.map((x, j) => (j == what ? value : x)) as Step) : q));
/** After Off a step gets the values of the last one before it that has some. */
export function setKind(all: Step[], n: number, kind: StepKind) {
  const [, v, i] = off(all[n]) ? all.slice(0, n).filter(q => !off(q)).at(-1)! : all[n];
  return all.map((q, m): Step => (m != n ? q : kind == 'OFF' ? [kind, 0, 0, q[3]] : [kind, v, i, q[3]]));
}

/** A ramp that is the first step or follows Off starts from 0 V. */
export const fromZero = (all: Step[], n: number) => all[n]?.[0] == 'RAMP' && (!n || off(all[n - 1]));
/** Where step n begins: volts (1) or amps (2). */
export const startOf = (all: Step[], n: number, what: 1 | 2) => (all[n][0] != 'RAMP' ? all[n][what] : !fromZero(all, n) ? all[n - 1][what] : what == 1 ? 0 : all[n][what]);

/** The checksum of the steps as the board has them in its memory, see Steps::sum() in control.h. */
export function sum(all: Step[]) {
  const d = new DataView(new ArrayBuffer(all.length * 8));
  all.forEach(([kind, v, i, secs], n) => {
    d.setUint16(n * 8, Math.round(v * 100), true);
    d.setUint16(n * 8 + 2, Math.round(i * 1000), true);
    d.setUint32(n * 8 + 4, Math.round(secs * 1000) * 4 + KINDS.indexOf(kind), true);
  });
  return crc16(new Uint8Array(d.buffer));
}

/** Why the supply can't run a step now. */
export const problem = (q: Step, { ovp, vmax }: { ovp: number; vmax: number }) =>
  (off(q) ? undefined : q[1] > vmax ? 'supply' : q[1] >= ovp ? 'cutoff' : undefined);

export const total = (all: Step[]) => +all.reduce((sum, q) => sum + q[3], 0).toFixed(3);
export const highest = (all: Step[], what: 1 | 2 = 1) => Math.max(0, ...all.map(q => q[what]));

/** The part of the width that each step gets in a drawing: by its time, but never too little to see. */
export function widths(all: Step[], least = 0.05) {
  const time = total(all), parts = all.map(q => Math.max(least, q[3] / time)), wide = parts.reduce((a, b) => a + b, 0);
  return parts.map(x => x / wide);
}
