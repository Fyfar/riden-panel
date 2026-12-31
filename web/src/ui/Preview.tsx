import type { Step } from '../api';
import { highest, off, widths } from '../steps';

/** Voltage (0) or current limit (1) of the steps over time. now: the running step. */
export function Preview({ all, of, now = -1, label }: { all: Step[]; of: 0 | 1; now?: number; label: string }) {
  const top = highest(all, of) || 1;
  return <div class={of ? 'prev amps' : 'prev'} role="img" aria-label={label}>{widths(all).map((w, n) =>
    <i key={n} class={[off(all[n]) && 'off', n == now && 'now'].filter(Boolean).join(' ')} style={{ width: `${w * 100}%` }}>
      {!off(all[n]) && <u style={{ height: `${((all[n][of] as number) / top) * 100}%` }} />}
      <b>{n + 1}</b>
    </i>)}</div>;
}
