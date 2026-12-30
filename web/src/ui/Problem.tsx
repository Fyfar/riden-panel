import { error } from '../state/supply';
import { t } from '../text/en';

/** What went wrong last. It covers the header, so it can be closed. */
export const Problem = ({ id }: { id?: string }) => <div id={id} class="err" hidden={!error.value}>
  <p role="alert">{error}</p><button type="button" onClick={() => { error.value = ''; }}>{t.error.close}</button>
</div>;
