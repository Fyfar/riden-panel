import { batch, signal } from '@preact/signals';
import { api, Refused, scpi, type Dev, type Slot, type Step } from '../api';
import { setLimits, type Key } from '../format';
import { CC, KEYPAD, NONE, ON, row, TRIP, unpack, type Row } from '../rows';
import { sum } from '../steps';
import { t } from '../text/en';
import { answered, unanswered } from './events';

export const dev = signal<Dev>({
  on: 0, vset: 0, iset: 0, ovp: 0, ocp: 0, v: 0, i: 0, p: 0, cc: 0, protect: 0, why: 0, vin: 0, vmax: 60, temp: 0,
  ah: 0, wh: 0, ton: 0, boot: 0, buzz: 0, light: 0, auto: [[0, 60, 0], [0, 2, 0], [0, 0.1, 0]], seq: [-1, 0, 0, 0, 0, 0],
  armed: false, released: false, stay: false, online: false, port: false, setup: '', setupPass: '', tx: 20, txFull: false, model: 0, name: '', imax: 6.1, step: 1, fw: 0, sn: 0, chip: 'esp8266', ver: '', ip: '', rssi: -99, uptime: 0, erases: 0,
  log: { on: false, id: 0, every: 0, start: 0, rows: 0, room: 0, marks: 0, end: 0, waits: 0 }, mqtt: 0, addr: 1, ev: 0,
});
/** There has been a first reading. */
export const seen = signal(false);
/** Disconnected: the board is silent, so the supply's own keypad works, and there are no readings and no control. */
export const released = signal(false);
/** The supply's address that the board uses. Known also while the supply is silent. */
export const address = signal(1);
/** Why there is no control. Disconnecting on purpose is `released`. */
type Lost = 'silent' | 'unreachable' | 'unsupported';
export const link = signal<{ ok: boolean; text: string; lost?: Lost }>({ ok: false, text: t.link.connecting });
export const error = signal('');
/** The last half hour, one row a second. */
export const hist = signal<Row[]>([]);
/** Readings per second. */
export const rate = signal(0);
export const slots = signal<Slot[]>([]);
export const steps = signal<Step[]>([]);
/** The steps have been read, so none means that the board has none. */
export const stepsRead = signal(false);
/** Edits of the steps on their way to the board. */
export const saving = signal(0);

let busy = 0, runs = 0; // commands under way, and all so far: readings from before them must not be shown after them
let opened = false;     // whether the board has answered this page
let version = '';       // of the board when it first did
let behind = true;      // the board may have readings that this page has missed
const times: number[] = [];

function setLink(ok: boolean, text: string, lost?: Lost) {
  if (link.value.ok != ok || link.value.text != text) link.value = { ok, text, lost };
}

function record(flags: number, s?: Dev) {
  const now = Date.now(), last = hist.value.at(-1);
  if (!last || now - last.t >= 950) hist.value = [...hist.value.filter(r => r.t >= now - 1.82e6), row(now, flags, s?.v, s?.i, s?.p)];
}

/** What the board knows by itself, also while it has no connection to the supply. */
const own = ({ chip, model, name, imax, step, stay, port, setup, setupPass, tx, txFull, ver, ip, rssi, uptime, erases, log, mqtt, addr }: Dev) =>
  ({ chip, model, name, imax, step, stay, port, setup, setupPass, tx, txFull, ver, ip, rssi, uptime, erases, log, mqtt, addr });

/** The board has been updated since this page was loaded. Not while a command is under way. */
function outdated(s: Dev) {
  version ||= s.ver;
  return s.ver != version && !busy;
}

const away = (s: Dev): [string, Lost?] => s.released ? [t.link.released] : s.online ? [t.link.unsupported(s.model), 'unsupported'] : [t.link.silent(s.addr), 'silent'];

function accept(s: Dev) {
  if (outdated(s)) return location.reload();
  released.value = s.released;
  address.value = s.addr;
  setLimits(s);
  if (s.released || !s.online || !s.name) {
    dev.value = { ...dev.value, ...own(s) };
    record(NONE | (s.released ? KEYPAD : 0));
    return setLink(false, ...away(s));
  }
  const first = !seen.value;
  times.push(performance.now());
  if (times.length > 12) times.shift();
  batch(() => {
    dev.value = s;
    seen.value = true;
    setLink(true, t.link.connected);
    rate.value = times.length > 1 ? ((times.length - 1) / (times.at(-1)! - times[0])) * 1000 : 0;
    record((s.on && ON) | (s.cc && CC) | Math.min(s.protect, 3) << TRIP, s);
  });
  if (first) loadSteps().then(loadSlots);
  else if (!saving.value && (!stepsRead.value || sum(steps.value) != s.seq[5])) loadSteps(); // a script has changed them
}

const refresh = async () => (await api('state')).json() as Promise<Dev>;

export const explain = (e: Error) => t.error[e instanceof Refused ? 'refused' : 'unsure'](e.message);

const under = new Set<Promise<boolean>>();
/** Counts as busy meanwhile. Shows what went wrong and returns whether it worked. */
function act(run: () => Promise<Dev>) {
  const done = perform(run);
  under.add(done);
  done.then(() => under.delete(done));
  return done;
}
/** Waits for every command under way. Returns whether all of them worked. */
async function settled() {
  let ok = true;
  while (under.size) ok = !(await Promise.all(under)).includes(false) && ok;
  return ok;
}

async function perform(run: () => Promise<Dev>) {
  busy++;
  runs++;
  error.value = '';
  let s: Dev;
  try {
    s = await run();
  } catch (e) {
    error.value = explain(e as Error);
    return false;
  } finally {
    busy--;
  }
  accept(s);
  return true;
}

/** Reads the state now instead of at the next poll. */
export const reread = () => act(refresh);

export const tell = (cmd: string) => act(async () => {
  await scpi(cmd);
  return refresh();
});

/** Switches the output on, but only after the changes made just before have been taken. still: whether the user still wants it then. */
export async function turnOn(still: () => boolean) {
  if (await settled() && await reread() && still() && link.value.ok)
    await act(async () => {
      await scpi('OUTP ON', Math.round(dev.value.uptime * 1000));
      return refresh();
    });
}

const SCPI = { vset: 'VOLT', iset: 'CURR', ovp: 'VOLT:PROT', ocp: 'CURR:PROT', buzz: 'SYST:BEEP:STAT', boot: 'OUTP:PON', light: 'DISP:BRIG' };
export const send = (set: Partial<Record<Key | 'buzz' | 'boot' | 'light', number>>) =>
  tell(Object.entries(set).map(([k, x]) => `:${SCPI[k as keyof typeof SCPI]} ${x}`).join(';'));

/** For the board itself. It answers with its new state. */
export const post = (path: string, form = {}) => act(async () => (await api(path, form)).json());

export const allowPort = (on: boolean) => post('port', { on: on ? '1' : '0' });

export const stayConnected = (on: boolean) => post('stay', { on: on ? '1' : '0' });

export const setAddress = (x: string) => post('address', { address: x });

export const openSetup = () => post('setup');

export const setTx = (dbm: string) => post('tx', { dbm });
export const setSetupPass = (pass: string) => post('setup-password', { pass });

let reading: Promise<void> | undefined;
/** If it fails, the next reading of the state tries again. */
export const loadSteps = () => (reading ??= (async () => {
  try {
    const all = await (await api('sequence')).json();
    if (saving.value) return; // an edit made meanwhile counts
    steps.value = all;
    stepsRead.value = true;
  } catch { /* see above */ } finally {
    reading = undefined;
  }
})());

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
  behind = false;
  try {
    const a = new Uint16Array(await (await api('history')).arrayBuffer()), n = a.length / 2, now = Date.now();
    hist.value = Array.from({ length: n }, (_, k) => unpack(now - (n - 1 - k) * 1000, a[2 * k], a[2 * k + 1], dev.value.imax > 8.1 ? 10 : 1));
  } catch {
    behind = true;
  }
}

async function poll() {
  if (!busy && !document.hidden) { // nobody looks: spare the board
    const n = runs;
    try {
      const s = await refresh();
      if (n == runs) accept(s);
      answered(s.ev, behind);
      // Opening the page connects, even if someone had disconnected. After that the board connects by itself while a page asks, but not after Disconnect.
      if (!opened && s.released) tell('SYST:REM');
      opened = true;
      if (behind) loadHistory();
    } catch {
      behind = true;
      unanswered();
      if (!busy) setLink(false, t.link.unreachable, 'unreachable');
    }
  }
  setTimeout(poll, 500);
}

export function connect() {
  poll();
  document.addEventListener('visibilitychange', () => {
    if (!document.hidden) behind = true;
  });
}
