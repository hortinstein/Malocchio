// Browser integration check with no game data. Stop before the engine's main()
// and use only the declared browser-side frame protocol for the input test.
import assert from 'node:assert/strict'
import { chromium } from 'playwright'
import { serve } from './serve.js'
const browser = await chromium.launch({
  executablePath: process.env.CHROME,
  args: ['--enable-unsafe-swiftshader'],
})
const server = await serve()
try {
  const page = await browser.newPage({ viewport: { width: 850, height: 520 } })
  page.setDefaultTimeout(12000)
  const errors = [],
    posts = []
  page.on('pageerror', (error) => {
    errors.push(error)
    console.error(error)
  })
  page.on('request', (req) => {
    if (!['GET', 'HEAD'].includes(req.method())) posts.push(req.url())
  })
  await page.route('**/engine/devilutionx.js', async (route) => {
    if (route.request().method() === 'GET')
      await page.evaluate(() => (window.Module.noInitialRun = true))
    await route.continue()
  })
  await page.goto('http://127.0.0.1:' + server.address().port + '/?live')
  assert.equal(await page.evaluate(() => crossOriginIsolated), true)
  await page.waitForSelector('dialog.launcher #load')
  assert.ok(await page.isHidden('main'))
  const upload = (buffer) =>
    page.setInputFiles('#mpq', { name: 'DIABDAT.MPQ', mimeType: 'application/octet-stream', buffer })
  await upload(Buffer.from('invalid'))
  await page.waitForFunction(() => document.querySelector('#loadText').textContent.includes('header'))
  await page.check('#recordLog')
  await upload(Buffer.from([77, 80, 81, 26, 1, 2, 3, 4]))
  await page.waitForFunction(
    () => window.Module?.calledRun && document.querySelector('#engineStatus').hidden,
  )
  assert.deepEqual(
    await page.evaluate(() => Array.from(Module.FS.readFile('/diabdat.mpq'))),
    [77, 80, 81, 26, 1, 2, 3, 4],
  )
  assert.ok(await page.evaluate(() => Module.FS.stat('/assets/ASSETS_VERSION').size))
  console.log('WASM initialized, packaged assets and synthetic local file mounted')
  await page.evaluate(() => {
    const cells = new Uint8Array(121)
    cells[5 * 11 + 5] = 3
    for (let i = 0; i < 11; i++) cells[i] = cells[i * 11] = cells[i * 11 + 10] = cells[110 + i] = 1
    window.commands = []
    window.interval = setInterval(() => {
      const cmd = Module.malocchio(cells, 11, 11, 5, 6, 72, 80, 9, 12, 2, 1, 0)
      if (cmd) window.commands.push(cmd)
    }, 50)
  })
  await page.waitForTimeout(250)
  await page.keyboard.press('g')
  await page.waitForSelector('main.live')
  await page.waitForFunction(() => document.pointerLockElement?.id === 'scene')
  await page.keyboard.press('Space')
  await page.waitForFunction(() => window.commands.length)
  assert.equal(await page.evaluate(() => window.commands[0]), (2 << 16) + (5 << 8) + 5)
  // A level load can interrupt both the world and controller callbacks.
  await page.evaluate(() => clearInterval(window.interval))
  await page.waitForSelector('main.live.native-input', { state: 'attached' })
  const pose = await page.evaluate(() => {
    const cells = new Uint8Array(121)
    Module.malocchio(cells, 11, 11, 8, 2, 72, 80, 9, 12, 3, 1, 0)
    return Module.malocchioCamera(800, 600, 440, false)
  })
  assert.deepEqual(pose.slice(0, 2), [8, 2])
  assert.equal(await page.locator('main.native-input').count(), 0)
  await page.keyboard.press('g')
  await page.waitForSelector('main', { state: 'hidden' })
  // Exercise the optional journal without gameplay data or an HTTP export.
  await page.evaluate(() => {
    const send = Module.malocchioEvent
    send({ type: 'start', multiplayer: false })
    const kill = send({
      type: 'kill',
      slot: 0,
      name: '<hero>',
      enemy: 'Skeleton',
      source: 'local',
      level: 1,
    })
    send({ type: 'drop', kill, item: 'Gold', quality: 'normal', gold: 20 })
    send({ type: 'end' })
  })
  await page.keyboard.press('Alt+j')
  await page.waitForSelector('#journal')
  assert.equal(await page.locator('#journal tbody td').first().textContent(), '<hero>')
  assert.equal(await page.locator('#journal tbody td').last().textContent(), '1')
  assert.equal(await page.locator('#goldTotal').textContent(), '20')
  assert.equal(await page.locator('#dropTotal').textContent(), '1')
  const save = page.waitForEvent('download')
  await page.keyboard.press('Alt+Shift+j')
  assert.match((await save).suggestedFilename(), /^malocchio-\d+\.json$/)
  await page.evaluate(() => Module.malocchioEvent({ type: 'start', multiplayer: true }))
  await page.waitForFunction(() => document.querySelector('#dropTotal').textContent === '0')
  await page.click('#hideLog')
  assert.ok(await page.isHidden('#journal'))
  assert.deepEqual(posts, [])
  assert.deepEqual(errors, [])
  console.log('Browser overlay toggled on and off, command returned, no uploads')
} finally {
  server.close()
  await browser.close()
}
