// Every text on the page. Another language is another file with the same shape.
export const t = {
  link: {
    connecting: 'Connecting', connected: 'Connected', silent: 'Supply not answering', unreachable: 'Panel unreachable',
    released: 'Keypad unlocked on the supply. Readings and control are paused',
  },
  error: {
    refused: (why: string) => `Not changed: ${why}.`,
    unsure: (why: string) => `${why}. Check the values shown before relying on them.`,
    rule: 'Auto-off needs a number above zero.',
    step: (n: number) => `Not started: step ${n} is above the over-voltage cutoff or what the supply can deliver.`,
  },
  header: { input: 'Input', temperature: 'Temperature', off: 'Switch output off', lock: 'Lock keypad', unlock: 'Unlock keypad', settings: 'Settings' },
  read: {
    title: 'Readings', on: 'On for', charge: 'Charge', energy: 'Energy',
    setTo: (x: string) => `set to ${x}`, limit: (x: string) => `limit ${x}`, upTo: (x: string) => `up to ${x}`,
  },
  mode: { off: 'Off', cc: 'CC', cv: 'CV', tripped: 'Tripped', paused: 'Paused' },
  say: {
    paused: 'Someone may be changing the supply by hand. The last known values are not shown.',
    ovp: (x: string) => `Voltage went over the ${x} V cutoff`,
    ocp: (x: string) => `Current went over the ${x} A cutoff`,
    trip: (code: number) => `Protection tripped, code ${code}`,
    tripped: (what: string) => `${what}, so the output is off. Check the load, then turn it on again.`,
    /** By the board's reason number. */
    why: ['', 'Auto-off: the time is up. ', 'Auto-off: the charge was reached. ', 'Auto-off: the current dropped. ', 'Sequence finished. ',
      'Switched off for safety: the panel restarted while the output was on. ', 'Switched off for safety: the panel lost contact with the supply. ',
      'Switched off for safety: the supply did not take a change. ', 'Switched off for the update. '],
    off: 'Output is off.',
    cc: (x: string) => `Holding current at ${x} A. The load wants more, so the voltage has dropped.`,
    low: (set: string, v: string) => `The input is too low for ${set} V, so the output stays at ${v} V.`,
    cv: (x: string, room: string) => `Holding voltage at ${x} V. The load can take ${room} A more before the limit.`,
  },
  output: {
    title: 'Output', waiting: 'Waiting for the supply', unknown: 'Output state not known', on: 'Output is on', turnOn: 'Turn output on',
    values: (v: string, i: string) => `${v} V, limited to ${i} A`,
    sequence: (n: number, v?: number, i?: number) => `and run the sequence: ${n} step${n > 1 ? 's' : ''}, starting at ${v} V, ${i} A`,
    step: (n: number, all: number, left: number) => `Step ${n} of ${all}, ${left} s left. Press to turn off`,
    auto: (min: number) => `Auto-off in ${min} min. Press to turn off now`, press: 'Press to turn off',
  },
  set: {
    title: 'Settings to apply', vset: 'Voltage', iset: 'Current limit', ovp: 'Over-voltage cutoff', ocp: 'Over-current cutoff',
    type: 'Type value', lower: (name: string) => `Lower ${name}`, raise: (name: string) => `Raise ${name}`,
    apply: 'Apply: ', applyLive: 'Apply to live output: ', changes: (n: number) => `${n} changes`, undo: 'Undo',
    blocked: (vin: string, max: string) => `With ${vin} V in, the voltage can be set to ${max} V at most.`,
    ovpLow: 'The over-voltage cutoff is not above the voltage, so the output would switch off at once.',
    ocpLow: 'The over-current cutoff is below the limit, so the output switches off instead of limiting current.',
    boot: 'The supply is set to switch its output on at power-up. Clear that in Settings.',
    asks: 'Changes to a live output wait for Apply.', atOnce: 'Changes apply at once.',
  },
  tabs: { pre: 'Presets', auto: 'Auto-off', seq: 'Sequence' },
  presets: {
    save: 'Save current settings', cancel: 'Cancel', pick: 'Pick a memory to overwrite', failed: 'Presets could not be read. Reload to try again.',
    values: (v: number, i: number) => `${v} V, ${i} A`,
  },
  auto: {
    rules: [['After', 'min'], ['After charge of', 'Ah'], ['Current below, for 10 s', 'A']], progress: 'Progress',
    hint: 'Whichever comes first. Works with the page closed.',
  },
  seq: {
    run: 'Run at next turn-on', runLive: 'Run on live output', stop: 'Stop', cancel: 'Cancel', add: 'Add step', repeat: 'Repeat',
    field: (n: number, what: number) => `Step ${n} ${['volts', 'amps', 'seconds'][what]}`, remove: (n: number) => `Remove step ${n}`,
  },
  map: { title: 'Operating point', hint: 'Drag the corner to set', label: 'Voltage and current map with the operating point and limits', cutoff: 'cutoff' },
  trend: {
    title: 'Trend', names: ['Voltage', 'Current', 'Power'], minutes: (n: number) => `${n} min`, pause: 'Pause', resume: 'Resume',
    copy: 'Copy CSV', copied: 'Copied', blocked: 'Copy blocked', over: (name: string) => `${name} over time`,
    average: (lo: string, hi: string) => `avg (${lo}–${hi})`, since: (min: number) => `${min} min ago`, now: 'Now', paused: (time: string) => `Paused ${time}`,
    ago: (s: number) => (s < 1 ? 'now' : s < 100 ? `${Math.round(s)} s ago` : `${Math.round(s / 60)} min ago`),
  },
  footer: {
    wifi: 'Wi-Fi', address: 'Address', updates: 'Updates', up: 'Board up', fw: 'Supply firmware', serial: 'Serial', panel: 'Panel',
    rate: (x: string) => `${x} per second`,
    uptime: (min: number) => (min < 1440 ? `${Math.floor(min / 60)} h ${min % 60} min` : `${Math.floor(min / 1440)} d ${Math.floor(min / 60) % 24} h`),
  },
  settings: {
    title: 'Settings', theme: 'Theme', themes: { auto: 'Same as this device', graphite: 'Graphite', screen: 'RK screen', paper: 'Paper' },
    beep: 'Beep on key press', boot: 'The supply switches its output on at power-up', ask: 'Ask before every change to a live output',
    askHint: 'When off, only presets ask. Changes always apply at once while the output is off.',
    port: 'Allow SCPI control over the network',
    portHint: (ip: string) => `For scripts and lab software: ${ip}, port 5025. Anyone on your network can then switch the output on.`,
    light: 'Screen brightness', done: 'Done',
  },
};
