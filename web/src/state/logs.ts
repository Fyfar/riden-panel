import { signal } from '@preact/signals';
import { api } from '../api';
import { decode, full, list, newest, same, SECTOR, type Content, type Log } from '../log';
import { t } from '../text/en';
import { dev, error, post } from './supply';

const AT_ONCE = 8; // sectors per request

export const logs = signal<Log[]>([]);
/** The sector used last. */
export const last = signal(-1);
/** The log on the chart, null = the live readings. */
export const opened = signal<{ log: Log; content: Content } | null>(null);
/** The log being loaded and how much of it is here, 0 to 1. */
export const loading = signal<{ id: number; done: number } | null>(null);

const kept = new Map<number, Uint8Array>(); // sectors of one log that won't change any more, by seq
let wanted = 0;                              // the id to show
let shown = { rows: 0, marks: 0, on: false }; // how far the running log was when it was read

const bytes = async (path: string) => new Uint8Array(await (await api(path)).arrayBuffer());
const progress = () => { const { rows, marks, on } = dev.value.log; return { rows, marks, on }; };
/** Whether the running log has enough news. All of it is read and decoded again, so a long one waits for 1 % more rows. */
export const news = (was: typeof shown, now: typeof shown) => now.on != was.on || now.marks != was.marks || now.rows > was.rows * 1.01;

export async function loadLogs() {
  const index = await bytes('log/index');
  logs.value = list(index);
  last.value = newest(index);
}

/** Loads what is not here yet, a few sectors at a time. Stops when another log is wanted. */
async function load(log: Log) {
  const have = new Map(kept), missing = log.parts.filter(p => !kept.has(p.seq));
  for (let k = 0; k < missing.length;) {
    let n = 1;
    while (n < AT_ONCE && missing[k + n]?.sector == missing[k].sector + n) n++;
    const b = await bytes(`log/data?sector=${missing[k].sector}&count=${n}`);
    if (wanted != log.id) return;
    missing.slice(k, k + n).forEach((p, j) => {
      const one = b.subarray(j * SECTOR, (j + 1) * SECTOR);
      if (!same(one, p)) return; // a newer log has taken its place meanwhile
      have.set(p.seq, one);
      if (full(one)) kept.set(p.seq, one);
    });
    k += n;
    if (loading.value) loading.value = { id: log.id, done: k / missing.length };
  }
  return have;
}

/** Shows a log, 0 = the live readings. */
export async function open(id: number) {
  const again = opened.value?.log.id == id;
  if (wanted != id) kept.clear();
  wanted = id;
  if (!id) {
    loading.value = opened.value = null;
    return;
  }
  const now = progress();
  if (!again) loading.value = { id, done: 0 };
  try {
    await loadLogs();
    const log = logs.value.find(l => l.id == id), have = log && await load(log);
    if (wanted != id) return;
    if (have) opened.value = { log, content: decode(log, have) };
    else error.value = t.log.gone;
    shown = now;
  } catch (e) {
    if (wanted == id && !again) error.value = t.log.failed((e as Error).message);
  }
  if (wanted != id) return;
  loading.value = null;
  if (!opened.value) wanted = 0;
}

let following = false;
/** Keeps the running log on the chart up to date. */
export async function follow() {
  const { id } = dev.value.log;
  if (following || document.hidden || opened.value?.log.id != id || !news(shown, progress())) return;
  following = true;
  await open(id);
  following = false;
}

const start = (every: number, name: string, how: object) => post('log/start', { every: String(every), time: String(Math.floor(Date.now() / 1000)), name, ...how });
export const startLog = (every: number, output: boolean, name: string) => start(every, name, { output: output ? '1' : '0' });
/** For the sequence that waits or runs now. It is not held up if this fails. */
export async function logSequence(every: number, name: string) {
  if (!await start(every, name, { sequence: '1' })) error.value = `${t.seq.notLogged} ${error.value}`;
}
/** Not one that has ended and is only being saved. */
export const logRuns = () => dev.value.log.on && !dev.value.log.end;
export const stopLog = () => post('log/stop');
export const markLog = () => post('log/mark');
/** 0 = all, but never the running one. The board needs a few seconds for a long one, so the list doesn't wait for it. */
export async function deleteLog(id: number) {
  if (!await post('log/delete', { id: String(id) })) return;
  const { on, id: running } = dev.value.log, stays = (l: Log) => (on && l.id == running) || (id > 0 && l.id != id);
  if (opened.value && !stays(opened.value.log)) open(0);
  logs.value = logs.value.filter(stays);
}
