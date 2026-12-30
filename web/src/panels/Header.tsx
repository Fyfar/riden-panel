import type { ComponentChildren } from 'preact';
import { dev, link, released, seen, tell } from '../state/supply';
import { t } from '../text/en';
import { openSettings } from './Settings';
import '../styles/header.css';

export function Header({ extra }: { extra?: ComponentChildren }) {
  const d = dev.value, free = released.value;
  return <header>
    <b>RK6006</b><span id="link" role="status">{link.value.text}</span>
    <span><span class="dim">{t.header.input}</span> <span id="vin">{seen.value && `${d.vin.toFixed(2)} V`}</span></span>
    <span><span class="dim">{t.header.temperature}</span> <span id="temp">{seen.value && `${d.temp} °C`}</span></span>
    {extra}
    <span class={extra ? 'row' : 'sp row'} style="gap:8px">
      <button id="kpoff" hidden={!free} onClick={() => tell('OUTP OFF')}>{t.header.off}</button>
      <button id="kp" onClick={() => tell(released.value ? 'SYST:REM' : 'SYST:LOC')}>{free ? t.header.lock : t.header.unlock}</button>
      <button id="cfg" hidden={free} onClick={openSettings}>{t.header.settings}</button>
    </span>
  </header>;
}
