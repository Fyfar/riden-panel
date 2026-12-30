import { computed, useSignal } from '@preact/signals';
import { useRef } from 'preact/hooks';
import { dev, openSetup } from '../state/supply';
import { t } from '../text/en';
import { Act } from '../ui/Act';
import { imageVersion, install, restarted } from '../update';

const setup = computed(() => dev.value.setup), on = computed(() => !!dev.value.on), version = computed(() => dev.value.ver);

export function WifiSetup() {
  return <div class="part">
    <Act id="wifi" disabled={!!setup.value} act={openSetup}>{t.wifi.open}</Act>
    <p class="note dim" role="status">{setup.value ? t.wifi.join(setup.value) : t.wifi.hint}</p>
  </div>;
}

export function Update() {
  const input = useRef<HTMLInputElement>(null), file = useSignal<{ data: Uint8Array<ArrayBuffer>; version: string } | null>(null);
  const part = useSignal<number | null>(null), say = useSignal(''), bad = useSignal(false);

  async function choose() {
    const f = input.current!.files?.[0];
    input.current!.value = ''; // so that the same file can be chosen again
    if (!f) return;
    const data = new Uint8Array(await f.arrayBuffer()), v = imageVersion(data);
    file.value = v ? { data, version: v } : null;
    say.value = v ? '' : t.update.wrong;
    bad.value = !v;
  }
  async function go() {
    bad.value = false;
    part.value = 0;
    say.value = t.update.sending;
    try {
      await install(file.value!.data, p => {
        part.value = p;
        if (p >= 1) say.value = t.update.restarting;
      });
      say.value = t.update.restarting;
      if (await restarted()) location.reload();
      else throw Error(t.update.gone);
    } catch (e) {
      bad.value = true;
      say.value = t.update.failed((e as Error).message);
    }
    part.value = null;
  }
  return <div class="part">
    <div class="row">
      <button type="button" id="pick" disabled={part.value != null} onClick={() => input.current!.click()}>{t.update.choose}</button>
      <input type="file" id="bin" ref={input} accept=".bin" hidden onChange={choose} />
      {file.value && <Act id="install" class="pri" disabled={on.value} act={go}>{t.update.install(file.value.version)}</Act>}
    </div>
    {part.value != null && <progress id="sent" max={1} value={part.value} aria-label={t.update.sending} />}
    <p id="updsay" role="status" class={bad.value ? 'note bad' : 'note dim'}>{say.value || (file.value && on.value ? t.update.offFirst : t.update.hint(version.value))}{' '}
      {!say.value && <a href="https://github.com/Fyfar/riden-panel/releases" target="_blank" rel="noreferrer">{t.update.where}</a>}</p>
  </div>;
}
