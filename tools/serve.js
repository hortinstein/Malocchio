import { installLobby } from './lobby.js'
import { createServer } from 'node:http'
import { readFile } from 'node:fs/promises'
import { pathToFileURL } from 'node:url'
const mime = {
  html: 'text/html',
  js: 'text/javascript',
  wasm: 'application/wasm',
  data: 'application/octet-stream',
  md: 'text/plain',
}
export function serve(port = 0) {
  const server = createServer(async (req, res) => {
    const name = req.url.split('?')[0]
    const path = name === '/' ? '/index.html' : name
    if (!/^\/(index\.html|relay-worker\.js|engine\/[A-Za-z0-9_-]+\.(js|wasm|data|md))$/.test(path)) {
      res.writeHead(404).end()
      return
    }
    try {
      const bytes = await readFile(new URL('../dist' + path, import.meta.url))
      res.writeHead(200, {
        'Content-Type': mime[path.split('.').pop()],
        'Cross-Origin-Opener-Policy': 'same-origin',
        'Cross-Origin-Embedder-Policy': 'require-corp',
        'Cache-Control': 'no-store',
      })
      res.end(bytes)
    } catch {
      res.writeHead(404).end()
    }
  })
  installLobby(server)
  return new Promise((resolve) => server.listen(port, '127.0.0.1', () => resolve(server)))
}
if (import.meta.url === pathToFileURL(process.argv[1]).href) {
  const server = await serve(Number(process.env.PORT || 3000))
  const url = 'http://127.0.0.1:' + server.address().port
  console.log('Open the live camera at ' + url + '/?live or the control study at ' + url)
}
