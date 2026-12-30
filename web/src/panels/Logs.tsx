import { useSignal } from '@preact/signals';
import { useEffect } from 'preact/hooks';
import { hms, num } from '../format';
import { free, SECTORS, SLOTS } from '../log';
import { loadLogs, logs, markLog, startLog, stopLog } from '../state/logs';
import { dev } from '../state/supply';
import { t } from '../text/en';
import { Act } from '../ui/Act';
import '../styles/logs.css';

const INTERVALS = [1, 5, 10, 30, 60];
const lasts = (sectors: number, every: number) => t.log.long((sectors * SLOTS * every) / 60);

function room(every: number) {
  const { sectors, next } = free(logs.value), all = t.log.room(lasts(SECTORS, every));
  return next ? `${all} ${t.log.replaces(sectors ? lasts(sectors, every) : '', t.log.day(next.start))}` : all;
}

function Running() {
  const { every, rows, room: left, marks } = dev.value.log;
  return <>
    <p id="logsay" role="status"><b>{t.log.running(t.log.each(every))}</b> <span>{hms(rows * every)}</span> <span class="dim">{t.log.left(t.log.long((left * every) / 60))}</span></p>
    <Act id="logmark" act={markLog}>{t.log.mark(marks + 1)}</Act>
    <Act id="logstop" act={stopLog}>{t.log.stop}</Act>
  </>;
}

function Idle() {
  const choice = useSignal('10'), own = useSignal('120'), output = useSignal(true), { end } = dev.value.log;
  const every = choice.value == 'own' ? num(own.value) : +choice.value, good = Number.isInteger(every) && every >= 1 && every <= 3600;
  return <>
    <label>{t.log.every} <select id="logevery" value={choice.value} onChange={e => { choice.value = e.currentTarget.value; }}>
      {INTERVALS.map(s => <option key={s} value={s}>{t.log.each(s)}</option>)}<option value="own">{t.log.own}</option>
    </select></label>
    {choice.value == 'own' && <label><input id="logown" inputMode="numeric" aria-label={t.log.seconds} value={own.value} onInput={e => { own.value = e.currentTarget.value; }} /> s</label>}
    <label><input type="checkbox" id="logoff" checked={output.value} onChange={e => { output.value = e.currentTarget.checked; }} /> {t.log.output}</label>
    <Act id="logstart" class="pri" disabled={!good} act={() => startLog(every, output.value)}>{t.log.start}</Act>
    <p id="logsay" class="dim">{t.log.ended[end]} {good ? room(every) : t.log.wrong}</p>
  </>;
}

/** Starts and stops logging on the board. */
export function Logs() {
  const { on } = dev.value.log;
  useEffect(() => { loadLogs().catch(() => {}); }, [on]);
  return <div id="logs" class="row">{on ? <Running /> : <Idle />}</div>;
}
