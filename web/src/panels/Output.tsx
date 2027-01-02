import { useSignal } from '@preact/signals';
import { useRef } from 'preact/hooks';
import { fmt } from '../format';
import { staged } from '../state/draft';
import { dev, error, link, released, seen, steps, tell, turnOn } from '../state/supply';
import { t } from '../text/en';
import '../styles/output.css';

const PATIENCE = 2000;

/** The auto-off rules that are on. Progress counts from 0 to 1. */
function auto(running: boolean) {
  const [time, charge, current] = dev.value.auto, { after, left, at, below } = t.output.rules;
  return [time[0] && (running ? left(Math.max(1, Math.ceil(time[1] * (1 - time[2])))) : after(time[1])), charge[0] && at(charge[1]), current[0] && below(current[1])].filter(Boolean).join(', ');
}

function Label() {
  const d = dev.value, first = steps.value[0], running = !!d.on || d.seq[0] >= 0, rules = auto(running);
  const more = rules && <small id="rules-on">{t.output.auto(rules)}</small>;
  if (released.value) return <>{t.output.unknown}</>;
  const { lost } = link.value; // the last reading may be old by now, so nothing about the output is claimed
  if (lost) return <>{t.output.lost[lost][0]}<small>{t.output.lost[lost][1]}</small></>;
  if (!seen.value) return <>{t.output.waiting}</>;
  const [step, all, left] = d.seq;
  if (!d.on && step >= 0) return <>{t.output.resting}<small id="sub">{t.output.rest(step + 1, all, left)}</small>{more}</>;
  if (!d.on) return <>{t.output.turnOn}<small>{d.armed ? t.output.sequence(d.seq[1], first?.[1], first?.[2], first?.[0] == 'RAMP') : t.output.values(fmt('vset', d.vset), fmt('iset', d.iset))}</small>{more}</>;
  return <>{t.output.on}<small id="sub">{step >= 0 ? t.output.step(step + 1, all, left) : t.output.press}</small>{more}</>;
}

/** With a change that the supply doesn't have, the output would go on with other values than the fields show. */
function applied() {
  if (staged.value.length) error.value = t.error.unapplied;
  return !staged.value.length;
}

/** The one place on the page that switches the output on. */
export function Output() {
  const asked = useSignal<'on' | 'off' | null>(null), slow = useSignal(false), count = useRef(0);
  async function press() {
    if (asked.value && !slow.value) return;
    // Also in an Off step. No answer yet, or no connection: whatever the state is, the way out is off.
    const to = asked.value || !link.value.ok || dev.value.on || dev.value.seq[0] >= 0 ? 'off' : 'on';
    const n = ++count.current;
    asked.value = to;
    slow.value = false;
    const timer = setTimeout(() => { slow.value = true; }, PATIENCE);
    await (to == 'on' ? turnOn(() => n == count.current && applied()) : tell('OUTP OFF'));
    clearTimeout(timer);
    if (n == count.current) asked.value = null;
  }
  const waiting = asked.value && !slow.value;
  return <section id="power" inert={!link.value.ok && !link.value.lost} aria-label={t.output.title}>
    <button id="out" class={[dev.value.on && link.value.ok && 'on', asked.value && 'wait'].filter(Boolean).join(' ')}
      aria-disabled={!!waiting} aria-busy={!!asked.value} onClick={press}>
      {asked.value ? <>{t.output.turning[asked.value]}<small>{slow.value ? t.output.slow[asked.value] : t.output.asked}</small></> : <Label />}
    </button>
  </section>;
}
