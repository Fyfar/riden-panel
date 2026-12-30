import { batch, signal } from '@preact/signals';
import { api, Refused, scpi, type Dev, type Slot, type Step } from '../api';
import type { Key } from '../format';
import { t } from '../text/en';

/** Time, volts, amps, watts; one a second. */
export type Point = [number, number, number, number];

export const dev = signal<Dev>({
  on: 0, vset: 0, iset: 0, ovp: 0, ocp: 0, v: 0, i: 0, p: 0, cc: 0, protect: 0, why: 0, vin: 0, vmax: 60, temp: 0,
  ah: 0, wh: 0, ton: 0, boot: 0, buzz: 0, light: 0, auto: [[0, 60, 0], [0, 2, 0], [0, 0.1, 0]], seq: [-1, 0, 0],
  armed: false, released: false, online: false, port: false, setup: '', setupPass: '', tx: 20, txFull: false, fw: 0, sn: 0, ver: '', ip: '', rssi: -99, uptime: 0,
});
/** There has been a first reading. */
export const seen = signal(false);
/** The supply's own keypad is in use: the board is silent, so no readings and no control. */
export const released = signal(false);
export const link = signal({ ok: false, text: t.link.connecting });
export const error = signal('');
export const hist = signal<Point[]>([]);
/** Readings per second. */
export const rate = signal(0);
export const slots = signal<Slot[]>([]);
export const steps = signal<Step[]>([]);

let busy = 0; // commands under way; readings from before them must not be shown after them
const times: number[] = [];

function setLink(ok: boolean, text: string) {
  if (link.value.ok != ok || link.value.text != text) link.value = { ok, text };
}

function accept(s: Dev) {
  released.value = s.released;
  if (s.released) return setLink(false, t.link.released);
  if (!s.online) return setLink(false, t.link.silent);
  const first = !seen.value, now = Date.now(), last = hist.value.at(-1);
  times.push(performance.now());
  if (times.length > 12) times.shift();
  batch(() => {
    dev.value = s;
    seen.value = true;
    setLink(true, t.link.connected);
    rate.value = times.length > 1 ? ((times.length - 1) / (times.at(-1)! - times[0])) * 1000 : 0;
    if (!last || now - last[0] >= 950) hist.value = [...hist.value.filter(p => p[0] >= now - 1.82e6), [now, s.v, s.i, s.p]];
  });
  if (first) loadSteps().then(loadSlots);
}

const refresh = async () => (await api('state')).json() as Promise<Dev>;

/** Counts as busy meanwhile. Shows what went wrong and returns whether it worked. */
async function act(run: () => Promise<Dev>) {
  busy++;
  error.value = '';
  try {
    const s = await run();
    busy--;
    accept(s);
    return true;
  } catch (e) {
    busy--;
    const text = (e as Error).message;
    error.value = e instanceof Refused ? t.error.refused(text) : t.error.unsure(text);
    return false;
  }
}

export const tell = (cmd: string) => act(async () => {
  await scpi(cmd);
  return refresh();
});

const SCPI = { vset: 'VOLT', iset: 'CURR', ovp: 'VOLT:PROT', ocp: 'CURR:PROT', buzz: 'SYST:BEEP:STAT', boot: 'OUTP:PON', light: 'DISP:BRIG' };
export const send = (set: Partial<Record<Key | 'buzz' | 'boot' | 'light', number>>) =>
  tell(Object.entries(set).map(([k, x]) => `:${SCPI[k as keyof typeof SCPI]} ${x}`).join(';'));

export const allowPort = (on: boolean) => act(async () => (await api('port', { on: on ? '1' : '0' })).json());

export const openSetup = () => act(async () => (await api('setup', {})).json());

export const setTx = (dbm: string) => act(async () => (await api('tx', { dbm })).json());
export const setSetupPass = (pass: string) => act(async () => (await api('setup-password', { pass })).json());

async function loadSteps() {
  try {
    if (!steps.value.length) steps.value = await (await api('sequence')).json();
  } catch {} // the Sequence tab then starts with one step of its own
}

/** Whether M1 to M9 could be read; undefined until tried. */
export const slotsOk = signal<boolean | undefined>(undefined);
export async function loadSlots() {
  try {
    slots.value = await (await api('presets')).json();
    slotsOk.value = true;
  } catch {
    slotsOk.value = false;
  }
}

/** The board keeps half an hour, so a reload or a sleeping tab loses nothing. */
async function loadHistory() {
  try {
    const a = new Uint16Array(await (await api('history')).arrayBuffer()), n = a.length / 2, now = Date.now(), all: Point[] = [];
    for (let k = 0; k < n; k++) {
      if (a[2 * k] == 0xffff) continue; // no reading
      const v = a[2 * k] / 100, i = a[2 * k + 1] / 1000;
      all.push([now - (n - 1 - k) * 1000, v, i, v * i]);
    }
    hist.value = all;
  } catch {}
}

async function poll() {
  if (!busy) {
    try {
      const s = await refresh();
      if (!busy) accept(s);
    } catch {
      if (!busy) setLink(false, t.link.unreachable);
    }
  }
  setTimeout(poll, 500);
}

export function connect() {
  poll();
  loadHistory();
  document.addEventListener('visibilitychange', () => {
    if (!document.hidden) loadHistory();
  });
}
