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

/** Name and interval of a log that is about to start. */
export function useLogForm() {
  const choice = useSignal('10'), own = useSignal('120'), name = useSignal('');
  const every = choice.value == 'own' ? num(own.value) : +choice.value, text = name.value.trim();
  const wrong = !Number.isInteger(every) || every < 1 || every > 3600 ? t.log.wrong : new TextEncoder().encode(text).length > LONGEST ? t.log.long28 : '';
  return { choice, own, name, every, text, wrong };
}

/** id: what the ids of the fields begin with. */
export function LogFields({ id, form: { choice, own, name } }: { id: string; form: ReturnType<typeof useLogForm> }) {
  return <>
    <label>{t.log.called} <input id={`${id}name`} class="name" maxLength={LONGEST} autocomplete="off" placeholder={t.log.optional} value={name.value} onInput={e => { name.value = e.currentTarget.value; }} /></label>
    <div class="row"><label for={`${id}every`}>{t.log.every}</label>
      <select id={`${id}every`} class="sp" value={choice.value} onChange={e => { choice.value = e.currentTarget.value; }}>
        {INTERVALS.map(s => <option key={s} value={s}>{t.log.each(s)}</option>)}<option value="own">{t.log.own}</option>
      </select>
      {choice.value == 'own' && <label><input id={`${id}own`} class="own" inputMode="numeric" aria-label={t.log.seconds} value={own.value} onInput={e => { own.value = e.currentTarget.value; }} /> s</label>}
    </div>
  </>;
}

/** Whether there is room for a log. */
export const roomFor = (form: ReturnType<typeof useLogForm>) => form.wrong || room(form.every);

function Form() {
  const form = useLogForm(), output = useSignal(true), { end } = dev.value.log;
  return <div id="lognew" class="logform" popover="auto">
    <LogFields id="log" form={form} />
    <label><input type="checkbox" id="logoff" checked={output.value} onChange={e => { output.value = e.currentTarget.checked; }} /> {t.log.output}</label>
    <p id="logsay" class="dim">{t.log.ended[end]} {roomFor(form)}</p>
    <Act id="logstart" class="pri" disabled={!!form.wrong || !link.value.ok} act={() => startLog(form.every, output.value, form.text)}>{t.log.go}</Act>
  </div>;
}

/** The button that opens the form for a new log. Gone while one is running. */
export function StartLog() {
  const { on, id } = dev.value.log;
  useEffect(() => {
    const load = () => { loadLogs().catch(() => {}); };
    load();
    if (!on) return;
    const later = setTimeout(load, 1500); // the first sector of a new log is there by then
    return () => clearTimeout(later);
  }, [on, id]);
  return on ? null : <><button type="button" id="logopen" disabled={!link.value.ok} popovertarget="lognew">{t.log.start}</button><Form /></>;
}

/** For the log on the chart, but not while it is running. */
export function DeleteLog({ id }: { id: number }) {
  const { on, id: running } = dev.value.log;
  return on && id == running ? null : <Sure id="logdelete" label={t.log.delete} ask={t.log.sure} act={() => deleteLog(id)} />;
}

/** The running log, or why the last one ended by itself: nobody may have been looking. */
export function LogStatus() {
  const { mqtt, log: { on, end, every, rows, room: left, waits } } = dev.value;
  if (!on && waits) return <p id="logwaits" class="dim" role="status">{t.log.waits(t.log.each(waits))}</p>;
  if (!on) return end > 2 && end < 6 ? <p id="logend" class="dim">{t.log.ended[end]}</p> : null;
  return <div id="logs" class="row">
    <p id="logsay" role="status"><b>{t.log.running(t.log.each(every))}</b> <span>{hms(rows * every)}</span> <span class="dim">{t.log.left(t.log.long((left * every) / 60))}</span>
      {mqtt > 0 && <> <span id="mqttsay" class={mqtt > 2 ? 'bad' : 'dim'}>{t.mqtt.status[mqtt]}</span></>}</p>
    <Act id="logmark" act={markLog}>{t.log.mark}</Act>
    <Act id="logstop" act={stopLog}>{t.log.stop}</Act>
  </div>;
}
