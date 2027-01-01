// Settings changed on the page but not yet taken by the supply.
import { computed, effect, signal } from '@preact/signals';
import { FIELD, fmt, KEYS, type Key } from '../format';
import { dev, send } from './supply';

type Draft = Partial<Record<Key, number>>;
export const draft = signal<Draft>({});
/** Waiting for the Apply button. */
export const held = signal(false);
/** A change is on its way to the supply. */
export const sending = signal(false);
export const ask = signal(false);
try {
  ask.value = localStorage.getItem('rk-ask') == '1';
} catch {}

export function setAsk(on: boolean) {
  ask.value = on;
  try {
    localStorage.setItem('rk-ask', on ? '1' : '0');
  } catch {}
}

export const want = (k: Key) => draft.value[k] ?? dev.value[k];
/** The most a field takes now: the voltage has to stay below the cutoff and within what the input allows. */
export const top = (k: Key) => (k == 'vset' ? Math.max(0, Math.min(FIELD.vset.max, dev.value.vmax, +(want('ovp') - 0.01).toFixed(2))) : FIELD[k].max);
export const staged = computed(() => KEYS.filter(k => k in draft.value));
/** It would switch a live output off, so it waits for Apply. */
const trips = () => !!dev.value.on && want('vset') >= want('ovp');
/** More than the supply can deliver. A value already set stays valid when the input sags. */
export const blocked = () => (draft.value.vset ?? 0) > dev.value.vmax;
export const waiting = computed(() => staged.value.length > 0 && (held.value || blocked() || trips()));

const same = (k: Key, x: number) => x === +fmt(k, dev.value[k]);

/** how: 'preset' always asks on a live output, 'drag' waits for release(), which then asks as well. */
export function stage(set: Draft, how?: 'preset' | 'drag') {
  const next = { ...draft.value };
  for (const k of Object.keys(set) as Key[]) {
    const x = +Math.min(FIELD[k].max, Math.max(0, set[k]!)).toFixed(FIELD[k].digits);
    if (same(k, x)) delete next[k];
    else next[k] = x;
  }
  draft.value = next;
  if (!staged.value.length) held.value = false;
  else if (how != 'drag') release(how == 'preset');
}

// Decided when the change under way is done: send what came meanwhile, or let it wait for Apply.
let again = false, hold = false;
export function release(preset = false) {
  const asks = !!dev.value.on && (ask.value || preset);
  if (sending.value) {
    again = true;
    hold ||= asks;
    return;
  }
  if (asks) held.value = staged.value.length > 0;
  if (staged.value.length && !held.value && !blocked() && !trips()) commit();
}

export async function commit() {
  if (sending.value) return release();
  sending.value = true;
  const sent = { ...draft.value }, ok = await send(sent);
  sending.value = false;
  const next = { ...draft.value };
  if (ok) for (const k of KEYS) if (next[k] === sent[k]) delete next[k];
  draft.value = next;
  held.value = !ok || (hold && staged.value.length > 0); // a failed change stays on screen until it is applied again or undone
  const more = again && ok;
  again = hold = false;
  if (more) release();
}

export function undo() {
  draft.value = {};
  held.value = false;
}

// What the supply already has is no longer a change.
effect(() => {
  dev.value;
  const now = draft.peek(), left = KEYS.filter(k => k in now && !same(k, now[k]!));
  if (left.length == KEYS.filter(k => k in now).length) return;
  draft.value = Object.fromEntries(left.map(k => [k, now[k]]));
  if (!left.length && !sending.peek()) held.value = false;
});
