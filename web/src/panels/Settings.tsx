import { computed, signal, useSignal } from '@preact/signals';
import type { TargetedEvent } from 'preact';
import { ask, setAsk } from '../state/draft';
import { deleteLog, logs } from '../state/logs';
import { loadMqtt, tried } from '../state/mqtt';
import { address, allowPort, dev, link, released, send, setAddress, stayConnected } from '../state/supply';
import { t } from '../text/en';
import { Act } from '../ui/Act';
import { Group } from '../ui/Group';
import { Problem } from '../ui/Problem';
import { Sure } from '../ui/Sure';
import { Events } from './Events';
import { About } from './Footer';
import { Transmit, Update, WifiSetup } from './Maintenance';
import { MqttSetup } from './Mqtt';
import '../styles/settings.css';

// From index.html, where they run before the first paint.
declare const themeOf: () => string;
declare const paint: (theme: string) => void;

// Only what the dialog shows, so new readings don't redraw it and move a slider that is being dragged.
const buzz = computed(() => !!dev.value.buzz), boot = computed(() => !!dev.value.boot), light = computed(() => dev.value.light);
const port = computed(() => dev.value.port), ip = computed(() => dev.value.ip);
const running = computed(() => (dev.value.log.on ? dev.value.log.id : 0));
const stay = computed(() => dev.value.stay);
const showBoot = signal(false); // stays until the dialog is closed

const dialog = () => document.getElementById('dlg') as HTMLDialogElement;
export function openSettings() {
  loadMqtt();
  tried.value = false;
  showBoot.value = boot.value;
  const cure = !link.value.ok && !released.value || dev.value.txFull; // the address, or the power
  for (const group of dialog().querySelectorAll('details')) group.open = group.id == 'advanced' && cure;
  dialog().showModal();
}

type Change = TargetedEvent<HTMLInputElement>;
const flag = (save: (on: boolean) => Promise<boolean>) => async (e: Change) => {
  const box = e.currentTarget, on = box.checked;
  if (!await save(on)) box.checked = !on;
};

function setTheme(theme: string) {
  try {
    localStorage.setItem('rk-theme', theme);
  } catch {}
  paint(theme);
}

function Address() {
  const typed = useSignal<string | null>(null), now = String(address.value), text = (typed.value ?? now).trim();
  return <><div class="row"><label for="addr">{t.settings.address}</label>
    <input id="addr" class="sp" disabled={released.value} inputMode="numeric" maxLength={3} autocomplete="off" value={text} onInput={e => { typed.value = e.currentTarget.value; }} />
    <Act id="addrsave" disabled={released.value || text == now || !/^\d+$/.test(text) || +text < 1 || +text > 247} act={async () => { if (await setAddress(String(+text))) typed.value = null; }}>{t.settings.addressSave}</Act></div>
    <p class="note dim">{t.settings.addressHint}</p></>;
}

export function Settings() {
  const others = logs.value.filter(l => l.id != running.value).length;
  const away = !link.value.ok; // these are kept by the supply
  return <dialog id="dlg"><Problem /><form method="dialog">
    <h2 style="font-size:20px;margin-bottom:8px">{t.settings.title}</h2>
    <label>{t.settings.theme} <select id="theme" class="sp" onChange={e => setTheme(e.currentTarget.value)}>
      {Object.entries(t.settings.themes).map(([k, name]) => <option key={k} value={k} selected={k == themeOf()}>{name}</option>)}
    </select></label>
    {away && <p id="away" class="note dim">{t.settings.away}</p>}
    <label><input type="checkbox" id="buzz" disabled={away} checked={buzz.value} onChange={flag(on => send({ buzz: +on }))} /> {t.settings.beep}</label>
    <label id="bootrow" hidden={!showBoot.value}><input type="checkbox" id="boot" disabled={away} checked={boot.value} onChange={flag(on => send({ boot: +on }))} /> {t.settings.boot}</label>
    <label><input type="checkbox" id="ask" checked={ask.value} onChange={e => setAsk(e.currentTarget.checked)} /> {t.settings.ask}</label>
    <p class="hint dim">{t.settings.askHint}</p>
    <label><input type="checkbox" id="stay" checked={stay.value} onChange={flag(stayConnected)} /> {t.settings.stay}</label>
    <p class="hint dim">{t.settings.stayHint}</p>
    <label>{t.settings.light} <input type="range" id="light" min="0" max="5" disabled={away} value={light.value}
      onChange={async e => { const slider = e.currentTarget; if (!await send({ light: +slider.value })) slider.value = String(dev.value.light); }} /></label>
    <Group id="wifigroup" title={t.settings.wifi}><WifiSetup /></Group>
    <Group id="mqttgroup" title={t.mqtt.title}><MqttSetup /></Group>
    <Group id="updates" title={t.settings.updates}><Update /></Group>
    <Group id="advanced" title={t.settings.advanced}>
      <label><input type="checkbox" id="port" checked={port.value} onChange={flag(allowPort)} /> {t.settings.port}</label>
      <p class="hint dim">{t.settings.portHint(ip.value)}</p>
      <Address />
      <Transmit />
      <div class="row own"><Sure id="logsdelete" label={t.log.deleteAll} ask={t.log.sureAll(others)} disabled={!others} act={() => deleteLog(0)} /></div>
    </Group>
    <Group id="eventgroup" title={t.events.title}><Events /></Group>
    <Group id="about" title={t.settings.about}><About /></Group>
    <div class="row" style="margin-top:14px"><button class="pri sp">{t.settings.done}</button></div>
  </form></dialog>;
}
