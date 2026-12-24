import assert from 'node:assert/strict'
import { mkdir } from 'node:fs/promises'

// This callback only sends WASD input. The regular adapter and engine still
// decide whether a requested step is possible. Replan at each tile to account
// for the limited visible area around the character.
export function walkToTile([goalX, goalZ]) {
  const exchange = Module.malocchio
  let last = -1
  let held = []
  function press(keys) {
    for (const key of held) window.dispatchEvent(new KeyboardEvent('keyup', { key, code: 'Key' + key }))
    held = keys
    for (const key of held)
      window.dispatchEvent(new KeyboardEvent('keydown', { key, code: 'Key' + key }))
  }
  Module.malocchio = (cells, ...args) => {
    const [width, , x, z, , , , , level] = args
    if (level || (x === goalX && z === goalZ)) {
      press([])
      Module.malocchio = exchange
    } else if (last !== z * width + x) {
      last = z * width + x
      const free = (a, b) => [0, 7, 5].includes(cells[b * width + a])
      const queue = [[x, z, null]]
      const seen = new Set([last])
      let choice,
        score = Infinity
      for (const [i, j, first] of queue) {
        const distance = Math.hypot(i - goalX, j - goalZ)
        if (distance < score) {
          score = distance
          choice = first
        }
        for (const du of [-1, 0, 1])
          for (const dv of [-1, 0, 1]) {
            const a = i + du,
              b = j + dv,
              k = b * width + a
            if (!seen.has(k) && free(a, b) && free(i, b) && free(a, j)) {
              queue.push([a, b, first || [du, dv]])
              seen.add(k)
            }
          }
      }
      const [a, b] = choice || [0, 0]
      press([a < 0 ? 'A' : a > 0 ? 'D' : '', b < 0 ? 'W' : b > 0 ? 'S' : ''].filter(Boolean))
    }
    return exchange(cells, ...args)
  }
}

export async function checkCathedral(page) {
  await mkdir('review', { recursive: true })
  const capture = (name) => page.screenshot({ path: 'review/' + name + '.png' })
  await page.keyboard.press('g')
  await page.waitForSelector('main.live')
  await page.evaluate(walkToTile, [25, 29])
  await page.waitForFunction(() => window.playerTile.level === 1, null, { timeout: 120000 })
  await page.waitForTimeout(1250)
  assert.ok(await page.isVisible('main.live'), 'Lost camera across level change')
  for (let n = 0; n < 3; n++) {
    await page.keyboard.press('s')
    await page.waitForTimeout(575)
  }
  const start = await page.evaluate(() => window.playerTile)
  await capture('entrance')
  // Pair the first-person equipment with its native inventory at the same tile.
  await page.keyboard.press('i')
  await page.waitForSelector('main.live.native-input')
  await page.waitForTimeout(400)
  await capture('equipment')
  await page.keyboard.press('i')
  await page.waitForSelector('main.live:not(.native-input)')
  await page.waitForTimeout(350)
  await capture('equipped')
  const equipped = await page.evaluate(() => window.playerTile)
  assert.deepEqual([equipped.x, equipped.z], [start.x, start.z])
  await page.keyboard.down('ArrowRight')
  await page.waitForTimeout(235)
  await page.keyboard.up('ArrowRight')
  await capture('east')
  await page.keyboard.down('ArrowLeft')
  await page.waitForTimeout(510)
  await page.keyboard.up('ArrowLeft')
  await capture('arcade')
  await page.keyboard.press('g')
  await page.waitForSelector('main', { state: 'hidden' })
  await page.waitForTimeout(300)
  await capture('isometric')
  const end = await page.evaluate(() => window.playerTile)
  assert.deepEqual([end.level, end.x, end.z], [1, start.x, start.z])
  console.log('Switched views at the cathedral entrance. Review images in review/.')
}
