import type { Counts, Entry } from '../events';
import { LIMITS } from '../steps';
import type { Mistake } from '../stepsfile';
// Every text on the page. Another language is another file with the same shape.
const QUANTITIES = ['volts', 'amps', 'seconds'];

const by = (e: Entry) => ['', `the panel at ${e.ip}`, `a SCPI client at ${e.ip}`][e.who] ?? '';
/** What switched the output off or ended a sequence, by the board's reason number. */
const CAUSES = ['', 'auto-off, the time is up', 'auto-off, the charge was reached', 'auto-off, the current dropped', 'the sequence finished', 'safety, the panel had restarted',
  'safety, contact with the supply was lost', 'safety, the supply did not take a change', 'an update', 'the sequence was stopped by the current limit (CC)'];
const cause = (e: Entry) => CAUSES[e.value] ?? '';
const reading = (e: Entry) => `${e.a.toFixed(2)} V, ${e.b.toFixed(3)} A`;
/** By the chip's number. */
const RESETS = ['power on', 'hardware watchdog', 'crash', 'software watchdog', 'restarted on purpose', 'woken from sleep', 'reset line', 'the voltage dropped'];
const COMM = ['no answer', 'answer incomplete', 'answer damaged', 'wrong answer'];
const SCPI_CODES: Record<number, string> = { [-104]: 'wrong kind of value', [-108]: 'too many values', [-109]: 'a value is missing', [-113]: 'unknown command', [-131]: 'wrong unit', [-138]: 'no unit allowed',
  [-221]: 'not possible now', [-222]: 'out of range', [-224]: 'value not allowed', [-240]: 'the supply did not take it', [-241]: 'the supply is not answering', [-363]: 'line too long' };
const command = (e: Entry) => `${e.text}, from ${by(e)}: ${SCPI_CODES[e.value] ?? 'not understood'} (${e.value})`;
const span = (s: number) => (s < 120 ? `${s} s` : `${Math.round(s / 60)} min`);
const EVENTS: Record<Entry['kind'], (e: Entry) => string> = {
  start: e => `Board started: ${RESETS[e.value] ?? `reason ${e.value}`}${e.value == 2 && e.ip != '0.0.0.0' ? `, exception ${Math.round(e.a * 100)} at 0x${e.ip.split('.').reverse().map(x => (+x).toString(16).padStart(2, '0')).join('')}` : ''}`,
  on: e => `Output on by ${by(e) || 'the supply itself'}, set to ${reading(e)}`,
  off: e => `Output off by ${cause(e) || by(e) || 'the supply itself'}. ${reading(e)}`,
  trip: e => `${['', 'Over-voltage protection tripped', 'Over-current protection tripped'][e.value & 255] || `Protection tripped, code ${e.value & 255}`}. ${reading(e)}, ${e.value >> 8} °C`,
  set: e => `Set to ${reading(e)} by ${by(e)}`,
  cutoffs: e => `Cutoffs set to ${reading(e)} by ${by(e)}`,
  begin: e => `Sequence started, ${e.value} step${e.value == 1 ? '' : 's'}`,
  end: e => `Sequence ended${cause(e) || by(e) ? ` by ${cause(e) || by(e)}` : ''}`,
  refused: e => `Wrong command ${command(e)}`,
  failed: e => `Command not carried out: ${command(e)}`,
  comm: e => `Three requests to the supply failed in a row: ${COMM[e.value] ?? e.value}`,
  silent: () => 'Supply not answering', back: () => 'Supply answers again',
  connected: e => `Connected to the supply${by(e) && ` by ${by(e)}`}`,
  disconnected: e => `Disconnected from the supply ${by(e) ? `by ${by(e)}` : 'because nobody used it'}`,
  wifiLost: () => 'Wi-Fi lost', wifi: () => 'Wi-Fi joined',
  joined: e => `SCPI client at ${e.ip} connected`, left: e => `SCPI client at ${e.ip} left`, turnedAway: e => `SCPI client at ${e.ip} turned away, two are connected already`,
  browser: e => `Browser request to the SCPI port blocked, from ${e.ip}`,
  gap: e => `${e.count} earlier event${e.count == 1 ? ' is' : 's are'} missing`, boardLost: () => 'Panel unreachable from this page', board: () => 'Panel reachable again', unknown: () => 'Unknown event',
};

export const t = {
  link: {
    connecting: 'Connecting', connected: 'Keypad locked', silent: (address: number) => `Supply not answering at address ${address}. Its menu shows the right one, Settings changes it here`, unreachable: 'Panel unreachable',
    unsupported: (model: number) => `This supply is not supported: model number ${model}`,
    released: "Disconnected. The supply's own buttons work after about 5 seconds",
  },
  error: {
    refused: (why: string) => `Not changed: ${why}.`,
    unsure: (why: string) => `${why}. Check the values shown before relying on them.`,
    close: 'Close',
    rule: 'Auto-off needs a number above zero.',
    step: (n: number) => `Not started: step ${n} is above the over-voltage cutoff or what the supply can deliver.`,
    unapplied: 'Not switched on: apply or undo the change first.',
    steps: 'Not started: the board has other steps than this page showed. Check them, then run again.',
  },
  header: { untested: 'Not tested with this model yet. Check the first values with a multimeter, without a load', input: 'Input', temperature: 'Temperature', off: 'Switch output off', connect: 'Connect', disconnect: 'Disconnect', settings: 'Settings' },
  read: {
    title: 'Readings', on: 'On for', charge: 'Charge', energy: 'Energy',
    setTo: (x: string) => `set to ${x}`, limit: (x: string) => `limit ${x}`, upTo: (x: string) => `up to ${x}`,
  },
  mode: { off: 'Off', cc: 'CC', cv: 'CV', tripped: 'Tripped', paused: 'Paused' },
  say: {
    paused: 'The panel is not connected to the supply, so readings and auto-off are paused.',
    ovp: (x: string) => `Voltage went over the ${x} V cutoff`,
    ocp: (x: string) => `Current went over the ${x} A cutoff`,
    trip: (code: number) => `Protection tripped, code ${code}`,
    tripped: (what: string) => `${what}, so the output is off. Check the load, then turn it on again.`,
    /** By the board's reason number. */
    why: ['', 'Auto-off: the time is up. ', 'Auto-off: the charge was reached. ', 'Auto-off: the current dropped. ', 'Sequence finished. ',
      'Switched off for safety: the panel restarted while the output was on. ', 'Switched off for safety: the panel lost contact with the supply. ',
      'Switched off for safety: the supply did not take a change. ', 'Switched off for the update. ',
      'Sequence stopped: the supply limited the current (CC). '],
    off: 'Output is off.',
    rest: 'Output is off for this step. The sequence goes on by itself and may switch it back on.',
    cc: (x: string) => `Holding current at ${x} A. The load wants more, so the voltage has dropped.`,
    ccSmall: (most: string) => `The supply reports CC. At a limit of ${most} or less this may be false.`,
    low: (set: string, v: string) => `The input is too low for ${set} V, so the output stays at ${v} V.`,
    cv: (x: string, room: string) => `Holding voltage at ${x} V. The load can take ${room} A more before the limit.`,
  },
  output: {
    title: 'Output', waiting: 'Waiting for the supply', unknown: 'Output state not known', on: 'Output is on', turnOn: 'Turn output on',
    lost: {
      silent: ['Supply not answering', 'Press to turn the output off as soon as it answers'],
      unsupported: ['Supply not supported', 'The panel can only switch its output off. Press to do that'],
      unreachable: ['Panel unreachable', 'The output may still be on. Press to try to turn it off'],
    },
    values: (v: string, i: string) => `${v} V, limited to ${i} A`,
    sequence: (n: number, v?: number, i?: number, ramp?: boolean) => `Runs ${n} step${n > 1 ? 's' : ''}, first ${ramp ? '0 to ' : ''}${v} V, ${i} A`,
    step: (n: number, all: number, left: number) => `Step ${n} of ${all}, ${left} s left. Press to turn off`,
    resting: 'Off for this step',
    rest: (n: number, all: number, left: number) => `Step ${n} of ${all}, ${left} s left. Press to stop the sequence`,
    auto: (rules: string) => `Auto-off: ${rules}`,
    rules: { after: (min: number) => `after ${min} min`, left: (min: number) => `${min} min left`, at: (ah: number) => `at ${ah} Ah`, below: (a: number) => `below ${a} A` },
    press: 'Press to turn off',
    turning: { on: 'Turning on…', off: 'Turning off…' }, asked: 'Waiting for the supply',
    slow: { on: 'No answer yet. Press to turn off', off: 'No answer yet. Press to try again' },
  },
  set: {
    title: 'Settings to apply', vset: 'Voltage', iset: 'Current limit', ovp: 'Over-voltage cutoff', ocp: 'Over-current cutoff',
    type: 'Type value', lower: (name: string) => `Lower ${name}`, raise: (name: string) => `Raise ${name}`,
    apply: 'Apply: ', applyLive: 'Apply to live output: ', changes: (n: number) => `${n} changes`, undo: 'Undo',
    blocked: (vin: string, max: string) => `With ${vin} V in, the voltage can be set to ${max} V at most.`,
    byInput: (max: string) => `The voltage can be set to ${max} V at most with this input voltage.`,
    smallLimit: (most: string) => `At a limit of ${most} or less, CC may show although nothing limits the current.`,
    belowCutoff: (max: string) => `The voltage can be set to ${max} V at most, to stay below the over-voltage cutoff.`,
    ovpLow: 'The over-voltage cutoff is not above the voltage, so the output would switch off at once.',
    ocpLow: 'The over-current cutoff is below the limit, so the output switches off instead of limiting current.',
    boot: 'The supply is set to switch its output on at power-up. Clear that in Settings.',
    asks: 'Changes to a live output wait for Apply.', atOnce: 'Changes apply at once. Pick a digit to choose what + and − change.',
  },
  tabs: { pre: 'Presets', auto: 'Auto-off', seq: 'Sequence' },
  presets: {
    save: 'Save current settings', cancel: 'Cancel', pick: 'Pick a memory to overwrite', failed: 'Presets could not be read. Reload to try again.',
    values: (v: number, i: number) => `${v} V, ${i} A`,
  },
  auto: {
    rules: [['After', 'min'], ['After charge of', 'Ah'], ['Current below, for 10 s', 'A']], progress: 'Progress',
    hint: 'Whichever comes first. Works with the page closed, but not if you turn the output on at the supply while disconnected.',
  },
  seq: {
    run: 'Run at next turn-on', runLive: 'Run on live output', runZero: 'Run live from 0 V', none: 'There are no steps.', stop: 'Stop', cancel: 'Cancel', edit: 'Edit', add: 'Add step', cc: 'Stop at current limit',
    ccHint: 'Ends the sequence and turns the output off when the supply limits the current',
    ccSmall: (most: string) => `A step has a limit of ${most} or less, where a false CC can end the sequence.`,
    atEnd: 'At the end', ends: ['Turn off', 'Repeat', 'Keep output on'],
    then: ['Then the output turns off.', 'Then it starts again at step 1.',
      "Then the output stays on. Without auto-off, only the supply's own cutoffs protect it once the page is closed."],
    log: 'Log it', logEach: (each: string) => `${each}…`, logAt: (each: string) => `Name and interval of the log, ${each}`,
    logRuns: 'A log is running already.', notLogged: 'The sequence is set, but it will not be logged.',
    now: (n: number, all: number) => `Step ${n} of ${all}.`,
    sum: (n: number, time: string, volts: number) => `${n == 1 ? '1 step' : `${n} steps`}, ${time}, up to ${volts} V.`,
    time: (s: number) => [[Math.floor(s / 3600), 'h'], [Math.floor(s / 60) % 60, 'min'], [+(s % 60).toFixed(3), 's']].filter(x => x[0]).map(x => x.join(' ')).join(' '),
    waits: 'A file waits in the editor. Accept or discard it before you run.',
    title: 'Edit sequence', import: 'Import', export: 'Export', done: 'Done', volts: 'Voltage', amps: 'Current limit',
    kinds: { HOLD: 'Hold', RAMP: 'Ramp', OFF: 'Off' }, output: 'Output off', copy: 'Copy', full: (n: number) => `${n} steps is the most.`,
    type: (n: number) => `Step ${n} type`, field: (n: number, what: number) => `Step ${n} ${QUANTITIES[what]}`,
    copyOf: (n: number) => `Copy step ${n} below it`, remove: (n: number) => `Remove step ${n}`, shift: (n: number, by: number) => `Move step ${n} ${by < 0 ? 'up' : 'down'}`,
    cannot: { cutoff: (x: number) => `Not below the over-voltage cutoff of ${x} V, so the sequence can't run.`, supply: (x: number) => `The supply can deliver ${x} V at most now.` },
    ramps: 'A ramp goes to its values in small changes, about one a second. As step 1 and after Off it starts from 0 V.',
    low: 'Auto-off by low current can end it while the voltage is still low.',
    locked: 'The sequence waits for the next turn-on. Press Cancel to change its steps.', away: 'Connect to the supply to change the steps.',
    fromFile: (n: number, old: number) => `${n == 1 ? '1 step' : `${n} steps`} from the file. The board still has its ${old}.`, accept: 'Accept', discard: 'Discard',
    wrong: { file: 'This is not a sequence file. Its first line has to be type,volts,amps,seconds.', empty: 'The file has no steps.', many: 'The file has too many steps. 30 is the most.' },
    mistakes: 'Nothing was imported:', more: (n: number) => `and ${n} more`,
    mistake: (m: Mistake) => `Line ${m.line}: ${m.kind == 'type' ? `"${m.text.slice(0, 20)}" is not hold, ramp or off`
      : m.kind == 'first' ? "the first step can't be off" : m.kind == 'range' ? `${QUANTITIES[m.what]} must be ${LIMITS[m.what].min} to ${LIMITS[m.what].max}`
      : `${QUANTITIES[m.what]} must have at most ${LIMITS[m.what].digits} digits after the point`}`,
  },
  map: { title: 'Operating point', hint: 'Drag the corner to set', label: 'Voltage and current map with the operating point and limits', cutoff: 'cutoff' },
  log: {
    every: 'Log every', own: 'Other…', seconds: 'Seconds per row, 1 to 3600', output: 'Stop when the output turns off', start: 'Start log', go: 'Start', called: 'Name', optional: 'optional', stop: 'Stop log',
    each: (s: number) => (s % 60 ? `${s} s` : `${s / 60} min`), mark: 'Add mark',
    delete: 'Delete log', sure: 'Delete for good?', deleteAll: 'Delete all logs', sureAll: (n: number) => (n == 1 ? 'Delete 1 log for good?' : `Delete ${n} logs for good?`),
    long: (min: number) => (min < 60 ? `${Math.floor(min)} min` : min < 2880 ? `${Math.floor(min / 60)} h ${Math.floor(min % 60)} min` : `${Math.floor(min / 1440)} days`),
    room: (time: string) => `Works with the page closed. Room for ${time}.`,
    replaces: (after: string, day: string) => `${after ? `After ${after} it` : 'It'} replaces the log from ${day}.`,
    wrong: 'The interval must be 1 to 3600 whole seconds.', long28: 'The name is too long.',
    running: (each: string) => `Logging every ${each}`, left: (time: string) => `room for ${time} more`,
    /** By the board's reason number. */
    ended: ['', '', 'The last log ended when the output turned off.', 'The last log ended because its space was full.', 'The last log ended for the update.', 'The last log ended because the flash could not be written.', 'The last log ended with its sequence.'],
    waits: (each: string) => `A log starts with the sequence, every ${each}.`,
    live: 'Live', name: (name: string, day: string, each: string) => (name ? `${name}, ${day}` : `${day}, every ${each}`), show: 'What the chart shows', loading: (percent: number) => `Loading ${percent} %`, cancel: 'Cancel',
    day: (t: number) => new Date(t).toLocaleString([], { day: 'numeric', month: 'short', hour: '2-digit', minute: '2-digit' }),
    gone: 'This log is not there any more.', failed: (why: string) => `The log could not be loaded: ${why}.`,
    empty: 'Nothing is saved in this log.', cut: 'The board restarted or lost power during this log. Up to a minute at its end can be missing.', late: 'The beginning was replaced by a newer log.',
  },
  trend: {
    title: 'Chart', names: ['Voltage', 'Current', 'Power'], minutes: (n: number) => `${n} min`, pause: 'Pause', resume: 'Resume', all: 'Show all',
    save: 'Save CSV', saveHint: 'Saves every reading with its time, whatever part is shown', over: (name: string) => `${name} over time`,
    figures: ['avg', 'min', 'max'], cursors: 'Cursors', cursor: (letter: string) => `Cursor ${letter}`,
    cursorsHint: 'Shows time, charge and energy between two points. On live readings, this pauses the chart.',
    charge: 'Charge', energy: 'Energy', time: 'Time', missing: 'No readings for',
    drag: 'Drag across the chart to zoom in.', pinch: 'Pinch the chart to zoom in.',
    marks: { on: 'On', off: 'Off', cc: 'CC', cv: 'CV', ovp: 'Over-voltage', ocp: 'Over-current', trip: 'Tripped', keypad: 'Disconnected', silent: 'No readings',
      back: 'Readings back', set: 'Set', step: 'Step', mark: 'Mark', dropped: 'More' },
    dropped: (n: number) => `${n} more events came too fast to record`, set: (v: string, i: string) => `Set to ${v} V, ${i} A`,
  },
  footer: {
    wifi: 'Wi-Fi', own: 'own network', address: 'Address', updates: 'Updates', up: 'Board up', fw: 'Supply firmware', serial: 'Serial', panel: 'Panel',
    rate: (x: string) => `${x} per second`,
    uptime: (min: number) => (min < 1440 ? `${Math.floor(min / 60)} h ${min % 60} min` : `${Math.floor(min / 1440)} d ${Math.floor(min / 60) % 24} h`),
  },
  mqtt: {
    title: 'Send logs to an MQTT broker', host: 'Broker', hostHint: 'IP or name, empty = off', port: 'Port', user: 'User', pass: 'Password', saved: 'saved', prefix: 'Topic', save: 'Save',
    hint: (prefix: string) => `While a log runs, its rows go to ${prefix}/log and its events to ${prefix}/event. Readings and password are sent unencrypted.`,
    failed: 'The MQTT settings could not be read. Close and open Settings to try again.',
    /** By the board's number. */
    tried: ['', 'Trying the broker…', 'It works: the broker accepted the login.', 'Saved, but the broker does not answer. Check address and port.', 'Saved, but the broker refused the login. Check user and password.'],
    status: ['', 'MQTT: connecting', 'MQTT: sending', 'MQTT: broker not reachable', 'MQTT: the broker refused the login'],
  },
  wifi: {
    open: 'Set up another Wi-Fi', choose: 'Choose a Wi-Fi network', hint: 'The panel stays on this network until it has joined the new one.',
    join: (name: string, pass: string) => `Join the Wi-Fi "${name}" with your phone, password "${pass}", and follow the page that opens. It closes after 10 minutes.`,
    pass: "Password of the panel's own Wi-Fi", save: 'Save',
    passHint: "The panel opens its own Wi-Fi when it can't reach yours. The first password is public, so choose your own and write it down. 8 characters or more.",
    tx: 'Wi-Fi transmit power', txLevels: [['20', 'Full, 20 dBm'], ['17', 'High, 17 dBm'], ['14', 'Medium, 14 dBm'], ['11', 'Low, 11 dBm'], ['8', 'Lowest, 8 dBm']],
    txHint: 'Less power means less range. If the panel loses your Wi-Fi for 3 minutes, it tries full power.',
    txFull: 'Your Wi-Fi was lost, so full power is in use until the panel restarts or you choose a power here.',
  },
  update: {
    check: 'Check for updates', checking: 'Asking GitHub for the newest version.', latest: (v: string) => `Version ${v} is the newest.`,
    offline: 'Could not reach GitHub. This device needs internet access for it.',
    choose: 'Update from a file…', install: (v: string) => `Install ${v}`, hint: (v: string) => `Version ${v} is installed.`, where: 'All versions',
    offFirst: 'Turn the output off first.', connectFirst: 'Connect to the supply first.', wrong: 'This file is not Riden Panel firmware for this board.',
    sending: "Sending the file. The output stays off until the panel has restarted. Don't switch the supply off.", restarting: "Checking and restarting, about 20 seconds. Don't switch the supply off now, or the panel may not start again.",
    failed: (why: string) => `Not updated: ${why}.`, gone: 'the panel did not come back within a minute. Reload this page to check',
  },
  events: {
    title: 'Events', save: 'Save as file', none: 'No events yet.',
    hint: 'What happened lately and who did it. Kept until the board restarts, or while this page is open. Includes addresses in your network and SCPI commands.',
    say: (e: Entry) => EVENTS[e.kind](e),
    times: (n: number, lasted: number, gap: boolean) => (n > 1 && !gap ? ` (${n} times in ${span(lasted)})` : ''),
    requests: ([all, ...bad]: Counts) => `${all} requests to the supply since the board started. Failed: ${bad.map((n, k) => `${COMM[k]} ${n}`).join(', ')}.`,
  },
  settings: {
    title: 'Settings', away: 'There is no connection to the supply, so its own settings are locked.', theme: 'Theme', themes: { auto: 'Same as this device', graphite: 'Dark', screen: 'Black', paper: 'Light' },
    wifi: 'Wi-Fi', updates: 'Updates', advanced: 'Advanced', about: 'About',
    beep: 'Beep on key press', boot: 'The supply switches its output on at power-up', ask: 'Ask before every change to a live output',
    askHint: 'When off, only presets and dragging the operating point ask. Changes always apply at once while the output is off.',
    stay: 'Stay connected when the page is closed',
    stayHint: "When off, the supply's own buttons work again half a minute after the page was closed. A log, sequence or auto-off still finishes first.",
    port: 'Allow SCPI control over the network',
    portHint: (ip: string) => `For scripts and lab software: ${ip}, port 5025. Anyone on your network can then switch the output on.`,
    address: 'Modbus address', addressSave: 'Save', addressHint: "The number in the supply's own menu, usually 1. It is saved only if the supply answers there.",
    light: 'Screen brightness', done: 'Done',
  },
};
