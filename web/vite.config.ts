import { defineConfig, type Plugin } from 'vite';

// npm run dev: the page with a simulated supply. BOARD=rk6006.local npm run dev: with a real one.
// npm run build: the page for the board, one file. npm run demo: one file with the simulated supply.
const board = process.env.BOARD;

const useFake: Plugin = {
  name: 'use-fake',
  transformIndexHtml: { order: 'pre', handler: html => html.replace('/src/main.ts', '/fake/main.tsx') },
};

const oneFile: Plugin = {
  name: 'one-file',
  enforce: 'post',
  generateBundle(_, bundle) {
    const html = bundle['index.html'];
    if (html?.type != 'asset') throw Error('no index.html in the build');
    let page = String(html.source);
    for (const [name, f] of Object.entries(bundle)) {
      if (f == html) continue;
      const code = f.type == 'chunk' ? f.code.replaceAll('</script', '<\\/script') : String(f.source);
      const tag = f.type == 'chunk' ? new RegExp(`<script[^>]*src="[^"]*${name}"[^>]*></script>`) : new RegExp(`<link[^>]*href="[^"]*${name}"[^>]*>`);
      if (!tag.test(page)) throw Error(`${name} is not used by the page`);
      page = page.replace(tag, () => (f.type == 'chunk' ? `<script type="module">${code}</script>` : `<style>${code}</style>`));
      delete bundle[name];
    }
    html.source = page;
  },
};

export default defineConfig(({ command, mode }) => {
  const fake = mode == 'demo' || (command == 'serve' && !board);
  return {
    plugins: [fake && useFake, oneFile],
    build: { outDir: mode == 'demo' ? 'dist-demo' : 'dist', assetsInlineLimit: 1e6, modulePreload: false,
      cssMinify: false }, // it moves font: behind font-variant-numeric, which undoes the equal digit widths,
    server: board ? { proxy: Object.fromEntries(['/api', '/scpi'].map(p => [p, { target: `http://${board}`, changeOrigin: true }])) } : {},
  };
});
