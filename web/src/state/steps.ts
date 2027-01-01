import { effect, signal } from '@preact/signals';
import type { Step } from '../api';
import { read, type Content } from '../stepsfile';
import { dev, loadSteps, steps, tell } from './supply';

/** The editor is open, in place of the chart. */
export const editing = signal(false);
/** Steps from a file, until the user accepts them. The board doesn't know them. */
export const imported = signal<Step[] | null>(null);
/** What is wrong with the file that was picked last. */
export const refused = signal<Exclude<Content, { steps: Step[] }> | null>(null);
/** What comes at the end of the next run, as the board numbers it. */
export const atEnd = signal(0);
export const ENDS = ['ONCE', 'LOOP', 'KEEP'];

export const list = () => `:SEQ:LIST ${steps.value.flat().join()}`;
let last: Promise<unknown> = Promise.resolve(), edits = 0;
/** When the last edit has reached the board. */
export const kept = () => last;

/** The board keeps every edit, one after the other. That starts nothing. */
export function keep(next: Step[]) {
  const mine = ++edits;
  steps.value = next;
  const done = last.then(async () => {
    const ok = await tell(list());
    if (!ok && mine == edits) { // show what the board has
      steps.value = [];
      loadSteps();
    }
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
