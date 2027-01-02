export type Key = 'vset' | 'iset' | 'ovp' | 'ocp';
export const FIELD: Record<Key, { unit: 'V' | 'A'; digits: number; min: number; max: number }> = {
  vset: { unit: 'V', digits: 2, min: 0, max: 60 },
  iset: { unit: 'A', digits: 3, min: 0, max: 6.1 },
  ovp: { unit: 'V', digits: 2, min: 0, max: 62 },
  ocp: { unit: 'A', digits: 3, min: 0, max: 6.2 },
};
/** What the supply at hand can do. The fields above start with an RK6006. imax: highest current limit, step: what it counts in, mA. */
export function setLimits({ imax, step }: { imax: number; step: number }) {
  const digits = step < 10 ? 3 : 2;
  Object.assign(FIELD.iset, { max: imax, digits });
  Object.assign(FIELD.ocp, { max: +(imax + 0.1).toFixed(1), digits });
}
export const KEYS = Object.keys(FIELD) as Key[];
export const fmt = (k: Key, x: number) => x.toFixed(FIELD[k].digits);

/** x within the limits, with so many digits after the point. */
export const fit = (x: number, { min = 0, max, digits }: { min?: number; max: number; digits: number }) => +Math.min(max, Math.max(min, x)).toFixed(digits);

export const clock = (t: number) => new Date(t).toLocaleTimeString([], { hour: '2-digit', minute: '2-digit', second: '2-digit' });

const scale = (steps: number[]) => (x: number) => {
  const p = 10 ** Math.floor(Math.log10(x));
  return steps.find(m => m * p >= x * 0.9999)! * p;
};
/** The next round number, for the top of a chart. */
export const nice = scale([1, 1.5, 2, 3, 4, 5, 6, 8, 10]);
/** The same, but it also splits into four round steps. */
export const quart = scale([1, 1.2, 1.6, 2, 4, 6, 8, 10]);

/** A typed number, with a point or a comma. NaN if it isn't one. */
export const num = (s: string) => (/^\s*\d*[.,]?\d+\s*$/.test(s) ? parseFloat(s.replace(',', '.')) : NaN);
export const hms = (s: number) => [s / 3600, (s / 60) % 60, s % 60].map(x => String(Math.floor(x)).padStart(2, '0')).join(':');

/** Up to 5 steps the supply can read 0 A while it limits, so the board takes its CC flag as it is, and that can be false. */
export const smallLimit = (amps: number) => amps < 5.5 * 10 ** -FIELD.iset.digits;
export const smallest = () => `${5 * 10 ** (3 - FIELD.iset.digits)} mA`;
