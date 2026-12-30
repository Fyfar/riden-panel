import { useSignal } from '@preact/signals';
import { nice } from '../format';
import { hist, type Point } from '../state/supply';
import { t } from '../text/en';
import { useSize } from '../ui/useSize';
import '../styles/trend.css';

// One strip per quantity, never two scales on one plot.
const STRIPS = [{ unit: 'V', colour: '--v', digits: 2 }, { unit: 'A', colour: '--a', digits: 3 }, { unit: 'W', colour: '--w', digits: 2 }];

export function Trend() {
  const { ref, size } = useSize<SVGSVGElement>(), win = useSignal(300), frozen = useSignal(0), hover = useSignal<number | null>(null), copy = useSignal(t.trend.copy);
  const { W, H } = size.value, all = hist.value, end = frozen.value || Date.now(), span = win.value * 1000, from = end - span;
  const pts = all.filter(p => p[0] >= from && p[0] <= end), X = (time: number) => ((time - from) / span) * W;
  const target = from + (hover.value ?? 0) * span;
  const at = hover.value == null || !pts.length ? null : pts.reduce((a, b) => (Math.abs(b[0] - target) < Math.abs(a[0] - target) ? b : a));

  function line(j: number, Y: (y: number) => number) {
    const every = Math.max(1, Math.floor(pts.length / W));
    let d = '', before = 0;
    for (let m = 0; m < pts.length; m += every) { // a gap in the readings is a gap in the line
      d += `${pts[m][0] - before < every * 1000 + 3000 ? 'L' : 'M'}${X(pts[m][0]).toFixed(1)} ${Y(pts[m][j + 1]).toFixed(1)}`;
      before = pts[m][0];
    }
    return d;
  }
  async function csv() {
    const row = (p: Point) => [new Date(p[0]).toISOString(), p[1].toFixed(2), p[2].toFixed(3), p[3].toFixed(2)].join();
    try {
      await navigator.clipboard.writeText(['time,volts,amps,watts', ...hist.value.map(row)].join('\n'));
      copy.value = t.trend.copied;
    } catch {
      copy.value = t.trend.blocked;
    }
    setTimeout(() => { copy.value = t.trend.copy; }, 1500);
  }
  function strip({ unit, colour, digits }: (typeof STRIPS)[number], j: number) {
    const ys = pts.map(p => p[j + 1]), lo = Math.min(...ys), hi = Math.max(0, ...ys), name = t.trend.names[j];
    const top = nice(Math.max(hi * 1.3, 0.1)), Y = (y: number) => H - ((H - 6) * y) / top;
    return <div key={j} class="strip">
      <div><span>{name}</span>
        <b id={`c${j}`} style={{ color: `var(${colour})` }}>{pts.length > 0 && `${(at ? at[j + 1] : ys.reduce((a, b) => a + b, 0) / ys.length).toFixed(digits)} ${unit}`}</b>
        <span class="dim" id={`m${j}`}>{at ? t.trend.ago((end - at[0]) / 1000) : pts.length > 0 && t.trend.average(lo.toFixed(digits - 1), hi.toFixed(digits - 1))}</span>
      </div>
      <div class="plot"><svg id={`g${j}`} ref={j ? undefined : ref} role="img" aria-label={t.trend.over(name)}>
        {W > 0 && pts.length > 0 && <>
          <path d={`M0 ${Y(top)}H${W}M0 ${Y(top / 2)}H${W}`} stroke="var(--sline)" />
          <path d={line(j, Y)} fill="none" stroke={`var(${colour})`} stroke-width="2" stroke-linejoin="round" />
          <text x="5" y={Y(top) + 14} fill="var(--sdim)" stroke="var(--sbg)" stroke-width="4" paint-order="stroke">{`${+top.toFixed(2)} ${unit}`}</text>
          {at && <><path d={`M${X(at[0])} 0V${H}`} stroke="var(--sink)" /><circle cx={X(at[0])} cy={Y(at[j + 1])} r="4" fill={`var(${colour})`} /></>}
        </>}
      </svg></div>
    </div>;
  }
  return <section id="trend" class="scr">
    <div class="row"><h2>{t.trend.title}</h2>
      <div class="seg sp" id="win">{[60, 300, 1800].map(s => <button key={s} data-s={s} aria-pressed={win.value == s} onClick={() => { win.value = s; }}>{t.trend.minutes(s / 60)}</button>)}</div>
      <button id="pause" onClick={() => { frozen.value = frozen.value ? 0 : Date.now(); }}>{frozen.value ? t.trend.resume : t.trend.pause}</button>
      <button id="csv" onClick={csv}>{copy.value}</button>
    </div>
    <div id="strips" onPointerLeave={() => { hover.value = null; }}
      onPointerMove={e => { const r = ref.current!.getBoundingClientRect(), x = (e.clientX - r.left) / r.width; hover.value = x >= 0 && x <= 1 ? x : null; }}>{STRIPS.map(strip)}</div>
    <div id="axis"><span id="t0">{t.trend.since(win.value / 60)}</span><span id="t1">{frozen.value ? t.trend.paused(new Date(frozen.value).toLocaleTimeString()) : t.trend.now}</span></div>
  </section>;
}
