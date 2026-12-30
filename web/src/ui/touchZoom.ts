import { useRef } from 'preact/hooks';

/** Two fingers stretch the time axis, one moves it once zoomed in. Each finger keeps the time it was put on. */
export function useTouchZoom(area: () => DOMRect, from: number, to: number, zoomed: boolean, set: (from: number, to: number) => void) {
  const fingers = useRef(new Map<number, { x: number; t: number }>()).current;
  const place = (e: PointerEvent) => { const r = area(); return (e.clientX - r.left) / r.width; };
  const lift = (e: PointerEvent) => { fingers.delete(e.pointerId); };
  return {
    onPointerDown(e: PointerEvent) {
      if (e.pointerType != 'touch') return;
      fingers.set(e.pointerId, { x: place(e), t: 0 });
      for (const f of fingers.values()) f.t = from + f.x * (to - from);
    },
    onPointerMove(e: PointerEvent) {
      const f = fingers.get(e.pointerId);
      if (!f) return;
      f.x = place(e);
      const [a, b] = fingers.values();
      if (!b && !zoomed) return;
      const span = b ? (b.t - a.t) / (b.x - a.x) : to - from;
      if (!(span > 0 && span < Infinity)) return;
      set(a.t - a.x * span, a.t + (1 - a.x) * span);
    },
    onPointerUp: lift,
    onPointerCancel: lift,
  };
}
