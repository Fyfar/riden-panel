import { useSignal, type Signal } from '@preact/signals';
import { useEffect } from 'preact/hooks';
import { fmt, smallest, smallLimit } from '../format';
import { undo } from '../state/draft';
import { logRuns, logSequence } from '../state/logs';
import { atEnd, editing, ENDS, imported, kept } from '../state/steps';
import { dev, error, loadSteps, reread, steps, stepsRead, tell } from '../state/supply';
import { fromZero, highest, off, problem, sum, total } from '../steps';
import { t } from '../text/en';
import { Act } from '../ui/Act';
import { Preview } from '../ui/Preview';
import { LogFields, roomFor, useLogForm } from './Logs';

async function run(log: { every: number; text: string; wrong: string } | null) {
  if (!await kept() || !await reread()) return; // the last edit may still be on its way
  if (sum(steps.value) != dev.value.seq[5]) { // an edit was refused, or a script has changed them
    loadSteps();
    error.value = t.error.steps;
    return;
  }
  const bad = steps.value.findIndex(q => problem(q, dev.value));
  if (bad >= 0) error.value = t.error.step(bad + 1);
  else if (log?.wrong) error.value = log.wrong;
  else if (await tell(`:SEQ:RUN ${ENDS[atEnd.value]}`)) {
    undo();
    if (log && !logRuns()) await logSequence(log.every, log.text);
  }
}
async function stopOnCc(box: HTMLInputElement) {
  if (!await tell(`:SEQ:CCST ${+box.checked}`)) box.checked = !!dev.value.seq[3];
}
export const ending = () => t.seq.then[atEnd.value];

/** A log that starts and ends with the sequence. */
function LogIt({ wanted, form, locked }: { wanted: Signal<boolean>; form: ReturnType<typeof useLogForm>; locked: boolean }) {
  if (logRuns() && !locked) return <span id="logbusy" class="dim">{t.seq.logRuns}</span>;
  const each = form.wrong ? '' : t.log.each(form.every);
  return <span class="row"><label class="row"><input type="checkbox" id="logit" checked={wanted.value} disabled={locked} onChange={e => { wanted.value = e.currentTarget.checked; }} /> {t.seq.log}</label>
    {wanted.value && <button type="button" id="logitopen" disabled={locked} aria-label={t.seq.logAt(each)} popovertarget="logitform">{t.seq.logEach(each)}</button>}
    <div id="logitform" class="logform" popover="auto"><LogFields id="logit" form={form} /><p class="dim">{roomFor(form)}</p></div>
  </span>;
}

/** Runs what the editor has made. */
export function Sequence() {
  const d = dev.value, now = d.seq[0], end = d.seq[4], locked = d.armed || now >= 0, all = steps.value, waits = !!imported.value;
  const wanted = useSignal(false), form = useLogForm();
  useEffect(() => { atEnd.value = !locked && end == 2 ? 0 : end; }, [locked, end]); // a live output that nobody watches is chosen anew each time
  return <>
    {all.length > 0 && <>
      <p id="then">{now >= 0 ? t.seq.now(now + 1, all.length) : t.seq.sum(all.length, t.seq.time(total(all)), +fmt('vset', highest(all)))} <span class="dim">{waits ? t.seq.waits : ending()}</span></p>
      <Preview all={all} of={1} now={now} label={t.seq.volts} />
    </>}
    {stepsRead.value && !all.length && <p id="then">{waits ? t.seq.waits : t.seq.none}</p>}
    <div class="foot">
      <Act id="run" class="pri" disabled={!locked && (!all.length || waits)} act={() => (locked ? tell(':SEQ:STOP') : run(wanted.value ? form : null))}>{d.armed ? t.seq.cancel : locked ? t.seq.stop : d.on ? (fromZero(all, 0) ? t.seq.runZero : t.seq.runLive) : t.seq.run}</Act>
      <button id="edit" type="button" disabled={now >= 0 || !stepsRead.value} aria-expanded={editing.value} onClick={() => { editing.value = true; }}>{t.seq.edit}</button>
      <label class="row">{t.seq.atEnd} <select id="atend" value={atEnd.value} disabled={locked} onChange={e => { atEnd.value = +e.currentTarget.value; }}>{t.seq.ends.map((x, n) => <option key={n} value={n}>{x}</option>)}</select></label>
      <label class="row" title={t.seq.ccHint}><input type="checkbox" id="ccstop" checked={!!d.seq[3]} onChange={e => stopOnCc(e.currentTarget)} /> {t.seq.cc}</label>
      <LogIt wanted={wanted} form={form} locked={locked} />
    </div>
    {!!d.seq[3] && all.some(q => !off(q) && smallLimit(q[2])) && <p id="ccsmall" class="dim">{t.seq.ccSmall(smallest())}</p>}
  </>;
}
