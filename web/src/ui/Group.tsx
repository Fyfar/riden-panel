import type { ComponentChildren } from 'preact';

/** Settings that are rarely needed, closed until someone opens them. */
export const Group = ({ id, title, children }: { id: string; title: string; children: ComponentChildren }) =>
  <details id={id}><summary>{title}</summary>{children}</details>;
