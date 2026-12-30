import type { RefObject } from 'preact';
import { useRef, useState } from 'preact/hooks';

type Props = {
  id: string;
  'aria-label': string;
  disabled?: boolean;
  value: number;
  /** Gets the typed text. The field shows it until this is done, then goes back to value. */
  commit: (text: string) => unknown;
  input?: RefObject<HTMLInputElement | null>;
};

/** A number field that new readings don't overwrite while someone types in it. */
export function Field({ value, commit, input, ...rest }: Props) {
  const [typed, setTyped] = useState<string | null>(null), sending = useRef(false);
  return <input {...rest} ref={input} inputMode="decimal" value={typed ?? String(value)}
    onInput={e => setTyped(e.currentTarget.value)}
    onChange={async e => {
      sending.current = true;
      setTyped(e.currentTarget.value);
      await commit(e.currentTarget.value);
      sending.current = false;
      setTyped(null);
    }}
    onBlur={() => { if (!sending.current) setTyped(null); }}
    onKeyDown={e => { if (e.key == 'Enter') e.currentTarget.blur(); }} />;
}
