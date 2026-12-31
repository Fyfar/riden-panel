import { useSignal } from '@preact/signals';
import { useEffect } from 'preact/hooks';
import { Act } from './Act';

/** Asks in the button itself: only a second press within a few seconds does it. A dialog would cover the output button. */
export function Sure({ id, label, ask, act, disabled }: { id: string; label: string; ask: string; act: () => unknown; disabled?: boolean }) {
  const asked = useSignal(false);
  useEffect(() => {
    if (!asked.value) return;
    const timer = setTimeout(() => { asked.value = false; }, 4000);
    return () => clearTimeout(timer);
  }, [asked.value]);
  return <Act id={id} class={asked.value ? 'sure' : ''} disabled={disabled} act={async () => {
    if (asked.value) await act();
    asked.value = !asked.value;
  }}>{asked.value ? ask : label}</Act>;
}
