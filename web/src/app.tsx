import { effect } from '@preact/signals';
import { render, type ComponentChildren } from 'preact';
import './styles/base.css';
import './styles/layout.css';
import { Footer } from './panels/Footer';
import { Header } from './panels/Header';
import { OpMap } from './panels/OpMap';
import { Output } from './panels/Output';
import { Readings } from './panels/Readings';
import { Setpoints } from './panels/Setpoints';
import { Settings } from './panels/Settings';
import { Trend } from './panels/Trend';
import { connect, error, link } from './state/supply';

declare const themeOf: () => string; // from index.html
declare const paint: (theme: string) => void;

const Problem = () => <p id="err" role="alert">{error}</p>;
const Main = ({ children }: { children: ComponentChildren }) => <main inert={!link.value.ok}>{children}</main>;

/** extra: something to add to the header, for the demo. */
export function start(extra?: ComponentChildren) {
  render(<>
    <Header extra={extra} />
    <Problem />
    <Main>
      <Readings />
      <div id="ctl"><Output /><Setpoints /><OpMap /></div>
      <Trend />
    </Main>
    <Footer />
    <Settings />
  </>, document.body);
  effect(() => { document.body.classList.toggle('off', !link.value.ok); });
  matchMedia('(prefers-color-scheme:light)').onchange = () => paint(themeOf());
  connect();
}
