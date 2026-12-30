import { useSignal } from '@preact/signals';
import { useMemo, useRef } from 'preact/hooks';
import { clock, hms } from '../format';
import { columns, csv, figures, labels, marks, stamp, type Kind, type Mark, type Row } from '../rows';
import { hist } from '../state/supply';
import { t } from '../text/en';
import { Plot } from '../ui/Plot';
import { useSize } from '../ui/useSize';
import { useTouchZoom } from '../ui/touchZoom';
import '../styles/trend.css';

// One strip per quantity, never two scales on one plot.
const STRIPS = [{ unit: 'V', colour: '--v', digits: 2, of: 'v' }, { unit: 'A', colour: '--a', digits: 3, of: 'i' }, { unit: 'W', colour: '--w', digits: 2, of: 'p' }] as const;
const SHORTEST = 5000;

function save(rows: Row[], from: number, to: number) {
  const a = document.createElement('a');
  a.href = URL.createObjectURL(new Blob([csv(rows, from, to)], { type: 'text/csv' }));
  a.download = `riden ${stamp(to).replaceAll(':', '-')}.csv`;
  a.click();
  setTimeout(() => URL.revokeObjectURL(a.href), 60000);
}

const Marks = ({ all, from, to }: { all: Mark[]; from: number; to: number }) => {
  const { ref, size } = useSize<HTMLDivElement>(), { W } = size.value;
  const shown = labels(all.filter(m => m.t >= from && m.t <= to), at => ((at - from) / (to - from)) * W, kind => t.trend.marks[kind], text => text.length * 8 + 8, W);
  const say = (kind: Kind) => (kind == 'power' ? t.trend.guess : t.trend.marks[kind]);
  return <div id="marks" ref={ref}>{shown.map(l => <span key={l.all[0].t + l.all[0].kind} style={{ left: `${l.x}px` }}
    title={l.all.map(m => `${clock(m.t)} ${say(m.kind)}`).join('\n')}>{l.text}</span>)}</div>;
};

export function Trend() {
  const win = useSignal(300), view = useSignal<[number, number] | null>(null), hover = useSignal<number | null>(null), strips = useRef<HTMLDivElement>(null);
  const rows = hist.value, end = rows.at(-1)?.t ?? Date.now(), [from, to] = view.value ?? [end - win.value * 1000, end];
  const data = useMemo(() => columns(rows), [rows]), all = useMemo(() => marks(rows), [rows]), f = figures(rows, from, to);
  const at = hover.value, time = at == null ? undefined : data[0][at];

  function show(a: number, b: number) { // only where there are readings
    const first = rows[0]?.t ?? a, span = Math.min(Math.max(b - a, SHORTEST), Math.max(end - first, SHORTEST));
    const start = Math.max(first, Math.min(a, end - span));
    view.value = [start, start + span];
  }
  const touch = useTouchZoom(() => strips.current!.querySelector('.plot')!.getBoundingClientRect(), from, to, !!view.value, show);

  return <section id="trend" class="scr">
    <div class="row"><h2 title={t.trend.hint}>{t.trend.title}</h2>
      <div class="seg sp" id="win">{[60, 300, 1800].map(s => <button key={s} data-s={s} aria-pressed={!view.value && win.value == s}
        onClick={() => { win.value = s; if (view.value) view.value = [to - s * 1000, to]; }}>{t.trend.minutes(s / 60)}</button>)}</div>
      <button id="pause" onClick={() => { view.value = view.value ? null : [from, to]; }}>{view.value ? t.trend.resume : t.trend.pause}</button>
      <button id="csv" title={t.trend.saveHint} disabled={!f.time} onClick={() => save(rows, from, to)}>{t.trend.save}</button>
    </div>
    <div id="strips" ref={strips} {...touch}>
      <Marks all={all} from={from} to={to} />
      {STRIPS.map(({ unit, colour, digits, of }, j) => {
        const [lo, average, hi] = f[of], value = time == null ? f.time ? average : null : data[j + 1][at!];
        return <div key={unit} class="strip">
          <div><span>{t.trend.names[j]}{time == null && t.trend.average}</span>
            <b id={`c${j}`} style={{ color: `var(${colour})` }}>{value == null ? '–' : `${value.toFixed(digits)} ${unit}`}</b>
            <span class="dim" id={`m${j}`}>{time != null ? clock(time) : f.time > 0 && `${lo.toFixed(digits)}–${hi.toFixed(digits)}`}</span>
          </div>
          <Plot id={`g${j}`} label={t.trend.over(t.trend.names[j])} unit={unit} colour={colour} times={data[0]} values={data[j + 1]} from={from} to={to} marks={all}
            strip={j ? undefined : rows} axis={j == 2} onHover={k => { hover.value = k; }} onZoom={show} />
        </div>;
      })}
    </div>
    <dl id="fig" aria-labelledby="part">
      <div><dt>{t.trend.part}</dt><dd id="part">{view.value ? `${clock(from)} – ${clock(to)}` : t.trend.last(win.value / 60)}</dd></div>
      <div><dt>{t.trend.charge}</dt><dd id="fah">{f.ah.toFixed(4)} Ah</dd></div>
      <div><dt>{t.trend.energy}</dt><dd id="fwh">{f.wh.toFixed(3)} Wh</dd></div>
      <div><dt>{t.trend.time}</dt><dd id="ftime">{hms(f.time / 1000)}</dd></div>
      {f.missing > 0 && <div><dt>{t.trend.missing}</dt><dd id="fmiss">{hms(f.missing / 1000)}</dd></div>}
    </dl>
  </section>;
}
