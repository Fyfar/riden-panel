import type { ComponentChildren } from 'preact';
import { dev, link, released, seen, tell } from '../state/supply';
import { t } from '../text/en';
import { Act } from '../ui/Act';
import { openSettings } from './Settings';
import '../styles/header.css';

export function Header({ extra }: { extra?: ComponentChildren }) {
  const d = dev.value, free = released.value;
  return <header>
    <b id="model">{d.name || 'Riden'}</b>{d.name && d.name != 'RK6006' && <span id="untested">{t.header.untested}</span>}<span id="link" role="status">{link.value.text}</span>
    <span><span class="dim">{t.header.input}</span> <span id="vin">{seen.value && `${d.vin.toFixed(2)} V`}</span></span>
    <span><span class="dim">{t.header.temperature}</span> <span id="temp">{seen.value && `${d.temp} °C`}</span></span>
    {extra}
    <span class={extra ? 'row' : 'sp row'} style="gap:8px">
      <Act id="kpoff" hidden={!free} act={() => tell('OUTP OFF')}>{t.header.off}</Act>
      <Act id="kp" act={() => tell(released.value ? 'SYST:REM' : 'SYST:LOC')}>{free ? t.header.connect : t.header.disconnect}</Act>
      <button id="cfg" onClick={openSettings}>{t.header.settings}</button>
    </span>
  </header>;
}
