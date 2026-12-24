import { initLobby } from './lobby.js'
import { act, canStep, clamp, demoWorld, direction, target, tickDemo } from './world.js'
import { createView } from './scene.js'
import { loadEngine, snapshot, pack } from './bridge.js'
import blade from './blade.svg'
const $ = (s) => document.querySelector(s)
const scene = $('#scene'),
  menu = $('dialog'),
  native = $('#canvas'),
  main = $('main')
$('#weapon').src = blade
let render
let w = demoWorld(),
  live = null,
  engine = false,
  fp = false,
  latest = -Infinity,
  queued = ''
const view = { x: 8, z: 15, yaw: 0, pitch: 0.035, over: false, fov: 68, bob: 0, flash: 0 }
const keys = new Set()
let tapped = null
let nativePanel = false
let layoutKey = ''
let controlHeld = false
let hover = null
window.addEventListener('mousemove', (event) => {
  if (!fp || document.pointerLockElement) return
  const r = scene.getBoundingClientRect()
  hover = [(event.clientX - r.left) / r.width, (event.clientY - r.top) / r.height]
})
document.addEventListener('mouseleave', () => {
  hover = [-1, -1]
})
function routePointer() {
  const released = nativePanel || controlHeld
  main.classList.toggle('native-input', released)
  if (released) {
    clear()
    if (document.pointerLockElement) document.exitPointerLock()
  }
}
// Called by the engine immediately before its interface pass. Only the camera
// pose crosses this boundary. The game's framebuffer stays inside SDL.
function camera(width, height, panelY, busy, x = view.x, z = view.z, bob = 0) {
  if (!fp) return null
  if (nativePanel !== !!busy) {
    nativePanel = !!busy
    routePointer()
  }
  latest = performance.now()
  const key = [width, height, panelY, innerWidth, innerHeight].join('/')
  if (layoutKey !== key) {
    layoutKey = key
    const scale = Math.min(innerWidth / width, innerHeight / height)
    main.style.setProperty('--view-left', (innerWidth - width * scale) / 2 + 'px')
    main.style.setProperty('--view-top', (innerHeight - height * scale) / 2 + 'px')
    main.style.setProperty('--view-width', width * scale + 'px')
    main.style.setProperty('--view-height', panelY * scale + 'px')
  }
  const locked = document.pointerLockElement === scene
  const [u, v] = locked || !hover ? [0.5, 0.5] : hover
  return [x, z, view.yaw, view.pitch, view.fov, bob, u, v, Number(locked)]
}
let now = 0,
  last = 0,
  nextStep = 0,
  until = 0,
  swing = -1,
  spell = -1,
  holding = '',
  motion = 0
function notify(s) {
  $('#message').textContent = s
  until = now + 2
}
function clear() {
  keys.clear()
  holding = ''
  queued = ''
  tapped = null
}
function capture() {
  if (view.over || menu.open || document.pointerLockElement) return
  try {
    scene.requestPointerLock()?.catch(() => notify('Drag to look or use the arrow keys'))
  } catch {}
}
function showLive(on) {
  fp = on
  hover = null
  main.hidden = !on
  main.classList.toggle('live', on)
  nativePanel = controlHeld = false
  routePointer()
  native.hidden = false
  clear()
  if (!on) {
    document.exitPointerLock?.()
    native.focus()
  } else {
    w = live
    view.over = false
    view.x = w.player.x
    view.z = w.player.z
    $('#chart').hidden = true
    until = 0
    capture()
  }
}
function toggle() {
  if (engine) {
    if (!fp && (!live || performance.now() - latest > 400)) return
    showLive(!fp)
  } else {
    view.over = !view.over
    clear()
    if (view.over) document.exitPointerLock?.()
    $('#view').classList.toggle('active', view.over)
  }
}
function map() {
  $('#chart').hidden = !$('#chart').hidden
  $('#map').classList.toggle('active', !$('#chart').hidden)
}
function settings() {
  if (menu.open) {
    menu.close()
    return
  }
  if (engine) {
    showLive(false)
    return
  }
  document.exitPointerLock?.()
  clear()
  $('#goal').textContent = w.won
    ? 'Ember Seal recovered. The chapel is clear.'
    : w.player.hp
      ? 'Find the Ember Seal beyond the iron gate.'
      : 'You fell in the chapel. Restart to try again.'
  $('#resume').disabled = !w.player.hp || w.won
  menu.showModal()
}
function action(a) {
  if (menu.open || !a || (!engine && w.won)) return
  if (engine) queued = a
  else if (!act(w, a, view.yaw, now, notify)) return
  if (a === 'attack') swing = now
  if (a === 'spell') spell = now
  const button = $('[data-action="' + a + '"]')
  if (button) {
    button.classList.add('active')
    setTimeout(() => button.classList.remove('active'), 170)
  }
  if (w.won) settings()
}
function move() {
  const k = (s) => Number(keys.has(s))
  return direction(view.yaw, k('KeyW') - k('KeyS'), k('KeyD') - k('KeyA'))
}
function exchange(...args) {
  latest = performance.now()
  // While the native view is visible we only need readiness and an initial frame.
  if (!fp && live && latest - live.timestamp < 150) return 0
  const priorMap = live?.name
  live = snapshot(live, ...args)
  live.timestamp = latest
  if (!fp) return 0
  if (priorMap !== live.name) {
    clear()
    view.x = live.player.x
    view.z = live.player.z
    return 0
  }
  const step = tapped || move(),
    cmd = queued || holding || (step[0] || step[1] ? 'move' : '')
  queued = ''
  tapped = null
  return cmd ? pack(live, cmd, view.yaw, step) : 0
}
$('#view').onclick = toggle
$('#map').onclick = map
$('#menu').onclick = settings
$('#resume').onclick = $('#close').onclick = () => menu.close()
$('#reset').onclick = () => {
  w = demoWorld()
  Object.assign(view, { x: 8, z: 15, yaw: 0, pitch: 0.035, over: false })
  $('#view').classList.remove('active')
  until = 0
  menu.close()
}
for (const input of document.querySelectorAll('label input'))
  input.oninput = () => (input.nextElementSibling.value = input.value + (input.id === 'fov' ? '°' : ''))
for (const b of document.querySelectorAll('[data-action]')) b.onclick = () => action(b.dataset.action)
const local = location.protocol === 'file:'
$('#loadText').textContent = local
  ? 'This standalone study needs no game files. Use the local server in the full project to load DevilutionX.'
  : 'The local single-player build links a perspective adapter to DevilutionX. Sound and networking are off. Choose your own game archive. It stays on this device. Press G during play.'
const launcher = !local && new URLSearchParams(location.search).has('live')
if (launcher) {
  initLobby()
  // Skip the entire study, including its WebGL context, on the live route.
  main.hidden = true
  menu.classList.add('launcher')
  $('#mode').textContent = 'DevilutionX · Browser'
  $('#goal').textContent = 'Press G during play to switch perspectives.'
  $('#loadText').textContent =
    'Select your local game archive. It stays on this device. Play solo or join a trusted party below. Sound is off.'
  $('details').open = true
  menu.oncancel = (e) => e.preventDefault()
  menu.showModal()
}
$('#load').hidden = local
$('#load').onclick = () => $('#mpq').click()
$('#mpq').onchange = async (e) => {
  const file = e.target.files[0]
  if (!file) return
  try {
    $('#load').disabled = true
    await loadEngine(file, exchange, camera, (s) => {
      const el = $('#engineStatus')
      el.hidden = !s
      el.textContent = s
    })
    engine = true
    menu.close()
    showLive(false)
  } catch (err) {
    $('#loadText').textContent = err.message
    $('#load').disabled = false
    e.target.value = ''
  }
}
window.addEventListener('blur', () => {
  clear()
  controlHeld = false
  if (fp) routePointer()
})
document.addEventListener('pointerlockchange', () => {
  // A mouse move may arrive before the unlock notification. Keep those
  // coordinates instead of snapping the free pointer back to the reticle.
  if (document.pointerLockElement === scene) hover = null
  else clear()
})
window.addEventListener(
  'keydown',
  (e) => {
    if (fp && e.key === 'Control') {
      controlHeld = true
      routePointer()
      return
    }
    if (e.key === 'Control' && !main.hidden) {
      clear()
      document.exitPointerLock?.()
      return
    }
    if (e.ctrlKey || e.metaKey || e.altKey) return
    const k = e.code
    if (menu.open) {
      if (!launcher && k === 'KeyH') menu.close()
      return
    }
    if (fp && nativePanel) return
    if (fp && ['Digit1', 'Digit2', 'KeyM', 'KeyH', 'Escape'].includes(k)) return
    if (engine && !fp && (k !== 'KeyG' || !live || performance.now() - latest > 400)) return
    if (
      ![
        'KeyG',
        'KeyM',
        'KeyH',
        'KeyE',
        'KeyF',
        'KeyW',
        'KeyA',
        'KeyS',
        'KeyD',
        'ArrowLeft',
        'ArrowRight',
        'ArrowUp',
        'ArrowDown',
        'Digit1',
        'Digit2',
        'Space',
        'Escape',
      ].includes(k)
    ) {
      return
    }
    e.preventDefault()
    e.stopImmediatePropagation()
    if (e.repeat) return
    keys.add(k)
    if (['KeyW', 'KeyA', 'KeyS', 'KeyD'].includes(k)) tapped = move()
    if (k === 'KeyG') toggle()
    else if (k === 'KeyM') map()
    else if (k === 'KeyH') settings()
    else if (k === 'Escape') {
      if (engine) showLive(false)
      else document.exitPointerLock?.()
      clear()
    } else action({ Space: 'attack', KeyF: 'spell', Digit1: 'red', Digit2: 'blue', KeyE: 'use' }[k])
  },
  true,
)
window.addEventListener(
  'keyup',
  (e) => {
    if (e.key === 'Control' && fp) {
      controlHeld = false
      routePointer()
    }
    if (keys.delete(e.code)) e.stopImmediatePropagation()
  },
  true,
)
scene.oncontextmenu = (e) => e.preventDefault()
scene.onmousedown = (e) => {
  if (!document.pointerLockElement && !view.over) {
    if (fp && (e.button === 0 || e.button === 2) && !nativePanel && !controlHeld) {
      const r = scene.getBoundingClientRect()
      const u = (e.clientX - r.left) / r.width
      const v = (e.clientY - r.top) / r.height
      const selection = window.Module._MalocchioPick(u, v)
      if (selection) {
        if (e.button === 0) queued = selection
        else if (((selection >>> 16) & 15) === 1) queued = selection | 0x80000000
        return
      }
    }
    capture()
    return
  }
  holding = e.button === 2 ? 'spell' : fp ? 'primary' : 'attack'
  action(holding)
}
window.addEventListener('mouseup', () => (holding = ''))
window.addEventListener('mousemove', (e) => {
  if (
    main.hidden ||
    menu.open ||
    view.over ||
    (!document.pointerLockElement && !(e.target === scene && e.buttons))
  )
    return
  const sensitivity = Number($('#speed').value) * 0.00045
  view.yaw += e.movementX * sensitivity
  view.pitch = clamp(view.pitch - e.movementY * sensitivity, -0.73, 0.73)
})
function compass() {
  const g = $('#bearing').getContext('2d')
  g.clearRect(0, 0, 720, 104)
  g.save()
  g.translate(360, 0)
  g.textAlign = 'center'
  g.fillStyle = '#f5d595'
  g.font = '600 29px Cinzel'
  for (let i = -180; i < 180; i += 5) {
    const x = ((((i - (view.yaw * 180) / Math.PI + 540) % 360) + 360) % 360) - 180
    if (Math.abs(x) > 57) continue
    g.globalAlpha = clamp((57 - Math.abs(x)) / 18, 0, 1)
    g.fillRect(x * 6, 56, 2, i % 15 === 0 ? 15 : 6)
    if (i % 45 === 0)
      g.fillText(['N', 'NE', 'E', 'SE', 'S', 'SW', 'W', 'NW'][(i / 45 + 8) % 8], x * 6, 40)
  }
  g.globalAlpha = 1
  const line = g.createLinearGradient(-350, 0, 350, 0)
  for (const [p, c] of [
    [0, 'transparent'],
    [0.5, '#ffd388'],
    [1, 'transparent'],
  ])
    line.addColorStop(p, c)
  g.fillStyle = line
  g.fillRect(-350, 55, 700, 2)
  g.fill(new Path2D('M0 69L8 82L0 95L-8 82Z'))
  g.restore()
}
function drawMap() {
  const g = $('#chart').getContext('2d')
  g.clearRect(0, 0, 320, 320)
  g.save()
  g.translate(160, 160)
  const scale = w.live ? 10 : 16,
    ox = w.live ? w.player.x : 8,
    oz = w.live ? w.player.z : 8.5
  g.scale(scale, scale)
  g.translate(-ox, -oz)
  for (const [z, row] of w.grid.entries())
    for (const [x, t] of row.entries()) {
      if (t === '#') continue
      g.fillStyle = t === 'D' ? '#de9c47' : '#68543f'
      g.fillRect(x - 0.5, z - 0.5, 0.96, 0.96)
    }
  for (const e of w.entities) {
    g.fillStyle = e.type === 'enemy' ? '#ff584b' : '#ffce64'
    g.fillRect(e.x - 0.22, e.z - 0.22, 0.44, 0.44)
  }
  g.translate(view.x, view.z)
  g.rotate(view.yaw)
  g.fillStyle = '#fff4d7'
  g.fill(new Path2D('M0 -.72L.48 .6L0 .32L-.48 .6Z'))
  g.restore()
}
function hud() {
  const p = w.player
  $('#name').textContent = w.name
  $('#region').textContent = w.region
  for (const [id, v, max] of [
    ['life', p.hp, p.maxHp],
    ['mana', p.mp, p.maxMp],
  ]) {
    $('#' + id + ' span').innerHTML = v + ' <em>/ ' + max + '</em>'
    $('#' + id).style.setProperty('--empty', clamp(100 - (v * 100) / (max || 1), 0, 100) + '%')
  }
  for (const color of ['red', 'blue']) $('[data-action="' + color + '"] i').textContent = w[color] ?? ''
  $('#weapon').hidden = view.over
  $('#reticle').toggleAttribute('hidden', view.over)
  $('#weapon').style.transform =
    'translateY(' +
    view.bob * 95 +
    'px) rotate(' +
    -64 * Math.sin(Math.PI * clamp((now - swing) * 3.4, 0, 1)) +
    'deg)'
  $('#cast').style.opacity = view.flash
  $('#damage').style.opacity = p.hurt > now ? 0.7 : 0
  $('#message').hidden = until <= now
  const e = target(w, view.yaw, 'use') || target(w, view.yaw, 'spell')
  const label = $('#target')
  label.textContent = e
    ? e.type === 'enemy'
      ? e.name
      : e.type === 'exit'
        ? 'Passage'
        : '[E] ' + e.name
    : ''
  if (e?.hp) {
    const bar = document.createElement('meter')
    bar.max = e.maxHp
    bar.value = e.hp
    label.append(bar)
  }
  compass()
  if (!$('#chart').hidden) drawMap()
}
function frame(t) {
  const dt = Math.min(0.1, (t - last) / 1000)
  last = t
  // Loading a new level interrupts both engine callbacks. Give control back
  // to SDL during the gap and keep the camera selection for the next frame.
  if (engine && fp && t - latest > 2000) {
    if (!nativePanel) {
      nativePanel = true
      routePointer()
    }
    if (t - latest > 20000) showLive(false)
  }
  if (!main.hidden && !menu.open) {
    now += dt
    const k = (s) => Number(keys.has(s))
    view.yaw += dt * 2 * (k('ArrowRight') - k('ArrowLeft'))
    view.pitch = clamp(view.pitch + dt * (k('ArrowUp') - k('ArrowDown')), -0.73, 0.73)
    const p = w.player
    if (!engine) {
      const [dx, dz] = tapped || move()
      tapped = null
      if (now >= nextStep && (dx || dz) && canStep(w, p.x, p.z, dx, dz)) {
        p.x += dx
        p.z += dz
        w.awake = true
        nextStep = now + 0.27
      }
      if (holding && now >= w.cooldown) action(holding)
      tickDemo(w, now)
      if ((p.hp <= 0 || w.won) && !menu.open) settings()
      const d = Math.hypot(p.x - view.x, p.z - view.z)
      const alpha = d > 2 ? 1 : 1 - Math.exp(-dt * 15)
      view.x += (p.x - view.x) * alpha
      view.z += (p.z - view.z) * alpha
      motion += dt * 11
      view.bob = Math.sin(motion) * 0.04 * Math.min(1, d * 3) + Math.sin(now * 2) * 0.006
      view.flash = clamp(1 - (now - spell) * 3, 0, 1)
    }
    view.fov = Number($('#fov').value)
    if (!engine) {
      render ??= createView(scene)
      render(w, view, now)
      hud()
    }
  }
  requestAnimationFrame(frame)
}
requestAnimationFrame(frame)
