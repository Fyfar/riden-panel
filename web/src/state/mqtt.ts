import { signal } from '@preact/signals';
import { api, Refused, type Mqtt } from '../api';
import { error } from './supply';
import { t } from '../text/en';

/** The broker's settings as saved on the board; undefined until read, null if that failed. */
export const mqtt = signal<Mqtt | null | undefined>(undefined);

export async function loadMqtt() {
  try {
    mqtt.value = await (await api('mqtt')).json();
  } catch {
    mqtt.value = null;
  }
}

/** Without pass the board keeps the one it has. */
export async function saveMqtt(form: Record<string, string>) {
  error.value = '';
  try {
    mqtt.value = await (await api('mqtt', form)).json();
    return true;
  } catch (e) {
    const text = (e as Error).message;
    error.value = e instanceof Refused ? t.error.refused(text) : t.error.unsure(text);
    return false;
  }
}
