import { useSignal } from '@preact/signals';
import { useEffect } from 'preact/hooks';
import { hms, num } from '../format';
import { free, SECTORS, SLOTS } from '../log';
import { deleteLog, last, loadLogs, logs, markLog, startLog, stopLog } from '../state/logs';
import { dev, link } from '../state/supply';
import { t } from '../text/en';
import { Act } from '../ui/Act';
import { Sure } from '../ui/Sure';
import '../styles/logs.css';

const LONGEST = 28; // bytes
const INTERVALS = [1, 5, 10, 30, 60];
const lasts = (sectors: number, every: number) => t.log.long((sectors * SLOTS * every) / 60);

function room(every: number) {
  const { sectors, next } = free(logs.value, last.value), all = t.log.room(lasts(SECTORS, every));
  return next ? `${all} ${t.log.replaces(sectors ? lasts(sectors, every) : '', t.log.day(next.start))}` : all;
}

function Form() {
  const choice = useSignal('10'), own = useSignal('120'), output = useSignal(true), name = useSignal(''), { end } = dev.value.log;
  const every = choice.value == 'own' ? num(own.value) : +choice.value, good = Number.isInteger(every) && every >= 1 && every <= 3600, fits = new TextEncoder().encode(name.value.trim()).length <= LONGEST;
  return <div id="lognew" popover="auto">
    <label>{t.log.called} <input id="logname" maxLength={LONGEST} autocomplete="off" placeholder={t.log.optional} value={name.value} onInput={e => { name.value = e.currentTarget.value; }} /></label>
    <div class="row"><label for="logevery">{t.log.every}</label>
      <select id="logevery" class="sp" value={choice.value} onChange={e => { choice.value = e.currentTarget.value; }}>
        {INTERVALS.map(s => <option key={s} value={s}>{t.log.each(s)}</option>)}<option value="own">{t.log.own}</option>
      </select>
      {choice.value == 'own' && <label><input id="logown" inputMode="numeric" aria-label={t.log.seconds} value={own.value} onInput={e => { own.value = e.currentTarget.value; }} /> s</label>}
    </div>
    <label><input type="checkbox" id="logoff" checked={output.value} onChange={e => { output.value = e.currentTarget.checked; }} /> {t.log.output}</label>
    <p id="logsay" class="dim">{t.log.ended[end]} {!good ? t.log.wrong : fits ? room(every) : t.log.long28}</p>
    <Act id="logstart" class="pri" disabled={!good || !fits || !link.value.ok} act={() => startLog(every, output.value, name.value.trim())}>{t.log.go}</Act>
  </div>;
}

/** The button that opens the form for a new log. Gone while one is running. */
export function StartLog() {
  const { on } = dev.value.log;
  useEffect(() => { loadLogs().catch(() => {}); }, [on]);
  return on ? null : <><button type="button" id="logopen" disabled={!link.value.ok} popovertarget="lognew">{t.log.start}</button><Form /></>;
}

/** For the log on the chart, but not while it is running. */
export function DeleteLog({ id }: { id: number }) {
  const { on, id: running } = dev.value.log;
  return on && id == running ? null : <Sure id="logdelete" label={t.log.delete} ask={t.log.sure} act={() => deleteLog(id)} />;
}

/** The running log, or why the last one ended by itself: nobody may have been looking. */
export function LogStatus() {
  const { mqtt, log: { on, end, every, rows, room: left } } = dev.value;
  if (!on) return end > 2 ? <p id="logend" class="dim">{t.log.ended[end]}</p> : null;
  return <div id="logs" class="row">
    <p id="logsay" role="status"><b>{t.log.running(t.log.each(every))}</b> <span>{hms(rows * every)}</span> <span class="dim">{t.log.left(t.log.long((left * every) / 60))}</span>
      {mqtt > 0 && <> <span id="mqttsay" class={mqtt > 2 ? 'bad' : 'dim'}>{t.mqtt.status[mqtt]}</span></>}</p>
    <Act id="logmark" act={markLog}>{t.log.mark}</Act>
    <Act id="logstop" act={stopLog}>{t.log.stop}</Act>
  </div>;
}
