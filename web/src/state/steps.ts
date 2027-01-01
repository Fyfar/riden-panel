import { effect, signal } from '@preact/signals';
import type { Step } from '../api';
import { off } from '../steps';
import { read, type Content } from '../stepsfile';
import { dev, loadSteps, saving, steps, tell } from './supply';

/** The editor is open, in place of the chart. */
export const editing = signal(false);
/** Steps from a file, until the user accepts them. The board doesn't know them. */
export const imported = signal<Step[] | null>(null);
/** What is wrong with the file that was picked last. */
export const refused = signal<Exclude<Content, { steps: Step[] }> | null>(null);
/** What comes at the end of the next run, as the board numbers it. */
export const atEnd = signal(0);
export const ENDS = ['ONCE', 'LOOP', 'KEEP'];

/** All steps in one line, so the board takes all of them or none. */
const list = () => `:SEQ:CLE${steps.value.map(q => `;ADD ${off(q) ? `OFF,${q[3]}` : q.join()}`).join('')}`;
let last: Promise<unknown> = Promise.resolve(), edits = 0;
/** Whether the edits under way have reached the board. */
export const kept = async () => !saving.value || !!await last;

/** The board keeps every edit, one after the other. That starts nothing. */
export function keep(next: Step[]) {
  const mine = ++edits;
  steps.value = next;
  saving.value++;
  const done = last.then(async () => {
    const ok = await tell(list());
    saving.value--;
    if (!ok && mine == edits) loadSteps(); // show what the board has
    return ok;
  });
  last = done;
  return done;
}

export async function pick(file: File) {
  const found: Content = file.size > 1e5 ? { wrong: 'file' } : read(await file.text());
  if ('steps' in found) [imported.value, refused.value] = [found.steps, null];
  else refused.value = found;
}

export async function accept() {
  const from = imported.value!;
  imported.value = null;
  if (!await keep(from)) imported.value = from;
}

// Then the chart matters, whoever has started it.
effect(() => { if (dev.value.seq[0] >= 0) editing.value = false; });
