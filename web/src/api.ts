/** The board's status, GET /api/state. */
export interface Dev {
  on: number; vset: number; iset: number; ovp: number; ocp: number;
  v: number; i: number; p: number;
  cc: number; protect: number; why: number;
  vin: number; vmax: number; temp: number;
  ah: number; wh: number; ton: number;
  boot: number; buzz: number; light: number;
  /** Auto-off by time, charge and current: on, value, progress 0 to 1. */
  auto: [number, number, number][];
  /** Running step or -1, number of steps, seconds left, whether it stops on CC, what comes at the end: 0 off, 1 repeat, 2 the output stays on, checksum of the steps. */
  seq: [number, number, number, number, number, number];
  /** released: the board is disconnected from the supply. stay: it stays connected while nobody uses it. */
  armed: boolean; released: boolean; stay: boolean; online: boolean; port: boolean;
  /** Name of the setup network while it is open. */
  setup: string;
  /** The password of that network. */
  setupPass: string;
  /** Chosen transmit power in dBm. */
  tx: number;
  /** Full power is used instead, because the Wi-Fi was lost since the start. */
  txFull: boolean;
  /** The supply: its model number, its name, '' if the board doesn't know the model, its highest current limit and the steps of its current in mA. */
  model: number; name: string; imax: number; step: number;
  fw: number; sn: number; chip: string; ver: string; ip: string; rssi: number; uptime: number;
  /** How often the board has erased flash since its start. */
  erases: number;
  /** The running or last log since the board's start: seconds per row, rows so far, rows it can still take, why it ended. waits: seconds per row of a log that starts with the sequence, 0 = none. */
  log: { on: boolean; id: number; every: number; start: number; rows: number; room: number; marks: number; end: number; waits: number };
  /** Whether the running log reaches the MQTT broker: 0 no broker, 1 connecting, 2 connected, 3 not reachable, 4 refused. Without a log: how the try after saving went. */
  mqtt: number;
  /** The supply's Modbus address that the board uses. */
  addr: number;
  /** Rises with every event, see GET /api/events. */
  ev: number;
}
/** GET /api/mqtt. No host: off. The password itself never leaves the board. */
export interface Mqtt { host: string; port: number; user: string; pass: boolean; prefix: string }
/** A ramp goes to its values within its time. */
export type StepKind = 'HOLD' | 'RAMP' | 'OFF';
/** StepKind, volts, amps, seconds. With OFF the output is off for that time, and volts and amps are 0. */
export type Step = [StepKind, number, number, number];
/** Volts, amps and the two cutoffs. */
export type Slot = [number, number, number, number];

const BUSY = 429; // too many requests at once, nothing was done

/** Waits for its turn while the board is busy, but only to read or connect. Another command could come too late: an ON after an OFF. */
async function request(url: string, form?: Record<string, string>) {
  for (let more = form && form.cmd != 'SYST:REM' ? 0 : 10; ; more--) {
    const r = await fetch(url, { signal: AbortSignal.timeout(9000), headers: { 'X-Panel': '1' }, ...(form && { method: 'POST', body: new URLSearchParams(form) }) });
    if (r.status != BUSY || !more) return r;
    await new Promise(again => setTimeout(again, 300));
  }
}

export async function api(path: string, form?: Record<string, string>) {
  const r = await request('/api/' + path, form);
  if (!r.ok) throw new (r.status == 400 || form && r.status == BUSY ? Refused : Error)(await r.text());
  return r;
}

/** The board refused the command and changed nothing. */
export class Refused extends Error {}

/** Runs one SCPI line, the same commands scripts use on port 5025. seen: the board's uptime in ms as last read. Then the board refuses the line if it arrives late. */
export async function scpi(cmd: string, seen?: number) {
  const r = await request('/scpi', { cmd, ...(seen != null && { seen: String(seen) }) }), text = await r.text();
  if (r.ok) return text;
  const reason = text.match(/;([^"]*)"/)?.[1] || text; // -222,"Data out of range;the reason"
  throw r.status == 400 || r.status == BUSY ? new Refused(reason) : Error(reason);
}
