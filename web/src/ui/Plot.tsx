import { useEffect, useRef } from 'preact/hooks';
import uPlot from 'uplot';
import 'uplot/dist/uPlot.min.css';
import { nice } from '../format';
import { mode, tone, type Mark, type Row } from '../rows';
import { useSize } from './useSize';

interface PlotProps {
  id: string; label: string; unit: string; colour: string;
  times: number[];
  /** Lowest, average and highest. */
  line: (number | null)[][];
  from: number; to: number; marks: Mark[];
  /** Draws the strip that shows CC and CV. */
  strip?: Row[];
  /** Shows the times below. */
  axis?: boolean;
  onHover: (k: number | null) => void;
  onZoom: (from: number, to: number) => void;
}

const AXIS = 24, FONT = '14px Barlow,sans-serif';
const css = (name: string) => getComputedStyle(document.documentElement).getPropertyValue(name);

function grid(u: uPlot, unit: string) {
  const { ctx, bbox: b } = u, top = u.scales.y.max!, px = uPlot.pxRatio;
  ctx.save();
  ctx.fillStyle = css('--sline');
  for (const y of [top, top / 2]) ctx.fillRect(b.left, Math.round(u.valToPos(y, 'y', true)), b.width, px);
  ctx.restore();
  return () => { // on top of the line, so it stays readable
    ctx.textAlign = 'left';
    ctx.textBaseline = 'alphabetic';
    ctx.font = `${14 * px}px Barlow,sans-serif`;
    ctx.lineWidth = 4 * px;
    ctx.strokeStyle = css('--sbg');
    ctx.fillStyle = css('--sdim');
    const at = [`${+top.toFixed(2)} ${unit}`, b.left + 5 * px, u.valToPos(top, 'y', true) + 18 * px] as const;
    ctx.strokeText(...at);
    ctx.fillText(...at);
  };
}

function modes(u: uPlot, rows: Row[]) {
  const { ctx, bbox: b } = u, { min, max } = u.scales.x, colour: Record<string, string> = { cc: css('--cc'), cv: css('--v') };
  let start = b.left, was = 'none';
  const until = (x: number) => {
    if (colour[was]) ctx.fillStyle = colour[was], ctx.fillRect(start, 0, x - start, 5 * uPlot.pxRatio);
    start = x;
  };
  let end = b.left;
  for (const r of rows) {
    if (r.t < min! || r.t > max!) continue;
    const now = mode(r.f), x = u.valToPos(r.t, 'x', true);
    if (now != was) until(x);
    was = now;
    end = x;
  }
  until(end);
}

function draw(u: uPlot, p: PlotProps, label: () => void) {
  const { ctx, bbox: b } = u;
  ctx.save();
  label();
  if (p.strip) modes(u, p.strip);
  const plain = css('--sdim'), colour = { bad: css('--bad'), cc: css('--cc') };
  ctx.globalAlpha = 0.5; // many together must not hide the line
  for (const m of p.marks) {
    if (m.t < p.from || m.t > p.to) continue;
    const look = tone(m.kind);
    ctx.fillStyle = look ? colour[look] : plain;
    ctx.fillRect(Math.round(u.valToPos(m.t, 'x', true)), 0, uPlot.pxRatio, b.top + b.height);
  }
  ctx.restore();
}

/** The date at midnight, otherwise the time. */
function tick(d: Date, step: number) {
  if (step >= 3.6e6 && !d.getHours() && !d.getMinutes()) return d.toLocaleDateString([], { day: 'numeric', month: 'short' });
  return d.toLocaleTimeString([], { hour: '2-digit', minute: '2-digit', ...(step < 60000 && { second: '2-digit' }) });
}

function options(p: { current: PlotProps }, width: number, height: number): uPlot.Options {
  const { unit, colour, axis } = p.current;
  let label = () => {};
  const edge = { stroke: 'transparent', width: 0, points: { show: false } };
  return {
    width, height, ms: 1, padding: [0, 0, 0, 0], legend: { show: false },
    scales: { x: { range: (_, min, max) => [min, max] }, y: { range: (_, _min, max) => [0, nice(Math.max((max ?? 0) * 1.3, 0.1))] } },
    axes: [{ show: !!axis, size: AXIS, font: FONT, stroke: () => css('--sdim'), grid: { show: false }, ticks: { show: false }, gap: 6, space: 90,
      values: (_, at, _axis, _space, step) => at.map(x => tick(new Date(x), step)) },
    { show: false }],
    series: [{}, { stroke: () => css(colour), width: 2, points: { show: false } }, edge, edge],
    bands: [{ series: [3, 2], fill: () => `color-mix(in srgb,${css(colour)} 35%,transparent)` }],
    cursor: { sync: { key: 'trend' }, y: false, drag: { x: true, y: false, setScale: false }, bind: { dblclick: () => null } },
    hooks: {
      drawClear: [u => { label = grid(u, unit); }],
      draw: [u => draw(u, p.current, label)],
      setCursor: [u => p.current.onHover(u.cursor.left! < 0 ? null : u.cursor.idx ?? null)],
      setSelect: [u => {
        const { left, width: w } = u.select;
        if (w < 5) return;
        u.setSelect({ left: 0, top: 0, width: 0, height: 0 }, false);
        p.current.onZoom(u.posToVal(left, 'x'), u.posToVal(left + w, 'x'));
      }],
    },
  };
}

/** One quantity over time. */
export function Plot(props: PlotProps) {
  const { ref, size } = useSize<HTMLDivElement>(), { W, H } = size.value, { times, line, from, to, marks } = props;
  const p = useRef(props), plot = useRef<uPlot>(null);
  p.current = props;
  const height = H + (props.axis ? AXIS : 0), ready = W > 0 && H > 0;
  useEffect(() => {
    if (!ready) return;
    const u = plot.current = new uPlot(options(p, W, height), [[], [], [], []], ref.current!), again = () => u.redraw(false);
    const theme = new MutationObserver(again);
    theme.observe(document.documentElement, { attributeFilter: ['data-skin'] });
    document.fonts.ready.then(() => { if (plot.current == u) again(); });
    return () => {
      theme.disconnect();
      plot.current = null;
      u.destroy();
    };
  }, [ready]);
  useEffect(() => { if (ready) plot.current?.setSize({ width: W, height }); }, [W, height]);
  useEffect(() => {
    const u = plot.current;
    u?.batch(() => {
      u.setData([times, line[1], line[0], line[2]], false);
      u.setScale('x', { min: from, max: to });
    });
  }, [ready, times, line, from, to, marks]);
  const sync = () => plot.current?.syncRect(); // it remembers where it is on the page, but texts above it come and go
  return <div class="plot" id={props.id} ref={ref} onMouseMoveCapture={sync} onMouseDownCapture={sync} role="img" aria-label={props.label} />;
}
