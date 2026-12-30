import { useMemo, useRef } from 'preact/hooks';
import { inside, move, nearest, type Pair } from '../rows';

interface CursorsProps {
  /** Where a cursor may stand. */
  places: number[];
  at: Pair;
  from: number; to: number;
  name: (letter: string) => string; say: (t: number) => string;
  set: (at: Pair) => void;
}

/** Two handles across all plots. They keep what the pointer does to themselves, so the chart doesn't zoom. */
export function Cursors({ places, at, from, to, name, say, set }: CursorsProps) {
  const area = useRef<HTMLDivElement>(null), held = useRef<{ id: number; off: number } | null>(null);
  const shown = useMemo(() => inside(places, from, to), [places, from, to]);
  const part = (t: number) => (t - from) / (to - from);
  const place = (e: PointerEvent) => { const r = area.current!.getBoundingClientRect(); return (e.clientX - r.left) / r.width; };
  const go = (n: 0 | 1, k: number) => set(move(places, at, n, k, shown));
  const release = () => { held.current = null; };
  return <div id="cursors" ref={area}>{([0, 1] as const).map(n => {
    const x = part(at[n]), letter = 'AB'[n];
    if (x < 0 || x > 1) return null;
    // Close together, the one with room to move is on top.
    return <div key={n} class="cursor" style={{ '--x': `${x * 100}%`, zIndex: n == +(x < 0.5) ? 2 : 1 }}>
      <i />
      <b id={`cur${letter}`} role="slider" tabIndex={0} aria-label={name(letter)} aria-valuemin={places[shown[0]]} aria-valuemax={places[shown[1]]}
        aria-valuenow={at[n]} aria-valuetext={say(at[n])}
        onPointerDown={e => {
          e.stopPropagation();
          if (held.current || e.button) return;
          e.currentTarget.setPointerCapture(e.pointerId);
          held.current = { id: e.pointerId, off: place(e) - x };
        }}
        onPointerMove={e => { if (held.current?.id == e.pointerId) go(n, nearest(places, from + (place(e) - held.current.off) * (to - from))); }}
        onPointerUp={release} onLostPointerCapture={release}
        onKeyDown={e => {
          const by = { ArrowLeft: -1, ArrowRight: 1 }[e.key];
          if (!by) return;
          e.preventDefault();
          go(n, nearest(places, at[n]) + by);
        }}><span>{letter}</span></b>
    </div>;
  })}</div>;
}
