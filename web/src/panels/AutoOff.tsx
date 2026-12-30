import { useRef } from 'preact/hooks';
import { num } from '../format';
import { dev, error, tell } from '../state/supply';
import { t } from '../text/en';
import { Field } from '../ui/Field';

const RULES = ['TIME', 'CHAR', 'CURR'];

/** The rules live on the board, so they work with the page closed. */
function Rule({ n }: { n: number }) {
  const box = useRef<HTMLInputElement>(null), field = useRef<HTMLInputElement>(null);
  const [on, value, progress] = dev.value.auto[n], [name, unit] = t.auto.rules[n];
  async function save() {
    const x = num(field.current!.value);
    if (!(x > 0)) error.value = t.error.rule;
    else if (await tell(`:OUTP:AUTO:${RULES[n]} ${x};${RULES[n]}:STAT ${+box.current!.checked}`)) return;
    box.current!.checked = !!dev.value.auto[n][0];
  }
  return <div class="rule">
    <input type="checkbox" id={`r${n}`} ref={box} checked={!!on} onChange={save} /><label for={`r${n}`}>{name}</label>
    <Field id={`rv${n}`} aria-label={`${name}, ${unit}`} value={value} commit={save} input={field} /><span>{unit}</span>
    <progress id={`rp${n}`} max={1} value={progress} aria-label={t.auto.progress} />
  </div>;
}

export function AutoOff() {
  return <>
    <div id="rules">{RULES.map((_, n) => <Rule key={n} n={n} />)}</div>
    <div class="foot"><span class="dim">{t.auto.hint}</span></div>
  </>;
}
