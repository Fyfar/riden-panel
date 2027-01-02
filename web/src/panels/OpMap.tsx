import { useSignal } from '@preact/signals';
import { useRef } from 'preact/hooks';
import { fmt, quart } from '../format';
import { draft, release, stage, top, want } from '../state/draft';
import { NONE } from '../rows';
import { dev, hist, link, seen } from '../state/supply';
import { t } from '../text/en';
import { useSize } from '../ui/useSize';
import '../styles/map.css';

const LEFT = 38, BOTTOM = 26, TOP = 20, RIGHT = 8;

export function OpMap() {
  const { ref, size } = useSize<SVGSVGElement>(), drag = useSignal(false), axes = useRef([1, 1]);
  const { W, H } = size.value, d = dev.value, vs = want('vset'), is = want('iset');
  if (!drag.value) axes.current = [quart(Math.max(vs, d.vset, d.v / 1.1, 1) * 1.25), quart(Math.max(is, d.iset, 0.1) * 1.25)]; // still while dragging
  const [maxV, maxI] = axes.current;
  const X = (v: number) => LEFT + ((W - LEFT - RIGHT) * v) / maxV, Y = (i: number) => H - BOTTOM - ((H - BOTTOM - TOP) * i) / maxI;

  function move(e: PointerEvent) {
    if (!drag.value) return;
    const r = ref.current!.getBoundingClientRect();
    const v = ((e.clientX - r.left - LEFT) / (W - LEFT - RIGHT)) * maxV, i = ((H - BOTTOM - (e.clientY - r.top)) / (H - BOTTOM - TOP)) * maxI;
    stage({ vset: Math.min(top('vset'), Math.round(Math.min(v, maxV) * 10) / 10), iset: Math.round(Math.min(i, maxI) * 20) / 20 }, 'drag');
  }
  function drop() {
    if (!drag.value) return;
    drag.value = false;
    release(true); // easily further than meant
  }
  const px = X(d.v), py = Y(d.i), flip = px > W * 0.55, staged = 'vset' in draft.value || 'iset' in draft.value;
  return <section id="map" inert={!link.value.ok}>
    <div class="row"><h2>{t.map.title}</h2><span class="dim sp" style="font-size:14px">{t.map.hint}</span></div>
    <div id="mapbox"><svg id="msvg" ref={ref} role="img" aria-label={t.map.label} onPointerMove={move} onPointerUp={drop} onPointerCancel={drop}
      onPointerDown={e => {
        if (!(e.target as Element).closest('#corner')) return;
        e.preventDefault();
        drag.value = true;
        e.currentTarget.setPointerCapture(e.pointerId);
      }}>
      {W > 0 && seen.value && <>
        {[0, 1, 2, 3, 4].map(n => {
          const v = (maxV * n) / 4, i = (maxI * n) / 4, last = n == 4;
          return <g key={n}>
            <path d={`M${X(v)} ${Y(0)}V${TOP}M${LEFT} ${Y(i)}H${W - RIGHT}`} stroke="var(--sline)" />
            <text x={X(v)} y={H - 6} text-anchor={last ? 'end' : 'middle'} fill="var(--sdim)">{+v.toFixed(2) + (last ? ' V' : '')}</text>
            {n > 0 && <text x={LEFT - 6} y={Y(i) + 5} text-anchor="end" fill="var(--sdim)">{+i.toFixed(2) + (last ? ' A' : '')}</text>}
          </g>;
        })}
        <rect x={LEFT} y={Y(d.iset)} width={X(d.vset) - LEFT} height={Y(0) - Y(d.iset)} fill="var(--sink)" fill-opacity=".07" />
        <path d={`M${X(d.vset)} ${Y(0)}V${Y(d.iset)}`} stroke="var(--v)" stroke-width={d.on && !d.cc ? 5 : 2} />
        <path d={`M${LEFT} ${Y(d.iset)}H${X(d.vset)}`} stroke="var(--a)" stroke-width={d.on && d.cc ? 5 : 2} />
        {d.ovp < maxV && <>
          <path d={`M${X(d.ovp)} ${Y(0)}V${TOP}`} stroke="var(--bad)" stroke-dasharray="3 4" />
          <text x={X(d.ovp) - 5} y={TOP + 12} text-anchor="end" fill="var(--bad)">{t.map.cutoff}</text>
        </>}
        {d.ocp < maxI && <>
          <path d={`M${LEFT} ${Y(d.ocp)}H${W - RIGHT}`} stroke="var(--bad)" stroke-dasharray="3 4" />
          <text x={LEFT + 6} y={Y(d.ocp) - 5} fill="var(--bad)">{t.map.cutoff}</text>
        </>}
        {staged && <path d={`M${LEFT} ${Y(is)}H${X(vs)}V${Y(0)}`} fill="none" stroke="var(--sink)" stroke-dasharray="6 4" stroke-width="2" />}
        {(d.on || d.v > 0) && <>
          <path d={`M${X(0)} ${Y(0)}L${px} ${py}`} stroke="var(--sdim)" />
          {hist.value.slice(-24).map(({ f, v: [, v], i: [, i] }, n) => !(f & NONE) && v <= maxV && i <= maxI && <circle key={n} cx={X(v)} cy={Y(i)} r="3" fill="var(--sink)" opacity={n / 60} />)}
          <circle cx={px} cy={py} r="8" fill="var(--sink)" stroke="var(--sbg)" stroke-width="2" />
          <text x={px + (flip ? -15 : 15)} y={py + (py < TOP + 50 ? 24 : -9)} text-anchor={flip ? 'end' : 'start'} fill="var(--sink)" font-weight="600">{`${d.v.toFixed(2)} V, ${fmt('iset', d.i)} A`}</text>
        </>}
        <g id="corner">
          <circle cx={X(vs)} cy={Y(is)} r="24" fill="transparent" />
          <rect x={X(vs) - 8} y={Y(is) - 8} width="16" height="16" rx="2" fill="var(--sbg)" stroke="var(--sink)" stroke-width="2.5" />
        </g>
      </>}
    </svg></div>
  </section>;
}
