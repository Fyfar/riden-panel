import type { Step } from './api';

/** The rules for the steps of a sequence. No DOM here, tested in steps.test.ts. */
export const MOST = 10; // as the board
/** Highest value and digits after the point: volts, amps, seconds. */
export const LIMITS = [{ min: 0, max: 60, digits: 2 }, { min: 0, max: 6.1, digits: 3 }, { min: 1, max: 86400, digits: 0 }] as const;

export const off = (q: Step) => q[0] == 'OFF';
/** The first step is what the press switches on, so it can't be Off. */
export const valid = (all: Step[]) => all.length > 0 && all.length <= MOST && !off(all[0]);

export const remove = (all: Step[], n: number) => all.filter((_, m) => m != n);
/** A copy of step n below it. */
export const insert = (all: Step[], n: number) => [...all.slice(0, n + 1), [...all[n]] as Step, ...all.slice(n + 1)];
export function shift(all: Step[], n: number, by: number) {
  const rest = remove(all, n);
  rest.splice(n + by, 0, all[n]);
  return rest;
}
export const canShift = (all: Step[], n: number, by: number) => n + by >= 0 && n + by < all.length && valid(shift(all, n, by));

const put = (all: Step[], n: number, what: number, value: number | 'OFF') => all.map((q, m) => (m == n ? (q.map((x, j) => (j == what ? value : x)) as Step) : q));
export const set = (all: Step[], n: number, what: number, value: number) => put(all, n, what, value);
/** Between Hold and Off. Back to Hold it gets the voltage of the last step before it that has one. */
export function setOff(all: Step[], n: number, on: boolean) {
  return put(all, n, 0, on ? 'OFF' : all.slice(0, n).filter(q => !off(q)).at(-1)?.[0] ?? 5);
}

/** Why the supply can't run a step now. */
export const problem = (q: Step, { ovp, vmax }: { ovp: number; vmax: number }) =>
  (q[0] == 'OFF' ? undefined : q[0] > vmax ? 'supply' : q[0] >= ovp ? 'cutoff' : undefined);

export const total = (all: Step[]) => all.reduce((sum, q) => sum + q[2], 0);
export const highest = (all: Step[], what: 0 | 1 = 0) => Math.max(0, ...all.filter(q => !off(q)).map(q => q[what] as number));

/** The part of the width that each step gets in a drawing: by its time, but never too little to see. */
export function widths(all: Step[], least = 0.05) {
  const sum = total(all), parts = all.map(q => Math.max(least, q[2] / sum)), wide = parts.reduce((a, b) => a + b, 0);
  return parts.map(x => x / wide);
}
