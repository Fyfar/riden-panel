import { computed, useSignal } from '@preact/signals';
import { useRef } from 'preact/hooks';
import { dev, openSetup, released, setSetupPass, setTx } from '../state/supply';
import { t } from '../text/en';
import { Act } from '../ui/Act';
import { imageVersion, install, published, restarted } from '../update';

const tx = computed(() => dev.value.tx), txFull = computed(() => dev.value.txFull);
const setup = computed(() => dev.value.setup), saved = computed(() => dev.value.setupPass), here = computed(() => dev.value.ip == '192.168.4.1'), on = computed(() => !!dev.value.on), version = computed(() => dev.value.ver);

export function WifiSetup() {
  const typed = useSignal<string | null>(null), pass = typed.value ?? saved.value;
  return <>
    {here.value ? <a id="tosetup" href="/setup">{t.wifi.choose}</a> : <>
      <Act id="wifi" disabled={!!setup.value} act={openSetup}>{t.wifi.open}</Act>
      <p class="note dim" role="status">{setup.value ? t.wifi.join(setup.value, saved.value) : t.wifi.hint}</p>
    </>}
    <label class="own" for="appass">{t.wifi.pass}</label>
    <div class="row">
      <input id="appass" class="sp" maxLength={63} autocomplete="off" autocapitalize="off" spellcheck={false} value={pass}
        onInput={e => { typed.value = e.currentTarget.value; }} />
      <Act id="appasssave" disabled={pass == saved.value || !/^[ !#-[\]-~]{8,63}$/.test(pass)}
        act={async () => { if (await setSetupPass(pass)) typed.value = null; }}>{t.wifi.save}</Act>
    </div>
    <p class="note dim">{t.wifi.passHint}</p>
  </>;
}

export function Transmit() {
  return <>
    <label>{t.wifi.tx} <select id="tx" class="sp" value={String(tx.value)}
      onChange={async e => { const s = e.currentTarget; if (!await setTx(s.value)) s.value = String(tx.value); }}>
      {t.wifi.txLevels.map(([dbm, name]) => <option key={dbm} value={dbm}>{name}</option>)}
    </select></label>
    <p class="note dim" id="txnote" role="status">{txFull.value ? t.wifi.txFull : t.wifi.txHint}</p>
  </>;
}

export function Update() {
  const input = useRef<HTMLInputElement>(null), file = useSignal<{ data: Uint8Array<ArrayBuffer>; version: string } | null>(null);
  const part = useSignal<number | null>(null), say = useSignal(''), bad = useSignal(false);

  async function choose() {
    const f = input.current!.files?.[0];
    input.current!.value = ''; // so that the same file can be chosen again
    if (!f) return;
    offer(new Uint8Array(await f.arrayBuffer()));
  }
  function offer(data: Uint8Array<ArrayBuffer>) {
    const v = imageVersion(data, dev.value.chip);
    file.value = v ? { data, version: v } : null;
    say.value = v ? '' : t.update.wrong;
    bad.value = !v;
  }
  async function check() {
    bad.value = false;
    say.value = t.update.checking;
    try {
      const data = await published(version.value, dev.value.chip);
      if (data) offer(data);
      else say.value = t.update.latest(version.value);
    } catch {
      bad.value = true;
      say.value = t.update.offline;
    }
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
  return <>
    <div class="row">
      <Act id="check" disabled={part.value != null} act={check}>{t.update.check}</Act>
      <button type="button" id="pick" disabled={part.value != null} onClick={() => input.current!.click()}>{t.update.choose}</button>
      <input type="file" id="bin" ref={input} accept=".bin" hidden onChange={choose} />
      {file.value && <Act id="install" class="pri" disabled={on.value || released.value} act={go}>{t.update.install(file.value.version)}</Act>}
    </div>
    {part.value != null && <progress id="sent" max={1} value={part.value} aria-label={t.update.sending} />}
    <p id="updsay" role="status" class={bad.value ? 'note bad' : 'note dim'}>{say.value || (file.value && released.value ? t.update.connectFirst : file.value && on.value ? t.update.offFirst : t.update.hint(version.value))}{' '}
      {!say.value && <a href="https://github.com/Fyfar/riden-panel/releases" target="_blank" rel="noreferrer">{t.update.where}</a>}</p>
  </>;
}
