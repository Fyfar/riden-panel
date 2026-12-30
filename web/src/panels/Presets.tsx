import { useSignal } from '@preact/signals';
import { stage } from '../state/draft';
import { dev, loadSlots, slots, slotsOk, tell } from '../state/supply';
import { t } from '../text/en';
import { Act } from '../ui/Act';

/** The supply's own memories M1 to M9. Loading one leaves the cutoffs alone. */
export function Presets() {
  const saving = useSignal(false), d = dev.value, near = (a: number, b: number) => Math.abs(a - b) < 1e-6;
  async function press(n: number) {
    const [vset, iset] = slots.value[n];
    if (!saving.value) return stage({ vset, iset }, 'preset');
    if (await tell(`*SAV ${n + 1}`)) await loadSlots();
    saving.value = false;
  }
  return <>
    <div id="slots" class={saving.value ? 'saving' : ''}>{slots.value.map(([v, i], n) =>
      <Act key={n} class={near(d.vset, v) && near(d.iset, i) ? 'cur' : ''} act={() => press(n)}><b>M{n + 1}</b> <span>{t.presets.values(+v.toFixed(2), +i.toFixed(3))}</span></Act>)}
    </div>
    <div class="foot">
      <span class="dim" id="prehint">{saving.value ? t.presets.pick : slotsOk.value === false ? t.presets.failed : ''}</span>
      <button id="save" onClick={() => { saving.value = !saving.value; }}>{saving.value ? t.presets.cancel : t.presets.save}</button>
    </div>
  </>;
}
