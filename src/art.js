import * as T from 'three'

export function seeded(seed) {
  return () => (seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0) / 4294967296
}
export function paint(width, height, draw) {
  const c = document.createElement('canvas')
  c.width = width
  c.height = height
  draw(c.getContext('2d'), width, height)
  const texture = new T.CanvasTexture(c)
  texture.magFilter = T.NearestFilter
  texture.wrapS = texture.wrapT = T.RepeatWrapping
  return texture
}

export function masonry(floor = false, trim = false) {
  const rand = seeded(floor ? 42 : 117)
  return paint(256, 256, (g, w, h) => {
    g.fillStyle = '#201f21'
    g.fillRect(0, 0, w, h)
    const rows = trim ? 1 : floor ? 4 : 6,
      cols = trim ? 1 : floor ? 4 : 3
    for (let j = 0; j < rows; j++)
      for (let i = 0; i < cols; i++) {
        const W = w / cols,
          H = h / rows
        const x = Math.round(i * W + (j % 2 && !floor ? W / 2 : 0)),
          y = Math.round(j * H)
        const v = (floor ? 87 : 107) + Math.floor(rand() * 40)
        for (const shift of [0, -w]) {
          g.save()
          g.translate(x + shift, y)
          const d = trim ? 0 : 2 + rand() * 6
          g.beginPath()
          g.moveTo(1, d)
          g.lineTo(d, 1)
          g.lineTo(W - d, 1)
          g.lineTo(W - 1, d)
          g.lineTo(W - 1, H - 2)
          g.lineTo(1 + d, H - 1)
          g.lineTo(1, H - d)
          g.closePath()
          g.clip()
          g.fillStyle = 'rgb(' + v + ',' + v + ',' + (v + 3) + ')'
          g.fillRect(0, 0, W, H)
          if (!trim) {
            g.strokeStyle = '#ded6c17a'
            g.lineWidth = 3
            g.stroke()
            g.fillStyle = '#18162290'
            g.fillRect(0, H - 4, W, 4)
            g.fillRect(W - 3, 0, 3, H)
            if (rand() < 0.38) {
              g.strokeStyle = '#19191d99'
              g.lineWidth = 1
              let a = rand() * W
              g.beginPath()
              g.moveTo(a, 0)
              for (let t = 1; t < 7; t++) g.lineTo((a += rand() * 11 - 5), t * 3)
              g.stroke()
            }
          }
          g.restore()
        }
      }
    for (let size = 24; size > 0; size = Math.floor(size * 0.55)) {
      for (let i = 0; i < 80000 / size / size; i++) {
        g.fillStyle = rand() > 0.46 ? '#13111b24' : '#ede7c31d'
        g.fillRect(
          Math.floor(rand() * w),
          Math.floor(rand() * h),
          rand() * size + 1,
          rand() * size * 0.65 + 1,
        )
      }
    }
  })
}
export const glowMap = () =>
  paint(128, 128, (g) => {
    const r = g.createRadialGradient(64, 64, 0, 64, 64, 64)
    for (const [x, a] of [
      [0, 1],
      [0.09, 0.78],
      [0.25, 0.35],
      [0.6, 0.09],
      [1, 0],
    ])
      r.addColorStop(x, 'rgba(255,255,255,' + a + ')')
    g.fillStyle = r
    g.fillRect(0, 0, 128, 128)
  })
export function banner() {
  return paint(96, 224, (g, w, h) => {
    const rand = seeded(18)
    for (let x = 0; x < w; x++) {
      const shade = 114 + 27 * Math.cos(x * 0.29) + 10 * Math.cos(x * 0.55)
      g.fillStyle = 'rgb(' + shade + ',13,23)'
      g.fillRect(x, 0, 1, h - Math.abs(x - 48) * 0.88 - rand() * 8)
    }
    g.strokeStyle = '#e2ad57'
    g.lineWidth = 2
    for (const n of [6, 10]) {
      g.beginPath()
      g.moveTo(n, 0)
      g.lineTo(n, 178 - n)
      g.lineTo(48, 210 - n)
      g.lineTo(96 - n, 178 - n)
      g.lineTo(96 - n, 0)
      g.stroke()
    }
    g.translate(48, 81)
    for (const r of [21, 24]) {
      g.beginPath()
      g.arc(0, 0, r, 0, 7)
      g.stroke()
    }
    g.fillStyle = '#edbf75'
    for (let i = 0; i < 8; i++) {
      const len = i === 0 ? 64 : i === 4 ? 54 : i % 2 ? 29 : 36
      g.fill(new Path2D('M0 4 L-5 16 L0 ' + len + ' L5 16 Z'))
      g.rotate(Math.PI / 4)
    }
    g.fill(new Path2D('M-11 0L0 -10L11 0L0 10Z'))
    g.fillStyle = '#780d12'
    g.beginPath()
    g.arc(0, 0, 5, 0, 7)
    g.fill()
    g.fillStyle = '#20091750'
    for (let i = 0; i < 3800; i++) g.fillRect(rand() * 96 - 48, rand() * 209 - 81, 1, 2)
  })
}
export function glass() {
  return paint(256, 256, (g) => {
    g.translate(128, 128)
    g.fillStyle = '#0c1119'
    g.beginPath()
    g.arc(0, 0, 128, 0, 7)
    g.fill()
    const rand = seeded(40)
    for (let i = 0; i < 16; i++) {
      g.fillStyle = i % 2 ? '#52aeb8' : '#44869e'
      g.strokeStyle = '#182636'
      g.lineWidth = 3
      const p = new Path2D('M0 18Q-35 81 0 110Q35 81 0 18Z')
      g.fill(p)
      g.stroke(p)
      g.fillStyle = '#acefdd'
      g.fill(new Path2D('M0 37L-6 76L0 98L6 76Z'))
      g.rotate(Math.PI / 8)
    }
    for (const r of [15, 22, 63, 110, 116, 121]) {
      g.strokeStyle = r % 2 ? '#16121e' : '#a2cdac'
      g.lineWidth = r % 2 ? 4 : 2
      g.beginPath()
      g.arc(0, 0, r, 0, 7)
      g.stroke()
    }
    for (let i = 0; i < 1200; i++) {
      const a = rand() * 6.29,
        r = rand() * 120
      g.fillStyle = '#050c2c59'
      g.fillRect(Math.sin(a) * r, Math.cos(a) * r, 3, 4)
    }
  })
}
export function figure(kind) {
  return paint(96, 128, (g) => {
    const path = (c, d) => {
      g.fillStyle = c
      g.fill(new Path2D(d))
    }
    const gold = '#d6a752',
      dark = '#160f1a',
      silver = '#a7a2a1'
    if (kind === 'chest' || kind === 'object') {
      path(dark, 'M6 128V76Q7 62 22 61H76Q90 63 90 76V128Z')
      g.fillStyle = '#783917'
      g.fillRect(9, 74, 78, 50)
      g.fillStyle = gold
      for (const y of [72, 91, 120]) g.fillRect(9, y, 78, 4)
      for (const x of [15, 76]) g.fillRect(x, 70, 5, 54)
      g.fillRect(40, 88, 16, 15)
      g.fillStyle = dark
      g.fillRect(46, 94, 4, 6)
      return
    }
    if (kind === 'item' || kind === 'relic') {
      path(gold, 'M48 66L70 91L48 120L26 91Z')
      path('#ffeeb0', 'M48 74L57 91L48 111L39 91Z')
      return
    }
    // Torn robes, pauldrons and a lantern staff.
    path(
      dark,
      'M12 125L26 72L19 81L8 98L14 50L29 34L32 16L44 3L58 15L63 35L73 45L84 82L63 72L78 126L59 120L51 128L35 122L21 127Z',
    )
    const cloth = kind === 'npc' ? '#316771' : '#88242b'
    for (let i = 0; i < 2; i++) {
      g.save()
      if (i) {
        g.translate(88, 0)
        g.scale(-1, 1)
      }
      path(cloth, 'M44 5L32 18L26 41L22 51L33 44L41 51L32 35L36 23L44 17Z')
      path('#d07749', 'M43 8L33 20L29 36L37 19Z')
      path('#4b4048', 'M28 38L11 51L13 62L34 55L38 47Z')
      path(gold, 'M26 39L11 49L10 56L19 48L33 45Z')
      path(silver, 'M33 24L44 19L44 38L39 36L39 33L34 31Z')
      path(dark, 'M33 25L42 26L40 30L36 30Z')
      path('#ff5c28', 'M35 26L41 27L39 29L36 28Z')
      path(cloth, 'M31 60L39 66L30 103L32 119L19 120Z')
      path('#cf8752', 'M38 58L42 66L34 104L28 112L36 94L39 68Z')
      g.restore()
    }
    path(gold, 'M25 62H63V68H25ZM41 44L48 49L44 56L39 49Z')
    path('#a37a4f', 'M76 127L79 32L82 32L79 127Z')
    path(gold, 'M80 13L91 33L80 49L69 33Z')
    path('#ff460c', 'M80 19L87 32L80 43L73 32Z')
    path('#fff19f', 'M80 22L83 33L80 38L77 32Z')
    path(silver, 'M74 68L84 65V74L74 76Z')
  })
}
