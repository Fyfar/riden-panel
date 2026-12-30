import { useSignal } from '@preact/signals';
import type { ComponentChildren } from 'preact';

type Props = {
  id?: string;
  class?: string;
  hidden?: boolean;
  disabled?: boolean;
  /** Under way for another reason than a press of this button. */
  busy?: boolean;
  act: () => unknown;
  children: ComponentChildren;
};

/** A button that shows it is waiting for the board and ignores presses until then. It keeps the keyboard focus meanwhile. */
export function Act({ act, busy, children, class: look = '', ...rest }: Props) {
  const running = useSignal(false), wait = running.value || !!busy;
  return <button type="button" {...rest} class={wait ? `${look} wait`.trim() : look} aria-disabled={wait} aria-busy={wait}
    onClick={async () => {
      if (wait) return;
      running.value = true;
      try {
        await act();
      } finally {
        running.value = false;
      }
    }}>{children}</button>;
}
