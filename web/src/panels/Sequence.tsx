import { useEffect } from 'preact/hooks';
import { fmt } from '../format';
import { undo } from '../state/draft';
import { editing, imported, kept, list, repeat } from '../state/steps';
import { dev, error, steps, tell } from '../state/supply';
import { highest, problem, total } from '../steps';
import { t } from '../text/en';
import { Act } from '../ui/Act';
import { Preview } from '../ui/Preview';

async function run() {
  await kept(); // the last edit may still be on its way
  const bad = steps.value.findIndex(q => problem(q, dev.value));
  if (bad >= 0) error.value = t.error.step(bad + 1);
  else if (await tell(`${list()};RUN ${repeat.value ? 'LOOP' : 'ONCE'}`)) undo();
}
async function stopOnCc(box: HTMLInputElement) {
  if (!await tell(`:SEQ:CCST ${+box.checked}`)) box.checked = !!dev.value.seq[3];
}
export const ending = () => (repeat.value ? t.seq.again : t.seq.end);

/** Runs what the editor has made. */
export function Sequence() {
  const d = dev.value, now = d.seq[0], loops = !!d.seq[4], locked = d.armed || now >= 0, all = steps.value, waits = !!imported.value;
  useEffect(() => { repeat.value = loops; }, [locked, loops]);
  return <>
    {all.length > 0 && <>
      <p id="then">{now >= 0 ? t.seq.now(now + 1, all.length) : t.seq.sum(all.length, t.seq.time(total(all)), +fmt('vset', highest(all)))} <span class="dim">{waits ? t.seq.waits : ending()}</span></p>
      <Preview all={all} of={0} now={now} label={t.seq.volts} />
    </>}
    <div class="foot">
      <Act id="run" class="pri" disabled={!locked && (!all.length || waits)} act={() => (locked ? tell(':SEQ:STOP') : run())}>{d.armed ? t.seq.cancel : locked ? t.seq.stop : d.on ? t.seq.runLive : t.seq.run}</Act>
      <button id="edit" type="button" disabled={now >= 0 || !all.length} aria-expanded={editing.value} onClick={() => { editing.value = true; }}>{t.seq.edit}</button>
      <label class="row"><input type="checkbox" id="loop" checked={repeat.value} disabled={locked} onChange={e => { repeat.value = e.currentTarget.checked; }} /> {t.seq.repeat}</label>
      <label class="row" title={t.seq.ccHint}><input type="checkbox" id="ccstop" checked={!!d.seq[3]} onChange={e => stopOnCc(e.currentTarget)} /> {t.seq.cc}</label>
    </div>
  </>;
}
