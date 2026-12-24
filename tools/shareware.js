// End-to-end check using the unmodified shareware data in a fresh browser profile.
import assert from 'node:assert/strict'
import { mkdir, readFile } from 'node:fs/promises'
import { resolve } from 'node:path'
import { chromium } from 'playwright'
import { serve } from './serve.js'
import { checkCathedral, walkToTile } from './cathedral.js'

if (!process.argv[2]) throw Error('Run npm run shareware -- /path/to/spawn.mpq')
const browser = await chromium.launch({
  executablePath: process.env.CHROME,
  args: ['--enable-unsafe-swiftshader'],
})
const server = await serve()
try {
  const page = await browser.newPage({ viewport: { width: 960, height: 600 } })
  const errors = []
  page.on('pageerror', (error) => {
    errors.push(error)
    console.error(error)
  })
  const cathedral = process.argv.includes('--cathedral')
  const url = 'http://127.0.0.1:' + server.address().port
  await page.goto(cathedral ? url + '/?live' : url)
  if (cathedral) {
    await page.waitForSelector('dialog.launcher #load')
    await page.check('#recordLog')
  } else {
    await page.keyboard.press('h')
    await page.click('summary')
  }
  await page.setInputFiles('#mpq', resolve(process.argv[2]))
  await page.waitForFunction(() => window.Module?.calledRun)
  // Observe the actual exchange. Pass every argument and command through unchanged.
  await page.evaluate(() => {
    const forward = Module.malocchio
    Module.malocchio = (cells, ...args) => {
      const [, , x, z, hp, , , , level] = args
      window.playerTile = { x, z, hp, level }
      return forward(cells, ...args)
    }
  })
  // Default English menus, first Warrior, Normal difficulty.
  await page.waitForTimeout(3000)
  for (const key of ['Enter', 'Enter', 'm', 'a', 'l', 'o', 'Enter', 'Enter']) {
    await page.keyboard.press(key)
    await page.waitForTimeout(key === 'Enter' ? 750 : 120)
  }
  await page.waitForFunction(() => window.playerTile?.hp > 0)
  const before = await page.evaluate(() => window.playerTile)
  console.log('Spawned in Tristram', before)
  assert.equal(before.level, 0)
  await page.waitForTimeout(1400)
  // Compare the actual panel, excluding the neck of each orb that overlaps
  // the world. A live switch must change the world and leave this region intact.
  const panel = () => page.screenshot({ clip: { x: 80, y: 450, width: 800, height: 150 } })
  const world = () => page.screenshot({ clip: { x: 80, y: 0, width: 800, height: 390 } })
  const originalPanel = await panel()
  const originalWorld = await world()
  await page.keyboard.press('g')
  await page.waitForSelector('main', { state: 'visible' })
  await page.waitForFunction(() =>
    document.querySelector('main').style.getPropertyValue('--view-height'),
  )
  await page.waitForTimeout(1100)
  assert.ok(await page.isVisible('main'))
  assert.ok((await panel()).equals(originalPanel), 'Native panel changed')
  assert.ok(!(await world()).equals(originalWorld), 'Camera did not change the world')
  assert.equal(await page.isVisible('#weapon'), false)
  console.log('Native panel identical. Viewport changed.')
  await page.keyboard.press('i')
  await page.waitForSelector('main.native-input', { state: 'attached' })
  await page.keyboard.press('i')
  await page.waitForSelector('main.native-input', { state: 'detached' })
  await page.click('#scene')
  await page.waitForTimeout(300)
  console.log('Pointer capture', await page.evaluate(() => document.pointerLockElement?.id))
  // Record the render poses independently from the discrete command tiles.
  await page.evaluate(() => {
    const getPose = Module.malocchioCamera
    window.steps = []
    Module.malocchioCamera = (...args) => {
      const pose = getPose(...args)
      if (pose && window.steps) window.steps.push([pose[0], pose[1], pose[5]])
      return pose
    }
  })
  await page.keyboard.press('w')
  await page.waitForFunction((z) => window.playerTile.z < z, before.z)
  const after = await page.evaluate(() => window.playerTile)
  assert.equal(after.z, before.z - 1)
  assert.equal(after.x, before.x)
  await page.waitForFunction(({ z }) => window.steps.at(-1)?.[1] === z, after)
  await page.waitForTimeout(150)
  const poses = await page.evaluate(() => {
    const result = window.steps
    window.steps = null
    return result
  })
  assert.ok(
    poses.some(([, z]) => z < before.z && z > after.z),
    'Missing sub-tile movement',
  )
  let previous = before.z
  for (const [x, z] of poses) {
    assert.equal(x, before.x)
    assert.ok(z <= previous && z >= after.z, 'Camera reversed or overshot')
    previous = z
  }
  assert.deepEqual(poses.at(-1), [after.x, after.z, 0])
  console.log('Camera reached the destination without drift', poses.length, 'samples')
  assert.ok(await page.isVisible('main'))
  await page.keyboard.press('g')
  await page.waitForSelector('main', { state: 'hidden' })
  await page.waitForTimeout(500)
  assert.deepEqual(await page.evaluate(() => window.playerTile), after)
  console.log('Moved in first person and returned to the native view', after)
  if (process.argv.includes('--town')) {
    await mkdir('review', { recursive: true })
    const shot = (name) => page.screenshot({ path: 'review/' + name + '.png' })
    await page.keyboard.press('g')
    await page.waitForSelector('main.live')
    await page.evaluate(walkToTile, [62, 66])
    await page.waitForFunction(() => window.playerTile.x === 62 && window.playerTile.z === 66)
    await page.waitForTimeout(800)
    await shot('forge')
    await page.keyboard.press('Control')
    await page.waitForFunction(() => !document.pointerLockElement)
    await page.waitForSelector('main.live:not(.native-input)')
    await page.waitForFunction(() => ((Module._MalocchioPick(0.5, 0.5) >>> 16) & 15) === 2)
    const infoBox = () => page.screenshot({ clip: { x: 361, y: 506, width: 238, height: 64 } })
    await page.mouse.move(690, 236)
    await page.waitForTimeout(350)
    await shot('forge-away')
    const blank = await infoBox()
    await page.mouse.move(477, 210)
    await page.waitForTimeout(350)
    await shot('forge-hover')
    assert.ok(!(await infoBox()).equals(blank), 'Missing native hover label')
    await page.mouse.move(690, 236)
    await page.waitForTimeout(350)
    assert.ok((await infoBox()).equals(blank), 'Hover label stayed after leaving the target')
    console.log('The native info box followed the first-person pointer.')
    // Clicking the distant smith neither opens his shop nor captures the mouse.
    await page.mouse.click(477, 210)
    await page.waitForTimeout(320)
    assert.ok(await page.isVisible('main.live:not(.native-input)'))
    assert.equal(await page.evaluate(() => !!document.pointerLockElement), false)
    await page.mouse.click(690, 236)
    await page.waitForFunction(() => document.pointerLockElement?.id === 'scene')
    const atForge = await page.evaluate(() => window.playerTile)
    await page.keyboard.press('Tab')
    await page.waitForTimeout(700)
    await page.waitForSelector('main.live:not(.native-input)')
    await shot('town-map')
    assert.deepEqual(await page.evaluate(() => window.playerTile), atForge)
    await page.keyboard.press('Tab')
    await page.waitForTimeout(400)
    await page.evaluate(walkToTile, [62, 64])
    await page.waitForFunction(() => window.playerTile.x === 62 && window.playerTile.z === 64)
    await page.waitForTimeout(750)
    if (!(await page.evaluate(() => document.pointerLockElement))) await page.click('#scene')
    await page.waitForFunction(() => document.pointerLockElement?.id === 'scene')
    await page.mouse.click(480, 220)
    await page.waitForSelector('main.live.native-input')
    await page.waitForTimeout(550)
    await shot('blacksmith-shop')
    assert.equal(await page.evaluate(() => !!document.pointerLockElement), false)
    await page.keyboard.press('Escape')
    await page.waitForSelector('main.live:not(.native-input)')
    await page.keyboard.press('Control')
    await page.waitForFunction(() => !document.pointerLockElement)
    // Find an off-centre visible point on the smith at this animation frame.
    const point = await page.evaluate(() => {
      const box = document.querySelector('#scene').getBoundingClientRect()
      for (const u of [0.55, 0.45, 0.53, 0.47]) {
        for (let v = 0.2; v < 0.8; v += 0.02) {
          if (((Module._MalocchioPick(u, v) >>> 16) & 15) === 2)
            return [box.x + box.width * u, box.y + box.height * v]
        }
      }
    })
    assert.ok(point, 'Expected a visible villager off center')
    await page.mouse.move(...point)
    await page.waitForTimeout(180)
    await shot('pointer-target')
    await page.mouse.click(...point)
    await page.waitForSelector('main.live.native-input')
    await page.waitForTimeout(400)
    await shot('pointer-shop')
    await page.keyboard.press('Escape')
    await page.waitForSelector('main.live:not(.native-input)')
    console.log('Free pointer opened the nearby shop and ignored the distant smith.')
    await page.keyboard.press('g')
    await page.waitForSelector('main', { state: 'hidden' })
    console.log('Opened map, clicked the blacksmith and closed his menu in first person.')
  }
  if (cathedral) {
    await checkCathedral(page)
    await page.keyboard.press('Alt+j')
    await page.waitForSelector('#journal')
    await page.screenshot({ path: 'review/session.png' })
    const downloaded = page.waitForEvent('download')
    await page.click('#exportLog')
    const report = JSON.parse(await readFile(await (await downloaded).path(), 'utf8'))
    assert.equal(report.multiplayer, false)
    assert.deepEqual(
      report.events.filter((e) => e.type === 'level').map((e) => e.level),
      [0, 1],
    )
    assert.equal(report.players[0].name.toLowerCase(), 'malo')
    assert.equal(report.totals.kills, 0)
    console.log('Session log captured town, Cathedral, hero and JSON export.')
  }
  assert.deepEqual(errors, [])
} finally {
  server.close()
  await browser.close()
}
