import { build } from 'esbuild'
import { readFileSync as read, writeFileSync as write, mkdirSync } from 'node:fs'
const result = await build({
  entryPoints: ['src/app.js'],
  bundle: true,
  write: false,
  minify: true,
  loader: { '.svg': 'dataurl' },
  legalComments: 'inline',
})
const css = read('src/style.css', 'utf8').replace(
  'FONT',
  'data:font/woff2;base64,' +
    read('node_modules/@fontsource/cinzel/files/cinzel-latin-600-normal.woff2').toString('base64'),
)
const licenses = ['LICENSE', 'node_modules/three/LICENSE', 'node_modules/@fontsource/cinzel/LICENSE']
  .map((f) => read(f, 'utf8'))
  .join('\n')
mkdirSync('dist', { recursive: true })
write(
  'dist/index.html',
  read('src/index.html', 'utf8')
    .replace('/*STYLE*/', () => css)
    .replace('/*APP*/', () => result.outputFiles[0].text) +
    '\n<!--\n' +
    licenses +
    '\n-->',
)
write('dist/relay-worker.js', read('src/relay-worker.js'))
