import assert from 'node:assert/strict'
import { mkdirSync } from 'node:fs'
import { resolve } from 'node:path'
import { chromium } from 'playwright'
import { serve } from './serve.js'

if (!process.argv[2]) throw Error('Supply the path to spawn.mpq')
const dir = 'review/multiplayer'
mkdirSync(dir, { recursive: true })
const browser = await chromium.launch({
  executablePath: process.env.CHROME,
  args: [
    '--enable-unsafe-swiftshader',
    '--disable-background-timer-throttling',
    '--disable-renderer-backgrounding',
    '--disable-backgrounding-occluded-windows',
  ],
})
const server = await serve()
const pages = []
const errors = []
const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms))
const snap = async (p, s) => p.screenshot({ path: dir + '/' + s + '.png' })
async function keys(p, ...list) {
  for (const k of list) {
    await p.keyboard.press(k)
    await sleep(k === 'Enter' ? 850 : 160)
  }
}
const tile = (p, id) => p.evaluate((i) => Module._MalocchioPeerTile(i), id)
async function lookAtPeer(p, id) {
  const [self, other] = await Promise.all([tile(p, 1 - id), tile(p, id)])
  const yaw = Math.atan2((other >> 8) - (self >> 8), (self & 255) - (other & 255))
  await p.evaluate((yaw) => {
    document.querySelector('#scene').dispatchEvent(
      new MouseEvent('mousemove', {
        buttons: 1,
        movementX: Math.round(yaw / 0.00225),
        movementY: 90,
        bubbles: true,
      }),
    )
  }, yaw)
  await sleep(700)
}
try {
  for (let i = 0; i < 2; i++) {
    const p = await browser.newPage({ viewport: { width: 800, height: 600 } })
    pages.push(p)
    p.on('pageerror', (e) => {
      errors.push(e)
      console.error(e)
    })
    p.on('console', (m) => {
      if (/public .*multiplayer game|Registered town/.test(m.text())) console.log(i, m.text())
    })
    p.on('dialog', (d) => {
      errors.push(d.message())
      d.accept()
    })
    await p.goto('http://127.0.0.1:' + server.address().port + '/?live')
    await p.fill('#nickname', i ? 'Raven' : 'Ember')
    if (i) await p.fill('#code', await pages[0].inputValue('#invite'))
    await p.click(i ? '#joinRoom' : '#createRoom')
    await p.waitForSelector('#invite', { timeout: 5000 })
  }
  const [host, guest] = pages
  await host.getByText(/Raven/).waitFor()
  await snap(host, 'lobby')
  await Promise.all(
    pages.map(async (p, i) => {
      if (i === 0) await p.check('#recordLog')
      await p.setInputFiles('#mpq', resolve(process.argv[2]))
      await p.waitForFunction(() => window.Module?.calledRun)
      await sleep(4100)
      await keys(p, 'ArrowDown', 'Enter', 'Enter', ...(i ? 'raven' : 'ember'), 'Enter')
    }),
  )
  await keys(host, 'Enter', 'Enter', 'Enter')
  await host.waitForFunction(() => Module._MalocchioPlayers() === 1)
  await sleep(5000)
  await snap(guest, 'discovery')
  await keys(guest, 'ArrowDown', 'ArrowDown', 'Enter')
  for (const p of pages) await p.waitForFunction(() => Module._MalocchioPlayers() === 2)
  await sleep(4000)
  await snap(guest, 'guest-isometric')
  await keys(host, 'g')
  await host.waitForSelector('main.live')
  await lookAtPeer(host, 1)
  await snap(host, 'host-first-person')
  assert.equal(await guest.locator('main.live').count(), 0)
  await keys(guest, 'g')
  await guest.waitForSelector('main.live')
  await lookAtPeer(guest, 0)
  await snap(guest, 'guest-first-person')
  const before = await tile(host, 0)
  assert.equal(before, await tile(guest, 0))
  await host.keyboard.press('w', { delay: 100 })
  await host.waitForFunction((original) => Module._MalocchioPeerTile(0) !== original, before, {
    timeout: 9000,
  })
  await sleep(1200)
  const after = await tile(host, 0)
  assert.ok(after >= 0 && after !== before)
  await guest.waitForFunction((expected) => Module._MalocchioPeerTile(0) === expected, after, {
    timeout: 9000,
  })
  console.log('Both clients agree on host movement', before, after)
  await snap(guest, 'guest-after-move')
  await keys(host, 'g')
  await host.waitForSelector('main.live', { state: 'detached' })
  assert.equal(await guest.locator('main.live').count(), 1)
  await snap(host, 'host-isometric')
  // The host opted in. The guest's telemetry callback remains absent.
  assert.equal(await guest.evaluate(() => typeof Module.malocchioEvent), 'undefined')
  await keys(host, 'Alt+j')
  await host.waitForSelector('#journal')
  const roster = await host.locator('#journal tbody tr td:first-child').allTextContents()
  assert.deepEqual(roster.map((name) => name.toLowerCase()).sort(), ['ember', 'raven'])
  await snap(host, 'party-log')
  assert.deepEqual(errors, [])
} finally {
  await browser.close()
  server.close()
}
