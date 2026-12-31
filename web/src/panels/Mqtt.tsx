import { useSignal } from '@preact/signals';
import type { Mqtt } from '../api';
import { mqtt, saveMqtt, tried } from '../state/mqtt';
import { dev } from '../state/supply';
import { t } from '../text/en';
import { Act } from '../ui/Act';

type Typed = Partial<Record<'host' | 'port' | 'user' | 'pass' | 'prefix', string>>;

/** Whether the broker works that was just saved. */
function Tried() {
  const { mqtt: how } = dev.value;
  return <p id="mqtttried" role="status" class={how > 2 ? 'note bad' : 'note'}>{tried.value && t.mqtt.tried[how]}</p>;
}

function Form({ saved }: { saved: Mqtt }) {
  const typed = useSignal<Typed>({}), now = { host: saved.host, port: String(saved.port), user: saved.user, prefix: saved.prefix, ...typed.value };
  const field = (key: keyof Typed, more: object = {}) => <>
    <label for={`mqtt${key}`}>{t.mqtt[key]}</label>
    <input id={`mqtt${key}`} autocomplete="off" autocapitalize="off" spellcheck={false} value={key == 'pass' ? typed.value.pass ?? '' : now[key]} {...more}
      onInput={e => { typed.value = { ...typed.value, [key]: e.currentTarget.value }; }} />
  </>;
  async function save() {
    const form: Record<string, string> = {};
    for (const [key, x] of Object.entries(now)) form[key] = key == 'pass' ? x : x.trim();
    if (!form.user && !form.pass) form.pass = ''; // no user: the saved password has to go too
    if (await saveMqtt(form)) typed.value = {};
  }
  return <>
    <div class="mqtt">
      {field('host', { maxLength: 63, placeholder: t.mqtt.hostHint })}
      {field('port', { maxLength: 5, inputMode: 'numeric' })}
      {field('user', { maxLength: 32 })}
      {field('pass', { maxLength: 64, type: 'password', autocomplete: 'new-password', placeholder: saved.pass ? t.mqtt.saved : '' })}
      {field('prefix', { maxLength: 35 })}
    </div>
    <Act id="mqttsave" disabled={!Object.keys(typed.value).length} act={save}>{t.mqtt.save}</Act>
    <Tried />
    <p class="note dim">{t.mqtt.hint(saved.prefix)}</p>
  </>;
}

/** Where logs are sent. Only the user saves here, so the form keeps what is typed until then. */
export function MqttSetup() {
  const saved = mqtt.value;
  return <>
    {saved ? <Form saved={saved} /> : saved === null && <p class="note bad" id="mqttfail">{t.mqtt.failed}</p>}
  </>;
}
