import { useSignal } from '@preact/signals';
import { useLayoutEffect, useRef } from 'preact/hooks';

/** The size of an element, kept up to date. */
export function useSize<T extends Element>() {
  const ref = useRef<T>(null), size = useSignal({ W: 0, H: 0 });
  useLayoutEffect(() => {
    const el = ref.current!, read = () => { size.value = { W: el.clientWidth, H: el.clientHeight }; };
    const watch = new ResizeObserver(read);
    read();
    watch.observe(el);
    return () => watch.disconnect();
  }, []);
  return { ref, size };
}
