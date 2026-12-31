import { useSignal } from '@preact/signals';
import { useEffect, useRef } from 'preact/hooks';
import type { Step } from '../api';
import { FIELD, num } from '../format';
import { undo } from '../state/draft';
import { dev, error, steps, tell } from '../state/supply';
import { t } from '../text/en';
import { Act } from '../ui/Act';
import { Field } from '../ui/Field';

const list = () => `:SEQ:LIST ${steps.value.flat().join()}`;
let saved: Promise<unknown> = Promise.resolve();
/** The board keeps every edit, one after the other. That starts nothing. */
function keep(next: Step[]) {
  steps.value = next;
  return saved = saved.then(() => tell(list()));
}

/** Edited here, run by the board. */
export function Sequence() {
  const rows = useRef<HTMLDivElement>(null), repeat = useSignal(false);
  const d = dev.value, now = d.seq[0], loops = !!d.seq[4], locked = d.armed || now >= 0, all = steps.value; // approved steps can't be edited either
  useEffect(() => { repeat.value = loops; }, [locked, loops]);
  useEffect(() => {
    const box = rows.current!, before = box.children[Math.max(0, now - 1)] as HTMLElement | undefined; // rows are higher with touch
    if (now >= 0 && before) box.scrollTop = before.offsetTop - box.offsetTop;
  }, [now]);

  function edit(n: number, what: number, text: string) {
    const x = num(text), max = [dev.value.vmax, FIELD.iset.max, 86400][what];
    if (!(x >= 0)) return;
    const value = Math.min(max, what == 2 ? Math.max(1, Math.round(x)) : x);
    return keep(all.map((q, m) => (m == n ? (q.map((y, j) => (j == what ? value : y)) as Step) : q)));
  }
  const lastOn = (list: Step[]) => list.filter(q => q[0] != 'OFF').at(-1) ?? [5, 1, 10];
  const toggle = (n: number) => keep(all.map((q, m) => (m != n ? q : [q[0] == 'OFF' ? lastOn(all.slice(0, n))[0] : 'OFF', q[1], q[2]])));
  async function add() {
    keep([...all, [...lastOn(all)] as Step]);
    await null; // after the new row is there
    rows.current!.scrollTop = 1e4;
  }
  async function run() {
    if (locked) return tell(':SEQ:STOP');
    await saved; // the last edit may still be on its way
    const bad = all.findIndex(q => q[0] != 'OFF' && (q[0] >= d.ovp || q[0] > d.vmax));
    if (bad >= 0) error.value = t.error.step(bad + 1);
    else if (await tell(`${list()};RUN ${repeat.value ? 'LOOP' : 'ONCE'}`)) undo();
  }
  async function stopOnCc(box: HTMLInputElement) {
    if (!await tell(`:SEQ:CCST ${+box.checked}`)) box.checked = !!dev.value.seq[3];
  }
  return <>
    <div id="steps" ref={rows}>{all.map((q, n) =>
      <div key={n} class={n == now ? 'step now' : 'step'}>
        <b>{n + 1}</b>
        {q[0] == 'OFF' && <span class="rest">{t.seq.output}</span>}
        {q.map((x, j) => (q[0] != 'OFF' || j == 2) && <label key={j}><Field id={`q${n}-${j}`} aria-label={t.seq.field(n + 1, j)} disabled={locked} value={x as number} commit={text => edit(n, j, text)} /><span aria-hidden="true">{'VAs'[j]}</span></label>)}
        {n ? <button class="off" aria-label={t.seq.rest(n + 1)} aria-pressed={q[0] == 'OFF'} disabled={locked} onClick={() => toggle(n)}>{t.seq.off}</button> : <span />}
        <button aria-label={t.seq.remove(n + 1)} disabled={locked || all.length < 2 || (!n && all[1][0] == 'OFF')} onClick={() => { keep(all.filter((_, m) => m != n)); }}>×</button>
      </div>)}
      {all.length > 0 && <p id="then" class="dim">{repeat.value ? t.seq.again : t.seq.end}</p>}
    </div>
    <div class="foot">
      <Act id="run" class="pri" disabled={!locked && !all.length} act={run}>{d.armed ? t.seq.cancel : locked ? t.seq.stop : d.on ? t.seq.runLive : t.seq.run}</Act>
      <button id="add" disabled={locked || !all.length || all.length >= 10} onClick={add}>{t.seq.add}</button>
      <label class="row"><input type="checkbox" id="loop" checked={repeat.value} disabled={locked} onChange={e => { repeat.value = e.currentTarget.checked; }} /> {t.seq.repeat}</label>
      <label class="row" title={t.seq.ccHint}><input type="checkbox" id="ccstop" checked={!!d.seq[3]} onChange={e => stopOnCc(e.currentTarget)} /> {t.seq.cc}</label>
    </div>
  </>;
}
