import type { StepKind, Step } from './api';
import { num } from './format';
import { LIMITS, MOST, off } from './steps';

// A sequence as a CSV file: type,volts,amps,seconds.
const COLUMNS = ['type', 'volts', 'amps', 'seconds'];

export const write = (all: Step[]) => [COLUMNS, ...all.map(q => (off(q) ? ['off', '', '', q[3]] : [q[0].toLowerCase(), ...q.slice(1)]))].map(x => x.join()).join('\r\n') + '\r\n';

/** what: 0 to 2 for volts, amps and seconds. */
export type Mistake = { line: number } & ({ kind: 'type'; text: string } | { kind: 'range' | 'digits'; what: number } | { kind: 'first' });
export type Content = { steps: Step[] } | { mistakes: Mistake[] } | { wrong: 'file' | 'empty' | 'many' };

/** Splits at a separator, but not inside quotes. */
const split = (line: string, by: string) => line.split(new RegExp(`${by}(?=(?:[^"]*"[^"]*")*[^"]*$)`)).map(x => x.trim().replace(/^"(.*)"$/, '$1').trim());

function value(text: string, what: number): number | 'range' | 'digits' {
  const x = num(text), { min, max, digits } = LIMITS[what];
  if (!(x >= min && x <= max)) return 'range';
  return Math.abs(x - +x.toFixed(digits)) > 1e-9 ? 'digits' : x;
}

/** One row with its cells in the order of COLUMNS. before: the step above it, if there is one. */
function step([type, ...fields]: string[], line: number, before?: Step): { q: Step; bad: Mistake[] } {
  const kind = type.toUpperCase() as StepKind, rest = kind == 'OFF';
  if (!['HOLD', 'RAMP', 'OFF'].includes(kind)) return { q: ['OFF', 0, 0, 0], bad: [{ line, kind: 'type', text: type }] };
  const values = fields.map((f, what) => (rest && what < 2 ? 0 : value(f, what)));
  const bad = values.flatMap((v, what): Mistake[] => (typeof v == 'string' ? [{ line, kind: v, what }] : []));
  if (rest && !before) bad.unshift({ line, kind: 'first' });
  return { q: [kind, ...values] as Step, bad };
}

/** Reads what write() or a spreadsheet has written. Corrects nothing: a file with a mistake gives no steps. */
export function read(text: string): Content {
  const lines = text.replace(/^\uFEFF/, '').split(/\r\n|\r|\n/).map((x, k) => ({ x, line: k + 1 })).filter(({ x }) => /[^\s;,"]/.test(x));
  const head = lines.shift()?.x.toLowerCase() ?? '', by = [';', '\t', ','].find(s => COLUMNS.every(c => split(head, s).includes(c)));
  if (!by) return { wrong: 'file' };
  if (!lines.length) return { wrong: 'empty' };
  if (lines.length > MOST) return { wrong: 'many' };
  const at = COLUMNS.map(c => split(head, by).indexOf(c)), steps: Step[] = [], mistakes: Mistake[] = [];
  for (const { x, line } of lines) {
    const cells = split(x, by), { q, bad } = step(at.map(k => cells[k] ?? ''), line, steps.at(-1));
    steps.push(q);
    mistakes.push(...bad);
  }
  return mistakes.length ? { mistakes } : { steps };
}
