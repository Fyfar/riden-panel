import { useSignal } from '@preact/signals';
import { useRef } from 'preact/hooks';
import { fmt } from '../format';
import { dev, released, seen, steps, tell } from '../state/supply';
import { t } from '../text/en';
import '../styles/output.css';

const PATIENCE = 2000;

function Label() {
  const d = dev.value, first = steps.value[0];
  if (released.value) return <>{t.output.unknown}</>;
  if (!seen.value) return <>{t.output.waiting}</>;
  const [step, all, left] = d.seq, [timed, minutes, done] = d.auto[0];
  if (!d.on && step >= 0) return <>{t.output.resting}<small id="sub">{t.output.rest(step + 1, all, left)}</small></>;
  if (!d.on) return <>{t.output.turnOn}<small>{d.armed ? t.output.sequence(d.seq[1], first?.[0], first?.[1]) : t.output.values(fmt('vset', d.vset), fmt('iset', d.iset))}</small></>;
  return <>{t.output.on}<small id="sub">{step >= 0 ? t.output.step(step + 1, all, left)
    : timed ? t.output.auto(Math.max(1, Math.ceil(minutes * (1 - done)))) : t.output.press}</small></>;
}

/** The one place on the page that switches the output on. */
export function Output() {
  const asked = useSignal<'on' | 'off' | null>(null), slow = useSignal(false), count = useRef(0);
  async function press() {
    if (asked.value && !slow.value) return;
    const to = asked.value || dev.value.on || dev.value.seq[0] >= 0 ? 'off' : 'on'; // also in an Off step; no answer yet: whatever was asked, the way out is off
    const n = ++count.current;
    asked.value = to;
    slow.value = false;
    const timer = setTimeout(() => { slow.value = true; }, PATIENCE);
    await tell(to == 'on' ? 'OUTP ON' : 'OUTP OFF');
    clearTimeout(timer);
    if (n == count.current) asked.value = null;
  }
  const waiting = asked.value && !slow.value;
  return <section id="power" aria-label={t.output.title}>
    <button id="out" class={[dev.value.on && !released.value && 'on', asked.value && 'wait'].filter(Boolean).join(' ')}
      aria-disabled={!!waiting} aria-busy={!!asked.value} onClick={press}>
      {asked.value ? <>{t.output.turning[asked.value]}<small>{slow.value ? t.output.slow[asked.value] : t.output.asked}</small></> : <Label />}
    </button>
  </section>;
}
