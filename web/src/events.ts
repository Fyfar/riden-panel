// The board's event list, see firmware/src/events.h. No page in here, so all of it can be tested.
import { stamp } from './rows';

const KINDS = ['text', 'start', 'on', 'off', 'trip', 'set', 'cutoffs', 'begin', 'end', 'refused', 'failed', 'comm', 'silent', 'back', 'connected', 'disconnected',
  'wifiLost', 'wifi', 'joined', 'left', 'turnedAway', 'browser'] as const;
/** The last three come from the page itself. */
type EventKind = Exclude<(typeof KINDS)[number], 'text'> | 'gap' | 'boardLost' | 'board' | 'unknown';
/** t: of the first one. lasted: seconds from there to the last of count. a, b: volts and amps. n: its number since the board's start, none if the page made it. */
export interface Entry { t: number; kind: EventKind; boot?: number; n?: number; count: number; lasted: number; who: number; ip: string; value: number; a: number; b: number; text: string }
/** Requests to the supply since the board's start, and those that failed: no answer, incomplete, damaged, wrong. */
export type Counts = [number, number, number, number, number];
export interface Batch { boot: number; changes: number; start: number; first: number; counts: Counts; all: Entry[] }

const FORMAT = 0x31545645, HEAD = 44, SLOT = 20, MOST = 1000;

export const own = (kind: EventKind, t: number, count = 1): Entry => ({ t, kind, count, lasted: 0, who: 0, ip: '', value: 0, a: 0, b: 0, text: '' });

/** now: the time on this device when the answer came. */
export function decode(bytes: ArrayBuffer, now: number): Batch {
  const d = new DataView(bytes), word = (k: number) => d.getUint32(4 * k, true);
  if (bytes.byteLength < HEAD || word(0) != FORMAT || bytes.byteLength != HEAD + word(4) * SLOT) throw Error('unknown event list');
  const boot = word(1), start = now - word(2) * 1000, first = word(3), all: Entry[] = [];
  for (let at = HEAD; at < bytes.byteLength; at += SLOT) {
    const kind = KINDS[d.getUint8(at)] ?? 'unknown', short = (k: number) => d.getUint16(at + k, true);
    if (kind == 'text') {
      const last = all.at(-1);
      if (last) last.text = new TextDecoder().decode(new Uint8Array(bytes, at + 1, SLOT - 1)).replace(/\0.*/s, '');
      continue;
    }
    all.push({
      t: start + d.getUint32(at + 4, true) * 1000, kind, boot, n: first + all.length, count: short(12), lasted: short(14), who: d.getUint8(at + 1),
      ip: [8, 9, 10, 11].map(k => d.getUint8(at + k)).join('.'), value: d.getInt16(at + 2, true), a: short(16) / 100, b: short(18) / 1000, text: '',
    });
  }
  return { boot, changes: word(5), start, first, counts: [6, 7, 8, 9, 10].map(word) as Counts, all };
}

/** Adds what the board has now to what the page has. What the board has forgotten stays, and a gap says how much was missed. start: when the board started, as first worked out. */
export function join(known: Entry[], now: Batch, start = now.start): Entry[] {
  const old = known.filter(e => e.boot != now.boot || e.n! < now.first), before = old.filter(e => e.boot == now.boot).at(-1), missed = now.first - (before ? before.n! + 1 : 0);
  const all = now.all.map(e => ({ ...e, t: e.t + start - now.start }));
  const gap = missed > 0 && all.length && !old.some(e => e.kind == 'gap' && e.t == all[0].t) ? [own('gap', all[0].t, missed)] : [];
  return [...old, ...gap, ...all].sort((x, y) => x.t - y.t).slice(-MOST);
}

/** One line for each, oldest first. */
export const file = (all: Entry[], say: (e: Entry) => string, head: string[]) => [...head, '', ...all.map(e => `${stamp(e.t)}  ${say(e)}`)].join('\r\n') + '\r\n';
