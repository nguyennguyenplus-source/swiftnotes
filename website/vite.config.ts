import { resolve } from 'node:path';
import { defineConfig } from 'vite';

export default defineConfig({
  base: './',
  build: {
    outDir: 'dist',
    assetsDir: 'assets',
    emptyOutDir: true,
    target: 'es2022',
    rollupOptions: {
      input: {
        main: resolve(__dirname, 'index.html'),
        en: resolve(__dirname, 'en.html'),
        vsScrble: resolve(__dirname, 'vs-scrble-ink.html'),
        vsXournalpp: resolve(__dirname, 'vs-xournalpp.html'),
        vsOnenote: resolve(__dirname, 'vs-onenote-goodnotes.html'),
        notFound: resolve(__dirname, '404.html'),
      },
    },
  },
  server: {
    port: 5173,
    strictPort: false,
  },
});
