import { api } from './api';

/** The version inside a firmware file for this chip, null if it is something else. */
export function imageVersion(file: Uint8Array, chip: string) {
  if (file[0] != 0xe9) return null; // every ESP image starts with it
  return new TextDecoder('latin1').decode(file).match(`riden-panel:${chip}:([\\w.+-]{1,24}):`)?.[1] ?? null;
}

const TABLE = Array.from({ length: 256 }, (_, n) => {
  let c = n << 24;
  for (let k = 0; k < 8; k++) c = c & 0x80000000 ? (c << 1) ^ 0x04c11db7 : c << 1;
  return c;
});
/** The same checksum as crc32() in the ESP8266 core: CRC-32/MPEG-2. */
export function crc32(data: Uint8Array) {
  let c = 0xffffffff;
  for (const x of data) c = (c << 8) ^ TABLE[((c >>> 24) ^ x) & 255];
  return c >>> 0;
}

/** Sends the file; the board checks it, then restarts. progress: 0 to 1. */
export async function install(file: Uint8Array<ArrayBuffer>, progress: (part: number) => void) {
  await api('update/start', { size: String(file.length), crc: String(crc32(file)) });
  await new Promise<void>((done, fail) => {
    const x = new XMLHttpRequest(); // fetch can't report how much has been sent
    x.open('POST', '/api/update');
    x.setRequestHeader('X-Panel', '1');
    x.setRequestHeader('Content-Type', 'application/octet-stream');
    x.timeout = 120000;
    x.upload.onprogress = e => progress(e.loaded / file.length);
    x.onload = () => (x.status == 200 ? done() : fail(Error(x.responseText)));
    x.onerror = x.ontimeout = () => fail(Error('the connection was lost'));
    x.send(file);
  });
}

/** Resolves once the board has restarted; false if it doesn't come back within a minute. */
export async function restarted() {
  for (const end = Date.now() + 60000; Date.now() < end;) { // an attempt can take 9 s by itself
    await new Promise(r => setTimeout(r, 1000));
    try {
      if ((await (await api('state')).json()).uptime < 30) return true;
    } catch {}
  }
  return false;
}

const SITE = 'https://fyfar.github.io/riden-panel/';

export function newer(a: string, b: string) {
  const x = a.split('.').map(Number), y = b.split('.').map(Number);
  for (let n = 0; n < 3; n++) if (x[n] != y[n]) return (x[n] ?? 0) > (y[n] ?? 0);
  return false;
}

/** The published firmware for this chip if it is newer than the installed version, else null. */
export async function published(installed: string, chip: string) {
  const get = async (name: string) => {
    const r = await fetch(SITE + name, { cache: 'no-cache', signal: AbortSignal.timeout(30000) });
    if (!r.ok) throw Error(String(r.status));
    return r;
  };
  if (!newer((await (await get('manifest.json')).json()).version, installed)) return null;
  return new Uint8Array(await (await get(chip == 'esp8266' ? 'firmware.bin' : `firmware-${chip}.bin`)).arrayBuffer());
}
