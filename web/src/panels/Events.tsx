import { file, type Entry } from '../events';
import { stamp } from '../rows';
import { counts, events } from '../state/events';
import { dev } from '../state/supply';
import { t } from '../text/en';
import { download } from '../ui/download';
import '../styles/events.css';

const say = (e: Entry) => t.events.say(e) + t.events.times(e.count, e.lasted, e.kind == 'gap');
const save = () => download(`riden events ${stamp(Date.now()).replaceAll(':', '-')}.txt`,
  file(events.value, say, [`Riden Panel ${dev.value.ver}`, t.events.requests(counts.value)]), 'text/plain');

/** Newest first. */
export function Events() {
  const all = events.value;
  return <>
    <p class="note dim">{t.events.hint}</p>
    {all.length ? <ol id="events" class="events" tabIndex={0} aria-label={t.events.title}>{[...all].reverse().map((e, k) =>
      <li key={all.length - k}><time>{stamp(e.t)}</time>{say(e)}</li>)}</ol> : <p class="note">{t.events.none}</p>}
    <p id="requests" class="note dim">{t.events.requests(counts.value)}</p>
    <button type="button" id="eventsave" disabled={!all.length} onClick={save}>{t.events.save}</button>
  </>;
}
