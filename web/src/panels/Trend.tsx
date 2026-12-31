import { useSignal } from '@preact/signals';
import { useEffect, useLayoutEffect, useMemo, useRef } from 'preact/hooks';
import { clock, fmt, hms } from '../format';
import { columns, csv, figures, inside, labels, marks, places, stamp, tone, type Figures, type Mark, type Pair, type Row } from '../rows';
import { follow, loading, logs, open, opened } from '../state/logs';
import { dev, hist } from '../state/supply';
import { t } from '../text/en';
import { DeleteLog, LogStatus, StartLog } from './Logs';
import { Cursors } from '../ui/Cursors';
import { Plot } from '../ui/Plot';
import { useSize } from '../ui/useSize';
import { useTouchZoom } from '../ui/touchZoom';
import '../styles/trend.css';

// One strip per quantity, never two scales on one plot.
const STRIPS = [{ unit: 'V', colour: '--v', digits: 2, of: 'v' }, { unit: 'A', colour: '--a', digits: 3, of: 'i' }, { unit: 'W', colour: '--w', digits: 2, of: 'p' }] as const;
const SHORTEST = 5000;

function save(rows: Row[], every: number, all: Mark[]) {
  const a = document.createElement('a');
  a.href = URL.createObjectURL(new Blob([csv(rows, every, all)], { type: 'text/csv' }));
  a.download = `riden ${stamp(rows.at(-1)!.t).replaceAll(':', '-')}.csv`;
  a.click();
  setTimeout(() => URL.revokeObjectURL(a.href), 60000);
}

const name = (m: Mark) => t.trend.marks[m.kind] + (m.kind == 'mark' || m.kind == 'step' ? ` ${m.n}` : '');
function say(m: Mark) {
  if (m.kind == 'dropped') return t.trend.dropped(m.n!);
  if (m.kind == 'set') return t.trend.set(fmt('vset', m.set![0]), fmt('iset', m.set![1]));
  return m.kind == 'off' && t.say.why[m.n ?? 0] || name(m);
}
const few = (lines: string[]) => (lines.length > 20 ? [...lines.slice(0, 10), '…', ...lines.slice(-10)] : lines);
const Marks = ({ all, from, to, at }: { all: Mark[]; from: number; to: number; at: (t: number) => string }) => {
  const { ref, size } = useSize<HTMLDivElement>(), { W } = size.value;
  const shown = labels(all.filter(m => m.t >= from && m.t <= to), x => ((x - from) / (to - from)) * W, name, text => text.length * 8 + 8, W);
  const box = useRef<HTMLDivElement>(null);
  function open(e: MouseEvent, text: string) {
    const b = box.current!, r = (e.currentTarget as HTMLElement).getBoundingClientRect();
    if (b.matches(':popover-open')) return b.hidePopover();
    b.textContent = text; // now, because its width decides the place
    b.showPopover();
    b.style.left = `${Math.max(8, Math.min(r.left, document.documentElement.clientWidth - b.offsetWidth - 8)) + scrollX}px`;
    b.style.top = `${r.bottom + 4 + scrollY}px`;
  }
  return <><div id="marks" ref={ref}>{shown.map(l => {
    const text = few(l.all.map(m => `${at(m.t)} ${say(m)}`)).join('\n');
    return <button type="button" key={l.all[0].t + l.all[0].kind} class={l.all.some(m => tone(m.kind) == 'bad') ? 'bad' : l.all.some(m => tone(m.kind)) ? 'cc' : undefined}
      style={{ left: `${l.x}px` }} title={text} onClick={e => open(e, text)}>{l.text}</button>;
  })}</div><div id="markbox" ref={box} popover="auto" /></>;
};

/** Chooses between the live readings and the logs. */
function Source({ choose }: { choose: (id: number) => void }) {
  const busy = loading.value;
  return <>
    <select id="show" aria-label={t.log.show} value={busy?.id ?? opened.value?.log.id ?? 0} onChange={e => choose(+e.currentTarget.value)}>
      <option value={0}>{t.log.live}</option>
      {logs.value.map(l => <option key={l.id} value={l.id}>{t.log.name(l.name, t.log.day(l.start), t.log.each(l.every / 1000))}</option>)}
    </select>
    {busy && <><span role="status">{t.log.loading(Math.round(busy.done * 100))}</span><button id="logcancel" onClick={() => choose(0)}>{t.log.cancel}</button></>}
  </>;
}

/** What is wrong with the log on the chart. */
function note() {
  const o = opened.value;
  if (!o) return '';
  if (!o.content.rows.length) return t.log.empty;
  const { on, id } = dev.value.log;
  return [o.log.parts[0].nth > 0 && t.log.late, !o.content.end && !(on && id == o.log.id) && t.log.cut].filter(Boolean).join(' ');
}

/** The rows on the chart, their marks and the milliseconds per row. kept: the live readings when the chart was paused, so none expire. */
function useSource(kept: Row[] | null) {
  const o = opened.value, live = kept ?? hist.value, rows = o ? o.content.rows : live, every = o ? o.log.every : 1000;
  const all = useMemo(() => o ? o.content.marks : marks(live), [o, o ? null : live]), data = useMemo(() => columns(rows, every), [rows]), stops = useMemo(() => places(rows, every), [rows]);
  return { rows, every, all, data, stops };
}

/** The reading under the pointer, otherwise the newest one shown. */
function pointed(times: number[], at: number | null, to: number) {
  if (at != null) return at;
  let last = times.length - 1;
  while (times[last] > to) last--;
  return last;
}

const Strip = ({ j, figure, value }: { j: number; figure: number[]; value?: number | null }) => {
  const { unit, colour, digits } = STRIPS[j], [lo, average, hi] = figure;
  return <div><span>{t.trend.names[j]}</span>
    <b id={`c${j}`} style={{ color: `var(${colour})` }}>{value == null ? '–' : `${value.toFixed(digits)} ${unit}`}</b>
    <dl id={`m${j}`}>{[average, lo, hi].map((x, n) => <div key={n}><dt>{t.trend.figures[n]}</dt><dd>{hi >= lo ? x.toFixed(digits) : '–'}</dd></div>)}</dl>
  </div>;
};

/** What went through between the cursors. Its layout must not depend on the values, or the chart is resized under the pointer. */
function Between({ at: [a, b], f, when }: { at: Pair; f: Figures; when: (t: number) => string }) {
  return <dl id="fig">
    <div><dt>A</dt><dd id="fa">{when(a)}</dd></div>
    <div><dt>B</dt><dd id="fb">{when(b)}</dd></div>
    <div><dt>{t.trend.time}</dt><dd id="ftime">{hms(Math.round((b - a) / 1000))}</dd></div>
    <div><dt>{t.trend.charge}</dt><dd id="fah">{f.ah.toFixed(4)} Ah</dd></div>
    <div><dt>{t.trend.energy}</dt><dd id="fwh">{f.wh.toFixed(3)} Wh</dd></div>
    <div><dt>{t.trend.missing}</dt><dd id="fmiss">{hms(Math.round(f.missing / 1000))}</dd></div>
  </dl>;
}

/** The visible part and the cursors, both null = all of a log, or live readings that keep coming. */
function useParts() {
  const view = useSignal<Pair | null>(null), cursors = useSignal<Pair | null>(null), kept = useSignal<Row[] | null>(null);
  const log = opened.value?.log, source = useSource(kept.value), { rows, stops } = source;
  /** Every change of the visible part goes through here. */
  function look(part: Pair | null) {
    view.value = part;
    kept.value = part && !log ? rows : null;
    if (!part && !log) cursors.value = null;
  }
  useLayoutEffect(() => {
    look(null);
    cursors.value = null;
  }, [log?.id]);
  /** Live readings stop for the cursors: they would run away from them. */
  const toggle = (from: number, to: number) => {
    if (!log && !view.value) look([from, to]);
    cursors.value = cursors.value ? null : inside(stops, from, to).map(k => stops[k]) as Pair;
  };
  return { ...source, log, view, cursors, look, toggle };
}

export function Trend() {
  const win = useSignal(300), hover = useSignal<number | null>(null), strips = useRef<HTMLDivElement>(null);
  const { rows, every, all, data, stops, log, view, cursors, look, toggle } = useParts(), end = rows.at(-1)?.t ?? Date.now();
  const [from, to] = view.value ?? [log ? (rows[0]?.t ?? end) - every : end - win.value * 1000, end];
  const [a, b] = cursors.value ?? [from, to], f = useMemo(() => figures(rows, a, b, every), [rows, a, b]), when = log ? (x: number) => stamp(x).slice(5) : clock;
  const at = hover.value, time = at == null ? undefined : data.times[at];
  const last = pointed(data.times, at, to);
  useEffect(() => {
    const timer = setInterval(follow, 5000);
    return () => clearInterval(timer);
  }, []);

  function show(a: number, b: number) { // only where there are readings
    const first = rows[0]?.t ?? a, span = Math.min(Math.max(b - a, SHORTEST, every * 5), Math.max(end - first, SHORTEST));
    const start = Math.max(first, Math.min(a, end - span));
    look([start, start + span]);
  }
  const touch = useTouchZoom(() => strips.current!.querySelector('.plot')!.getBoundingClientRect(), from, to, !!view.value, show);

  return <section id="trend" class="scr">
    <div class="row"><h2>{t.trend.title}</h2>
      <Source choose={id => { hover.value = null; open(id); }} />
      <StartLog />
      <div class="seg sp" id="win" hidden={!!log}>{[60, 300, 1800].map(s => <button key={s} data-s={s} aria-pressed={!view.value && win.value == s}
        onClick={() => { win.value = s; if (view.value) look([to - s * 1000, to]); }}>{t.trend.minutes(s / 60)}</button>)}</div>
      <button id="pause" class={log && 'sp'} disabled={!!log && !view.value} onClick={() => look(view.value ? null : [from, to])}>{log ? t.trend.all : view.value ? t.trend.resume : t.trend.pause}</button>
      <button id="cur" title={t.trend.cursorsHint} aria-pressed={!!cursors.value} disabled={!rows.length} onClick={() => toggle(from, to)}>{t.trend.cursors}</button>
      <button id="csv" title={t.trend.saveHint} disabled={!rows.length} onClick={() => save(rows, every, all)}>{t.trend.save}</button>
      {log && <DeleteLog id={log.id} />}
    </div>
    <LogStatus />
    {note() && <p id="lognote" class="dim">{note()}</p>}
    <div id="strips" ref={strips} {...touch}>
      <span id="at">{time != null && when(time)}</span>
      <Marks all={all} from={from} to={to} at={when} />
      {STRIPS.map(({ unit, colour, of }, j) => {
        const line = data.lines[j];
        return <div key={unit} class="strip">
          <Strip j={j} figure={f[of]} value={line[1][last]} />
          <Plot id={`g${j}`} label={t.trend.over(t.trend.names[j])} unit={unit} colour={colour} times={data.times} line={line} from={from} to={to} marks={all}
            strip={j ? undefined : rows} axis={j == 2} onHover={k => { hover.value = k; }} onZoom={show} />
        </div>;
      })}
      {cursors.value && <Cursors places={stops} at={cursors.value} from={from} to={to} name={t.trend.cursor} say={when} set={x => { cursors.value = x; }} />}
    </div>
    <p id="zoomhint" class="dim"><span>{t.trend.drag}</span><span>{t.trend.pinch}</span></p>
    {cursors.value && <Between at={cursors.value} f={f} when={when} />}
  </section>;
}
