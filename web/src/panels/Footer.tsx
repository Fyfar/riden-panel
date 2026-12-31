import { dev, rate, seen } from '../state/supply';
import { t } from '../text/en';
import '../styles/footer.css';

export function Footer() {
  const d = dev.value, level = [-85, -75, -67, -58].filter(x => d.rssi >= x).length, know = d.ver != '';
  return <footer>
    <span><b id="bars" aria-hidden="true">{know && [3, 6, 8, 10].map((h, n) => <i key={n} style={{ height: `${h}px` }} class={n < level ? 'up' : ''} />)}</b><span>{t.footer.wifi}</span> <span id="rssi" style="color:inherit">{know && (d.rssi ? `−${-d.rssi} dBm` : t.footer.own)}</span></span>
    <span><span>{t.footer.address}</span> <b id="ip">{d.ip}</b></span>
    <span class="sp"><span>{t.footer.panel}</span> <b id="ver">{know && `v${d.ver}`}</b></span>
  </footer>;
}

/** For a question about the board, not for every day. */
export function About() {
  const d = dev.value, all = [['rate', t.footer.updates, rate.value > 0 && t.footer.rate(rate.value.toFixed(1))], ['up', t.footer.up, t.footer.uptime(Math.floor(d.uptime / 60))],
    ['fw', t.footer.fw, seen.value && d.fw.toFixed(2)], ['sn', t.footer.serial, seen.value && d.sn]] as const;
  return <dl class="about">{all.map(([id, name, value]) => <div key={id}><dt>{name}</dt><dd id={id}>{value || '–'}</dd></div>)}</dl>;
}
