import { effect } from '@preact/signals';
import { render, type ComponentChildren } from 'preact';
import './styles/base.css';
import './styles/layout.css';
import { Editor } from './panels/Editor';
import { Footer } from './panels/Footer';
import { Header } from './panels/Header';
import { OpMap } from './panels/OpMap';
import { Output } from './panels/Output';
import { Readings } from './panels/Readings';
import { Setpoints } from './panels/Setpoints';
import { Settings } from './panels/Settings';
import { Trend } from './panels/Trend';
import { connect, link } from './state/supply';
import { Problem } from './ui/Problem';

declare const themeOf: () => string; // from index.html
declare const paint: (theme: string) => void;

/** What needs the supply. The chart and the logs don't. */
const Controls = ({ children }: { children: ComponentChildren }) => <div id="ctl" inert={!link.value.ok}>{children}</div>;

/** extra: something to add to the header, for the demo. */
export function start(extra?: ComponentChildren) {
  render(<>
    <Header extra={extra} />
    <Problem id="err" />
    <main>
      <Readings />
      <Controls><Output /><Setpoints /><OpMap /></Controls>
      <Trend />
      <Editor />
    </main>
    <Footer />
    <Settings />
  </>, document.body);
  effect(() => { document.body.classList.toggle('off', !link.value.ok); });
  matchMedia('(prefers-color-scheme:light)').onchange = () => paint(themeOf());
  connect();
}
