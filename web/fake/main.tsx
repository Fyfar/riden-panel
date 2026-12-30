// The real page with a simulated supply: npm run dev, npm run demo, and the page checks.
import { setLoad } from './supply'; // first, it takes the place of the board
import { start } from '../src/app';

start(<label class="row sp" style="font-size:15px"><span class="dim">Demo with simulated values. Load</span>{' '}
  <select id="load" onChange={e => setLoad(e.currentTarget.value)}>
    <option value="vary">Changing at random</option><option value="res">10 Ω resistor</option><option value="short">Almost a short</option><option value="open">Nothing</option>
  </select></label>);
