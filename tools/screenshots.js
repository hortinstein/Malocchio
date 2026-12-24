import { chromium } from 'playwright'
import { serve } from './serve.js'
import { mkdirSync } from 'node:fs'
const browser = await chromium.launch({
  executablePath: process.env.CHROME,
  args: ['--enable-unsafe-swiftshader'],
})
const server = await serve()
try {
  const page = await browser.newPage({ viewport: { width: 1440, height: 900 } })
  const errors = []
  page.on('pageerror', (e) => {
    errors.push(e)
    console.error(e)
  })
  page.on('console', (m) => {
    if (m.type() === 'error') {
      errors.push(m.text())
      console.error(m.text())
    }
  })
  await page.goto('http://127.0.0.1:' + server.address().port)
  await page.waitForSelector('#name:not(:empty)', { timeout: 10000 })
  await page.evaluate(() => document.fonts.ready)
  mkdirSync('screenshots', { recursive: true })
  async function shot(name) {
    await page.waitForTimeout(500)
    await page.screenshot({ path: 'screenshots/' + name + '.png' })
  }
  await shot('chapel')
  await page.keyboard.press('g')
  await page.waitForSelector('#weapon[hidden]', { state: 'attached' })
  await shot('isometric')
  await page.keyboard.press('g')
  await page.keyboard.press('h')
  await shot('controls')
  await page.keyboard.press('h')
  await page.keyboard.press('f')
  await page.waitForFunction(() => document.querySelector('#mana span').textContent.startsWith('34'))
  await page.keyboard.press('w')
  await page.waitForTimeout(350)
  await page.keyboard.press('w')
  await shot('encounter')
  await page.keyboard.press('h')
  await page.click('#reset')
  await page.keyboard.press('m')
  await page.waitForSelector('#chart')
  await page.keyboard.press('m')
  await page.click('#scene')
  await page.waitForFunction(() => document.pointerLockElement?.id === 'scene')
  await page.mouse.click(500, 400, { button: 'right' })
  await page.waitForFunction(() => document.querySelector('#mana span').textContent.startsWith('34'))
  await page.keyboard.press('Control')
  await page.waitForFunction(() => !document.pointerLockElement)
  if (errors.length) throw new Error(errors.join('\n'))
} finally {
  server.close()
  await browser.close()
}
