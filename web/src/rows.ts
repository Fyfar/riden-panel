// What the chart, the figures and the CSV file are made of. No page in here, so all of it can be tested.

/** Lowest, average, highest. */
type Range = [number, number, number];
/** The readings of one interval, which ends at t. */
export interface Row { t: number; f: number; v: Range; i: Range; p: number }

/** Flags of a row. The bits from 4 up hold the protection that tripped: 1 voltage, 2 current, 3 another. */
export const ON = 1, CC = 2, NONE = 4, KEYPAD = 8, TRIP = 4;

export const row = (t: number, f: number, v = 0, i = 0, p = v * i): Row => ({ t, f, v: [v, v, v], i: [i, i, i], p });

/** One second of the board's history, see firmware/src/history.h. */
export function unpack(t: number, v: number, i: number): Row {
  if (v == 0xffff) return row(t, NONE | (i == 1 ? KEYPAD : 0));
  return row(t, (v >> 13 & 1 ? ON : 0) | (v >> 14 & 1 ? CC : 0) | (i >> 13 & 3) << TRIP, (v & 0x1fff) / 100, (i & 0x1fff) / 1000);
}

export const mode = (f: number) => (f & NONE ? 'none' : !(f & ON) ? 'off' : f & CC ? 'cc' : 'cv');

const LATE = 3000; // a reading may come this much later before the time in between counts as missing
/** The time before row k that has no readings. */
const lost = (rows: Row[], k: number, every: number) => {
  const d = k ? rows[k].t - rows[k - 1].t : 0;
  return d > every + LATE ? d - every : 0;
};

/** For uPlot: times, then volts, amps and watts, each as lowest, average and highest. A gap in the readings is a null. */
export function columns(rows: Row[], every = 1000) {
  const times: number[] = [], of = () => [[], [], []] as (number | null)[][], v = of(), i = of(), p: (number | null)[] = [];
  const add = (t: number, r?: Row) => {
    times.push(t);
    for (let n = 0; n < 3; n++) v[n].push(r ? r.v[n] : null), i[n].push(r ? r.i[n] : null);
    p.push(r ? r.p : null);
  };
  rows.forEach((r, k) => {
    if (lost(rows, k, every)) add(r.t - every);
    add(r.t, r.f & NONE ? undefined : r);
  });
  return { times, lines: [v, i, [p, p, p]] };
}

interface Figures { v: Range; i: Range; p: Range; ah: number; wh: number; time: number; missing: number }
/** Everything about the time between from and to. Calls each with every row in it and the figures so far. */
export function figures(rows: Row[], from: number, to: number, every = 1000, each?: (k: number, f: Figures) => void): Figures {
  const none = (): Range => [Infinity, 0, -Infinity], f: Figures = { v: none(), i: none(), p: none(), ah: 0, wh: 0, time: 0, missing: 0 };
  const within = (a: number, b: number) => Math.max(0, Math.min(b, to) - Math.max(a, from));
  const add = (x: Range, y: Range, ms: number) => {
    x[0] = Math.min(x[0], y[0]);
    x[1] += (y[1] - x[1]) * (ms / f.time);
    x[2] = Math.max(x[2], y[2]);
  };
  rows.forEach((r, k) => {
    const start = k ? rows[k - 1].t : r.t - every, gap = lost(rows, k, every), ms = within(start + gap, r.t);
    f.missing += within(start, start + gap);
    if (!ms) return;
    if (r.f & NONE) f.missing += ms;
    else {
      f.time += ms;
      add(f.v, r.v, ms);
      add(f.i, r.i, ms);
      add(f.p, [r.p, r.p, r.p], ms);
      f.ah += (r.i[1] * ms) / 3.6e6;
      f.wh += (r.p * ms) / 3.6e6;
    }
    each?.(k, f);
  });
  return f;
}

export type Kind = 'on' | 'off' | 'cc' | 'cv' | 'ovp' | 'ocp' | 'trip' | 'keypad' | 'silent' | 'back' | 'power' | 'set' | 'step' | 'mark' | 'dropped';
/** What usually means trouble. */
export const BAD: Kind[] = ['cc', 'ovp', 'ocp', 'trip'];
/** n: number of the mark or step, or why the output went off. v, i: the settings at that time. */
export interface Mark { t: number; kind: Kind; n?: number; v?: number; i?: number }

function silence(before: number, is: number): Kind[] {
  if (!(is & NONE)) return before & NONE ? ['back'] : [];
  return before & NONE && !((is ^ before) & KEYPAD) ? [] : [is & KEYPAD ? 'keypad' : 'silent'];
}
/** What the output did between two rows with readings. */
function output(was: number, is: number): Kind[] {
  const trip = is >> TRIP;
  if (trip && trip != was >> TRIP) return [(['ovp', 'ocp'] as Kind[])[trip - 1] ?? 'trip'];
  return (was ^ is) & ON ? [is & ON ? 'on' : 'off'] : [];
}
/** A switch-on starts in CV unless it says otherwise. */
function limit(was: number, is: number): Kind[] {
  const cc = is & CC;
  return is & ON && cc != (was & ON ? was & CC : 0) ? [cc ? 'cc' : 'cv'] : [];
}

export function marks(rows: Row[]): Mark[] {
  const out: Mark[] = [];
  let known = rows.find(r => !(r.f & NONE))?.f ?? 0, before = rows[0]?.f ?? 0;
  for (const { t, f } of rows) {
    const is = f & NONE ? known : f;
    for (const kind of [...silence(before, f), ...output(known, is), ...limit(known, is)]) out.push({ t, kind });
    before = f;
    known = is;
  }
  return [...out, ...power(rows)].sort((a, b) => a.t - b.t);
}

/** Lowest and highest of the last few values, in constant time per value. */
class Extremes {
  private low: [number, number][] = [];
  private high: [number, number][] = [];
  add(k: number, x: number) {
    while (this.low.length && this.low.at(-1)![1] >= x) this.low.pop();
    while (this.high.length && this.high.at(-1)![1] <= x) this.high.pop();
    this.low.push([k, x]);
    this.high.push([k, x]);
  }
  drop(before: number) {
    if (this.low[0]?.[0] < before) this.low.shift();
    if (this.high[0]?.[0] < before) this.high.shift();
  }
  /** How far apart they are, as a part of the highest. */
  get spread() { return 1 - this.low[0][1] / this.high[0][1]; }
}

/** Where the load looks like constant power: a guess, the supply only knows CC and CV. */
function power(rows: Row[]): Mark[] {
  const out: Mark[] = [];
  let first = 0, said = -1, w = new Extremes(), v = new Extremes();
  rows.forEach((r, k) => {
    if (!(r.f & ON) || r.f & NONE || r.p < 0.1) {
      first = k + 1;
      w = new Extremes();
      v = new Extremes();
      return;
    }
    w.add(k, r.p);
    v.add(k, r.v[1]);
    while (w.spread > 0.03) {
      first++;
      w.drop(first);
      v.drop(first);
    }
    if (k - first < 9 || v.spread <= 0.1) return;
    if (first > said) out.push({ t: rows[first].t, kind: 'power' });
    said = k;
  });
  return out;
}

interface Label { x: number; text: string; all: Mark[] }
/** Puts marks that would cover each other under one label with a count, named after the first that means trouble. x: where a time is, wide: how wide a text is,
 * most: where the last one has to end. */
export function labels(all: Mark[], x: (t: number) => number, text: (m: Mark) => string, wide: (text: string) => number, most: number): Label[] {
  const out: Label[] = [];
  let free = -Infinity;
  for (const m of all) {
    const last = out.at(-1), at = Math.min(x(m.t), most - wide(`${text(m)} +99`));
    if (last && at < free) {
      last.all.push(m);
      last.text = `${text(last.all.find(x => BAD.includes(x.kind)) ?? last.all[0])} +${last.all.length - 1}`;
    } else out.push({ x: at, text: text(m), all: [m] });
    const l = out.at(-1)!;
    free = l.x + wide(l.text);
  }
  return out;
}

const two = (x: number) => String(x).padStart(2, '0');
/** Local time, in a form spreadsheets understand. */
export const stamp = (t: number) => {
  const d = new Date(t);
  return `${d.getFullYear()}-${two(d.getMonth() + 1)}-${two(d.getDate())} ${two(d.getHours())}:${two(d.getMinutes())}:${two(d.getSeconds())}`;
};

/** Every row there is, each with what happened since the one before. */
export function csv(rows: Row[], every = 1000, all = marks(rows)) {
  const out = ['time,elapsed_s,v_min,v_avg,v_max,a_min,a_avg,a_max,w_avg,ah,wh,output,mode,event'];
  let start = 0, next = 0;
  figures(rows, -Infinity, Infinity, every, (k, f) => {
    const { t, f: flags, v, i, p } = rows[k], none = flags & NONE;
    start ||= t;
    const first = next;
    while (next < all.length && (all[next].t <= t || k == rows.length - 1)) next++;
    const events = all.slice(first, next).map(m => (m.kind == 'mark' || m.kind == 'step' ? m.kind + m.n : m.kind)).join(' ');
    out.push([stamp(t), Math.round((t - start) / 1000), ...(none ? Array(7).fill('') : [...v.map(x => x.toFixed(2)), ...i.map(x => x.toFixed(3)), p.toFixed(2)]),
      f.ah.toFixed(6), f.wh.toFixed(6), none ? '' : flags & ON ? 'on' : 'off', none || !(flags & ON) ? '' : mode(flags), events].join());
  });
  return out.join('\r\n') + '\r\n';
}
