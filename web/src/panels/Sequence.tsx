import { useEffect, useRef } from 'preact/hooks';
import type { Step } from '../api';
import { FIELD, num } from '../format';
import { undo } from '../state/draft';
import { dev, error, steps, tell } from '../state/supply';
import { t } from '../text/en';
import { Act } from '../ui/Act';
import { Field } from '../ui/Field';

/** Edited here, run by the board. */
export function Sequence() {
  const list = useRef<HTMLDivElement>(null), loop = useRef<HTMLInputElement>(null);
  const d = dev.value, now = d.seq[0], locked = d.armed || now >= 0, all = steps.value; // approved steps can't be edited either
  useEffect(() => {
    const box = list.current!, before = box.children[Math.max(0, now - 1)] as HTMLElement | undefined; // rows are higher with touch
    if (now >= 0 && before) box.scrollTop = before.offsetTop - box.offsetTop;
  }, [now]);

  function edit(n: number, what: number, text: string) {
    const x = num(text), max = [dev.value.vmax, FIELD.iset.max, 86400][what];
    if (!(x >= 0)) return;
    const value = Math.min(max, what == 2 ? Math.max(1, Math.round(x)) : x);
    steps.value = all.map((q, m) => (m == n ? (q.map((y, j) => (j == what ? value : y)) as Step) : q));
  }
  const lastOn = (list: Step[]) => list.filter(q => q[0] != 'OFF').at(-1) ?? [5, 1, 10];
  function toggle(n: number) {
    steps.value = all.map((q, m) => (m != n ? q : [q[0] == 'OFF' ? lastOn(all.slice(0, n))[0] : 'OFF', q[1], q[2]]));
  }
  async function add() {
    steps.value = [...all, [...lastOn(all)] as Step];
    await null; // after the new row is there
    list.current!.scrollTop = 1e4;
  }
  async function run() {
    if (locked) return tell(':SEQ:STOP');
    const bad = all.findIndex(q => q[0] != 'OFF' && (q[0] >= d.ovp || q[0] > d.vmax));
    if (bad >= 0) error.value = t.error.step(bad + 1);
    else if (await tell(`:SEQ:LIST ${all.flat().join()};RUN ${loop.current!.checked ? 'LOOP' : 'ONCE'}`)) undo();
  }
  async function stopOnCc(box: HTMLInputElement) {
    if (!await tell(`:SEQ:CCST ${+box.checked}`)) box.checked = !!dev.value.seq[3];
  }
  return <>
    <div id="steps" ref={list}>{all.map((q, n) =>
      <div key={n} class={n == now ? 'step now' : 'step'}>
        {q[0] == 'OFF' && <span class="rest">{t.seq.output}</span>}
        {q.map((x, j) => (q[0] != 'OFF' || j == 2) && <label key={j}><Field id={`q${n}-${j}`} aria-label={t.seq.field(n + 1, j)} disabled={locked} value={x as number} commit={text => edit(n, j, text)} /><span aria-hidden="true">{'VAs'[j]}</span></label>)}
        {n ? <button class="off" aria-label={t.seq.rest(n + 1)} aria-pressed={q[0] == 'OFF'} disabled={locked} onClick={() => toggle(n)}>{t.seq.off}</button> : <span />}
        <button aria-label={t.seq.remove(n + 1)} disabled={locked || all.length < 2 || (!n && all[1][0] == 'OFF')} onClick={() => { steps.value = all.filter((_, m) => m != n); }}>×</button>
      </div>)}
    </div>
    <div class="foot">
      <Act id="run" class="pri" disabled={!locked && !all.length} act={run}>{d.armed ? t.seq.cancel : locked ? t.seq.stop : d.on ? t.seq.runLive : t.seq.run}</Act>
      <button id="add" disabled={locked || all.length >= 10} onClick={add}>{t.seq.add}</button>
      <label class="row"><input type="checkbox" id="loop" ref={loop} disabled={locked} /> {t.seq.repeat}</label>
      <label class="row" title={t.seq.ccHint}><input type="checkbox" id="ccstop" checked={!!d.seq[3]} onChange={e => stopOnCc(e.currentTarget)} /> {t.seq.cc}</label>
    </div>
  </>;
}
