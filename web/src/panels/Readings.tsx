import type { Dev } from '../api';
import { fmt, hms, smallest, smallLimit } from '../format';
import { dev, link, released, seen } from '../state/supply';
import { t } from '../text/en';
import '../styles/readings.css';

const trip = (d: Dev) => d.protect == 1 ? t.say.ovp(fmt('ovp', d.ovp)) : d.protect == 2 ? t.say.ocp(fmt('ocp', d.ocp)) : t.say.trip(d.protect);

function state(d: Dev): [mode: string, look: string, say: string] {
  if (released.value) return [t.mode.paused, '', t.say.paused];
  if (!seen.value) return ['', '', ''];
  if (d.protect) return [t.mode.tripped, 'trip', t.say.tripped(trip(d))];
  if (!d.on && d.seq[0] >= 0) return [t.mode.off, '', t.say.rest];
  if (!d.on) return [t.mode.off, '', (t.say.why[d.why] ?? '') + t.say.off];
  if (d.cc) return [t.mode.cc, 'cc', smallLimit(d.iset) ? t.say.ccSmall(smallest()) : t.say.cc(fmt('iset', d.iset))];
  const low = d.vset > d.vmax - 1 && d.v < d.vset - 0.1;
  return [t.mode.cv, 'cv', low ? t.say.low(fmt('vset', d.vset), d.v.toFixed(2)) : t.say.cv(fmt('vset', d.vset), Math.max(0, d.iset - d.i).toFixed(1))];
}

function Reading({ id, unit, colour, value, below }: { id: string; unit: string; colour: string; value: string; below: string }) {
  const show = seen.value && !released.value;
  return <div class="num" style={{ color: `var(${colour})` }}><b id={id}>{show ? value : '–'}</b><i>{unit}</i><small id={id + 's'}>{seen.value && below}</small></div>;
}

export function Readings() {
  const d = dev.value, [mode, look, say] = state(d);
  return <section id="read" class="scr" inert={!link.value.ok} aria-label={t.read.title}>
    <div id="nums">
      <Reading id="v" unit="V" colour="--v" value={d.v.toFixed(2)} below={t.read.setTo(fmt('vset', d.vset))} />
      <Reading id="i" unit="A" colour="--a" value={fmt('iset', d.i)} below={t.read.limit(fmt('iset', d.iset))} />
      <Reading id="p" unit="W" colour="--w" value={d.p.toFixed(2)} below={t.read.upTo((d.vset * d.iset).toFixed(1))} />
    </div>
    <div id="low">
      <p id="say"><span id="mode" class={look}>{mode}</span><span id="why" role="status">{say}</span></p>
      <dl id="tot">
        <div><dt>{t.read.on}</dt><dd id="ton">{seen.value && (d.on ? hms(d.ton) : '–')}</dd></div>
        <div><dt>{t.read.charge}</dt><dd id="ah">{seen.value && `${d.ah.toFixed(3)} Ah`}</dd></div>
        <div><dt>{t.read.energy}</dt><dd id="wh">{seen.value && `${d.wh.toFixed(2)} Wh`}</dd></div>
      </dl>
    </div>
  </section>;
}
