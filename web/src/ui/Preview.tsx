import type { Step } from '../api';
import { highest, off, startOf, widths } from '../steps';

/** Voltage (1) or current limit (2) of the steps over time. now: the running step. */
export function Preview({ all, of, now = -1, label }: { all: Step[]; of: 1 | 2; now?: number; label: string }) {
  const top = highest(all, of) || 1, y = (x: number) => 100 - (x / top) * 100;
  return <div class={of == 2 ? 'prev amps' : 'prev'} role="img" aria-label={label}>{widths(all).map((w, n) => {
    const q = all[n], from = y(startOf(all, n, of)), to = y(q[of]);
    return <i key={n} class={[off(q) && 'off', n == now && 'now'].filter(Boolean).join(' ')} style={{ width: `${w * 100}%` }}>
      {!off(q) && <svg viewBox="0 0 100 100" preserveAspectRatio="none" aria-hidden="true"><path d={`M0 ${from}L100 ${to}V100H0z`} /><path class="top" d={`M0 ${from}L100 ${to}`} /></svg>}
      {(all.length <= 10 || n == now || n % 5 == 4) && <b>{n + 1}</b>}
    </i>;
  })}</div>;
}
