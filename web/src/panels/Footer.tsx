import { dev, rate, seen } from '../state/supply';
import { t } from '../text/en';
import '../styles/footer.css';

export function Footer() {
  const d = dev.value, level = [-85, -75, -67, -58].filter(x => d.rssi >= x).length, know = seen.value;
  return <footer>
    <span><b id="bars" aria-hidden="true">{know && [3, 6, 8, 10].map((h, n) => <i key={n} style={{ height: `${h}px` }} class={n < level ? 'up' : ''} />)}</b><span>{t.footer.wifi}</span> <span id="rssi" style="color:inherit">{know && (d.rssi ? `−${-d.rssi} dBm` : t.footer.own)}</span></span>
    <span><span>{t.footer.address}</span> <b id="ip">{d.ip}</b></span>
    <span><span>{t.footer.updates}</span> <b id="rate">{rate.value > 0 && t.footer.rate(rate.value.toFixed(1))}</b></span>
    <span><span>{t.footer.up}</span> <b id="up">{know && t.footer.uptime(Math.floor(d.uptime / 60))}</b></span>
    <span class="sp"><span>{t.footer.fw}</span> <b id="fw">{know && d.fw.toFixed(2)}</b></span>
    <span><span>{t.footer.serial}</span> <b id="sn">{know && d.sn}</b></span>
    <span><span>{t.footer.panel}</span> <b id="ver">{know && `v${d.ver}`}</b></span>
  </footer>;
}
