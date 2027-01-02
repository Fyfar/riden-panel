import { useSignal } from '@preact/signals';
import type { ComponentChildren } from 'preact';
import { useLayoutEffect, useRef } from 'preact/hooks';
import { FIELD, fmt, smallest, smallLimit, type Key } from '../format';
import { ask, blocked, commit, draft, sending, stage, staged, top, undo, waiting, want } from '../state/draft';
import { dev, link, seen } from '../state/supply';
import { t } from '../text/en';
import { Act } from '../ui/Act';
import { Tools } from './Tools';
import '../styles/setpoints.css';

/** Repeats while held down. The click when it is let go is not one more step; a click by keyboard has no detail. */
function Hold({ label, act, children }: { label: string; act: () => void; children: ComponentChildren }) {
  const timer = useRef(0), ran = useRef(false), stop = () => { clearTimeout(timer.current); clearInterval(timer.current); };
  useLayoutEffect(() => stop, []);
  return <button type="button" aria-label={label} onClick={e => { if (!ran.current || !e.detail) act(); }} onPointerUp={stop} onPointerLeave={stop} onPointerCancel={stop}
    onPointerDown={() => { stop(); ran.current = false; timer.current = window.setTimeout(() => { ran.current = true; timer.current = window.setInterval(act, 90); }, 450); }}>{children}</button>;
}

function Typed({ name, text, select, done }: { name: string; text: string; select: boolean; done: (text: string | null) => void }) {
  const ref = useRef<HTMLInputElement>(null), over = useRef(false);
  const end = (text: string | null) => { if (!over.current) { over.current = true; done(text); } }; // taking it away also blurs it
  useLayoutEffect(() => {
    const f = ref.current!;
    f.value = text;
    f.focus();
    if (select) f.select();
  }, []);
  return <input ref={ref} inputMode="decimal" aria-label={name} onBlur={e => end(e.currentTarget.value)}
    onKeyDown={e => {
      e.stopPropagation();
      const box = e.currentTarget.parentElement!;
      if (e.key == 'Enter') end(e.currentTarget.value);
      else if (e.key == 'Escape') end(null);
      else return;
      box.focus();
    }} />;
}

const tens = (k: Key) => FIELD[k].max >= 10;

/** The digits, the one the + and − buttons change underlined, leading zeros faint. */
function Digits({ k, place }: { k: Key; place: number }) {
  const { unit, digits } = FIELD[k], text = want(k).toFixed(digits).padStart(digits + (tens(k) ? 3 : 2), '0');
  let p = tens(k) ? 10 : 1, lead = true;
  return <>{[...text].map((c, n) => {
    if (c == '.') {
      lead = false;
      return <span key={n} class="pt">.</span>;
    }
    if (c != '0' || p == 1) lead = false;
    const at = p;
    p = +(p / 10).toFixed(3);
    return <span key={n} data-p={at} class={(Math.abs(at - place) < 1e-9 ? 'sel ' : '') + (lead ? 'lead' : '')}>{c}</span>;
  })}<em>{unit}</em></>;
}

function Setpoint({ k }: { k: Key }) {
  const { unit, digits } = FIELD[k], max = top(k), name = t.set[k];
  const place = useSignal(unit == 'V' ? 1 : 0.1), typing = useSignal<{ text: string; select: boolean } | null>(null);
  const bump = (n: number) => {
    const x = want(k), most = top(k);
    // A value above the maximum stays there on +, and − lowers it by one step only, or a live output would drop by volts.
    if (n < 0) stage({ [k]: x + n * place.value });
    else if (x < most) stage({ [k]: Math.min(most, x + n * place.value) });
  };
  const pick = (n: number) => { place.value = +Math.min(tens(k) ? 10 : 1, Math.max(10 ** -digits, place.value * n)).toFixed(3); };
  const type = (text?: string) => { typing.value = { text: text ?? fmt(k, want(k)), select: text == null }; };
  const keys: Record<string, () => void> = {
    ArrowUp: () => bump(1), ArrowDown: () => bump(-1), ArrowLeft: () => pick(10), ArrowRight: () => pick(0.1),
    Enter: () => { if (waiting.value && !blocked()) commit(); }, Escape: undo,
  };
  return <div data-k={k}>
    <div class="lab"><span>{name}</span><button type="button" onClick={() => type()}>{t.set.type}</button></div>
    <div class={k in draft.value ? 'spin dirty' : 'spin'}>
      <Hold label={t.set.lower(name)} act={() => bump(-1)}>−</Hold>
      <div class="dig" role="spinbutton" tabIndex={0} aria-label={name} aria-valuemin={0} aria-valuemax={max} aria-valuenow={want(k)} aria-valuetext={`${fmt(k, want(k))} ${unit}`}
        onClick={e => { const p = (e.target as HTMLElement).dataset.p; if (p) place.value = +p; }}
        onDblClick={() => { if (!typing.value) type(); }}
        onWheel={e => { if (document.activeElement == e.currentTarget) { e.preventDefault(); bump(e.deltaY < 0 ? 1 : -1); } }}
        onKeyDown={e => {
          if (keys[e.key]) keys[e.key]();
          else if (/^[0-9]$/.test(e.key)) type(e.key);
          else return;
          e.preventDefault();
        }}>
        {typing.value ? <Typed name={name} {...typing.value} done={text => {
          typing.value = null;
          const x = parseFloat((text ?? '').replace(',', '.'));
          const most = top(k);
          if (x >= 0) stage({ [k]: Math.min(most, x) }, x > most ? 'preset' : undefined); // not what was typed, so a live output asks first
        }} /> : <Digits k={k} place={place.value} />}
      </div>
      <Hold label={t.set.raise(name)} act={() => bump(1)}>+</Hold>
    </div>
  </div>;
}

/** Why + goes no further. */
function atTop() {
  const d = dev.value, most = top('vset');
  if (!seen.value || want('vset') < most) return '';
  return want('ovp') <= d.vmax ? t.set.belowCutoff(fmt('vset', most)) : t.set.byInput(fmt('vset', most));
}

/** What to know about the values as they stand, while there is no problem. */
function hint() {
  return seen.value && smallLimit(want('iset')) ? t.set.smallLimit(smallest()) : atTop();
}

/** How a change reaches the supply. It keeps its room while hidden, so nothing below it moves. */
const How = () => <p id="how" class="dim" style={{ visibility: seen.value && !waiting.value ? 'visible' : 'hidden' }}>{ask.value ? t.set.asks : t.set.atOnce}</p>;

function Bar() {
  const d = dev.value, show = waiting.value;
  const problem = !seen.value ? '' : blocked() ? t.set.blocked(d.vin.toFixed(2), d.vmax.toFixed(2))
    : want('ovp') <= want('vset') ? t.set.ovpLow : want('ocp') < want('iset') ? t.set.ocpLow : d.boot ? t.set.boot : '';
  const what = staged.value.length > 2 ? t.set.changes(staged.value.length)
    : staged.value.map(k => `${fmt(k, draft.value[k]!)} ${FIELD[k].unit}`).join(', ');
  return <div id="bar" class={show ? 'dirty' : ''}>
    <p id="warn" role="alert" class={problem ? 'bad' : ''}>{problem}</p>
    <p id="note">{!problem && hint()}</p>
    <Act class="pri" id="apply" hidden={!show} disabled={blocked()} busy={sending.value} act={commit}>{(d.on ? t.set.applyLive : t.set.apply) + what}</Act>
    <button id="undo" hidden={!show} onClick={undo}>{t.set.undo}</button>
  </div>;
}

export function Setpoints() {
  return <section id="set" inert={!link.value.ok} aria-label={t.set.title}>
    <div class="sets two"><Setpoint k="vset" /><Setpoint k="iset" /></div>
    <div class="sets two small"><Setpoint k="ovp" /><Setpoint k="ocp" /></div>
    <How />
    <Tools />
    <Bar />
  </section>;
}
