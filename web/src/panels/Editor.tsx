import { useEffect, useRef } from 'preact/hooks';
import type { StepKind, Step } from '../api';
import { num } from '../format';
import { accept, imported, editing, keep, pick, refused } from '../state/steps';
import { dev, link, steps, stepsRead } from '../state/supply';
import { canShift, fromZero, insert, LIMITS, MOST, off, problem, remove, set, setKind, shift, total, valid } from '../steps';
import { write } from '../stepsfile';
import { t } from '../text/en';
import { Act } from '../ui/Act';
import { download } from '../ui/download';
import { Field } from '../ui/Field';
import { Preview } from '../ui/Preview';
import { ending } from './Sequence';
import '../styles/editor.css';

/** An edit goes to the board at once, but not while a file waits to be accepted. */
const change = (next: Step[]) => { if (imported.value) imported.value = next; else keep(next); };
const focus = (id: string) => setTimeout(() => { // after the row is there
  const el = document.getElementById(id) as HTMLButtonElement | null;
  (el?.disabled ? el.closest('.step')!.querySelector('input') : el)?.focus();
});

function Row({ all, n, locked }: { all: Step[]; n: number; locked: boolean }) {
  const q = all[n], rest = off(q), why = problem(q, dev.value);
  function edit(what: number, text: string) {
    const x = num(text), { min, digits } = LIMITS[what], max = what ? LIMITS[what].max : dev.value.vmax;
    if (x >= 0) change(set(all, n, what + 1, +Math.min(max, Math.max(min, x)).toFixed(digits)));
  }
  const mover = (by: number, id: string) => <button type="button" id={`${id}${n}`} aria-label={t.seq.shift(n + 1, by)} disabled={locked || !canShift(all, n, by)}
    onClick={() => { change(shift(all, n, by)); focus(`${id}${n + by}`); }}>{by < 0 ? '↑' : '↓'}</button>;
  return <li class={why ? 'step wrong' : 'step'}>
    <b>{n + 1}</b>
    <select aria-label={t.seq.type(n + 1)} disabled={locked} value={q[0]} onChange={e => change(setKind(all, n, e.currentTarget.value as StepKind))}>
      {(['HOLD', 'RAMP', 'OFF'] as const).map(k => <option key={k} value={k} disabled={k == 'OFF' && !n}>{t.seq.kinds[k]}</option>)}
    </select>
    {rest && <span class="rest dim">{t.seq.output}</span>}
    {([0, 1, 2] as const).map(j => (!rest || j == 2) && <label key={j}><Field id={`q${n}-${j}`} aria-label={t.seq.field(n + 1, j)} disabled={locked} value={q[j + 1] as number} commit={text => edit(j, text)} /><span aria-hidden="true">{'VAs'[j]}</span></label>)}
    <span class="do">
      <button type="button" aria-label={t.seq.copyOf(n + 1)} disabled={locked || all.length >= MOST} onClick={() => { change(insert(all, n)); focus(`q${n + 1}-${rest ? 2 : 0}`); }}>{t.seq.copy}</button>
      {mover(-1, 'up')}{mover(1, 'down')}
      <button type="button" aria-label={t.seq.remove(n + 1)} disabled={locked || !valid(remove(all, n))} onClick={() => change(remove(all, n))}>×</button>
    </span>
    {why && <p class="why">{t.seq.cannot[why](why == 'cutoff' ? dev.value.ovp : dev.value.vmax)}</p>}
  </li>;
}

/** Steps from a file wait here for a yes, or what is wrong with them. */
function File({ locked }: { locked: boolean }) {
  const bad = refused.value, from = imported.value;
  return <>
    {bad && <div id="badfile" role="alert"><p>{'wrong' in bad ? t.seq.wrong[bad.wrong] : t.seq.mistakes}</p>
      {'mistakes' in bad && <ul>{bad.mistakes.slice(0, 5).map((m, k) => <li key={k}>{t.seq.mistake(m)}</li>)}{bad.mistakes.length > 5 && <li>{t.seq.more(bad.mistakes.length - 5)}</li>}</ul>}</div>}
    {from && <div id="fromfile" role="status"><p>{t.seq.fromFile(from.length, steps.value.length)}</p>
      <Act id="accept" class="pri" disabled={locked} act={accept}>{t.seq.accept}</Act>
      <button type="button" id="discard" onClick={() => { imported.value = null; }}>{t.seq.discard}</button></div>}
  </>;
}

function Head({ all, locked }: { all: Step[]; locked: boolean }) {
  const file = useRef<HTMLInputElement>(null);
  async function chosen(box: HTMLInputElement) {
    const one = box.files![0];
    if (one) await pick(one);
    box.value = ''; // so the same file can be picked again
  }
  function done() {
    editing.value = false;
    refused.value = null;
    focus('edit');
  }
  return <div class="row"><h2>{t.seq.title}</h2>
    <button type="button" id="import" class="sp" disabled={locked} onClick={() => file.current!.click()}>{t.seq.import}</button>
    <input type="file" id="file" ref={file} accept=".csv,text/csv" hidden onChange={e => chosen(e.currentTarget)} />
    <button type="button" id="export" disabled={!all.length} onClick={() => download('riden sequence.csv', write(all))}>{t.seq.export}</button>
    <button type="button" id="done" class="pri" onClick={done}>{t.seq.done}</button>
  </div>;
}

/** Edits the steps in place of the chart, so the output button stays where it is. */
export function Editor() {
  const box = useRef<HTMLElement>(null), open = editing.value, all = imported.value ?? steps.value;
  useEffect(() => {
    if (!open) return;
    box.current!.focus({ preventScroll: true });
    if (matchMedia('(max-width:699px)').matches) box.current!.scrollIntoView();
  }, [open]);
  if (!open) return null;
  const { armed } = dev.value, locked = armed || !link.value.ok, full = all.length >= MOST;
  return <section id="editor" class="scr" ref={box} tabIndex={-1} aria-label={t.seq.title}>
    <Head all={all} locked={locked} />
    <File locked={locked} />
    {locked && <p id="locked" class="dim">{armed ? t.seq.locked : t.seq.away}</p>}
    {all.length > 0 && <div class="previews">
      <span>{t.seq.volts}</span><Preview all={all} of={1} label={t.seq.volts} />
      <span>{t.seq.amps}</span><Preview all={all} of={2} label={t.seq.amps} />
    </div>}
    <ol id="steps">{all.map((_, n) => <Row key={n} all={all} n={n} locked={locked} />)}</ol>
    <div class="row">
      <button type="button" id="add" disabled={locked || !stepsRead.value || full} onClick={() => {
        change([...all, [...(all.filter(q => !off(q)).at(-1) ?? ['HOLD', 5, 1, 10])] as Step]);
        focus(`q${all.length}-0`);
      }}>{t.seq.add}</button>
      <span class="dim">{all.length > 0 ? `${t.seq.time(total(all))}. ${ending()}` : stepsRead.value && t.seq.none} {full && t.seq.full(MOST)}</span>
    </div>
    {all.some(q => q[0] == 'RAMP') && <p id="ramps" class="dim">{t.seq.ramps}{!!dev.value.auto[2][0] && all.some((_, n) => fromZero(all, n)) && ` ${t.seq.low}`}</p>}
  </section>;
}
