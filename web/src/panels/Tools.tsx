import { useSignal } from '@preact/signals';
import { useRef } from 'preact/hooks';
import { dev } from '../state/supply';
import { t } from '../text/en';
import { AutoOff } from './AutoOff';
import { Presets } from './Presets';
import { Sequence } from './Sequence';
import '../styles/tools.css';

const TABS = ['pre', 'auto', 'seq'] as const;

export function Tools() {
  const open = useSignal<(typeof TABS)[number]>('pre'), list = useRef<HTMLDivElement>(null), d = dev.value;
  const active = { pre: false, auto: d.auto.some(a => a[0]), seq: d.armed || d.seq[0] >= 0 };
  return <div id="tools">
    <div class="tabs" role="tablist" ref={list}>{TABS.map((id, n) =>
      <button key={id} role="tab" data-t={id} class={active[id] ? 'act' : ''} aria-selected={open.value == id} tabIndex={open.value == id ? 0 : -1}
        onClick={() => { open.value = id; }}
        onKeyDown={e => {
          const by = { ArrowRight: 1, ArrowLeft: 2 }[e.key];
          if (!by) return;
          const next = (n + by) % 3;
          open.value = TABS[next];
          (list.current!.children[next] as HTMLElement).focus();
        }}>{t.tabs[id]}</button>)}
    </div>
    <div id="pre" role="tabpanel" hidden={open.value != 'pre'}><Presets /></div>
    <div id="auto" role="tabpanel" hidden={open.value != 'auto'}><AutoOff /></div>
    <div id="seq" role="tabpanel" hidden={open.value != 'seq'}><Sequence /></div>
  </div>;
}
