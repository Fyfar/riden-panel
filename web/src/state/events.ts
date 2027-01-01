import { signal } from '@preact/signals';
import { api } from '../api';
import { decode, join, own, type Counts, type Entry } from '../events';

/** Oldest first. */
export const events = signal<Entry[]>([]);
export const counts = signal<Counts>([0, 0, 0, 0, 0]);

const PAUSE = 2000; // a script in a loop changes the list with every line
let heard = -1, loadedAt = -PAUSE, loading = false; // heard: the board's count of changes that the list has
let boot = 0, start = 0;
let answeredAt = 0, lost = false; // the board's last answer

async function load() {
  loading = true;
  loadedAt = performance.now();
  try {
    const now = decode(await (await api('events')).arrayBuffer(), Date.now());
    if (now.boot != boot) ({ boot, start } = now);
    events.value = join(events.value, now, start);
    counts.value = now.counts;
    heard = now.changes;
  } catch { /* the next reading of the state tries again */ } finally {
    loading = false;
  }
}

/** The board has answered. changes: its count of events. behind: it may have restarted since. */
export function answered(changes: number, behind: boolean) {
  answeredAt = Date.now();
  if (lost) events.value = [...events.value, own('board', answeredAt)];
  lost = false;
  if (behind) heard = -1;
  if (changes != heard && !loading && performance.now() - loadedAt >= PAUSE) load();
}

/** The board doesn't answer. That began after its last answer. */
export function unanswered() {
  if (answeredAt && !lost) events.value = [...events.value, own('boardLost', answeredAt)];
  lost = true;
}
