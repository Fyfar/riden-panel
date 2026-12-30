import { fmt } from '../format';
import { dev, released, seen, steps, tell } from '../state/supply';
import { t } from '../text/en';
import '../styles/output.css';

function Label() {
  const d = dev.value, first = steps.value[0];
  if (released.value) return <>{t.output.unknown}</>;
  if (!seen.value) return <>{t.output.waiting}</>;
  if (!d.on) return <>{t.output.turnOn}<small>{d.armed ? t.output.sequence(d.seq[1], first?.[0], first?.[1]) : t.output.values(fmt('vset', d.vset), fmt('iset', d.iset))}</small></>;
  const [step, all, left] = d.seq, [timed, minutes, done] = d.auto[0];
  return <>{t.output.on}<small id="sub">{step >= 0 ? t.output.step(step + 1, all, left)
    : timed ? t.output.auto(Math.max(1, Math.ceil(minutes * (1 - done)))) : t.output.press}</small></>;
}

/** The one place on the page that switches the output on. */
export function Output() {
  return <section id="power" aria-label={t.output.title}>
    <button id="out" class={dev.value.on && !released.value ? 'on' : ''} onClick={() => tell(dev.value.on ? 'OUTP OFF' : 'OUTP ON')}><Label /></button>
  </section>;
}
