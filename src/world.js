// Coordinates are tile centres. North is -z, yaw increases clockwise.
export const clamp = (x, lo, hi) => Math.min(hi, Math.max(lo, x))
export const dist = (a, b) => Math.hypot(a.x - b.x, a.z - b.z)
export function direction(yaw, forward = 1, right = 0) {
  if (!forward && !right) return [0, 0]
  const angle = (Math.round(((yaw + Math.atan2(right, forward)) * 4) / Math.PI) * Math.PI) / 4
  return [Math.round(Math.sin(angle)), -Math.round(Math.cos(angle))]
}
export function blocked(w, x, z) {
  return (w.grid[Math.round(z)]?.[Math.round(x)] ?? '#') !== '.'
}
export function canStep(w, x, z, dx, dz) {
  return (
    !blocked(w, x + dx, z + dz) &&
    !blocked(w, x + dx, z) &&
    !blocked(w, x, z + dz) &&
    !w.entities.some((e) => e.solid && e.x === x + dx && e.z === z + dz)
  )
}
export function sight(w, a, b) {
  const n = Math.ceil(dist(a, b) * 12)
  for (let i = 1; i < n; i++) {
    const x = Math.round(a.x + ((b.x - a.x) * i) / n),
      z = Math.round(a.z + ((b.z - a.z) * i) / n)
    if (x === b.x && z === b.z) break
    if (blocked(w, x, z)) return false
  }
  return true
}
export function target(w, yaw, action) {
  const p = w.player,
    sx = Math.sin(yaw),
    sz = -Math.cos(yaw)
  let found = null,
    depth = Infinity
  for (const e of w.entities) {
    if (action === 'use' && e.type === 'enemy') continue
    if (action !== 'use' && e.type !== 'enemy') continue
    const dx = e.x - p.x,
      dz = e.z - p.z,
      along = sx * dx + sz * dz
    if (along < 0 || along >= depth || Math.abs(sz * dx - sx * dz) > 0.48 + along * 0.055) continue
    if (action !== 'spell' && Math.max(Math.abs(dx), Math.abs(dz)) > 1) continue
    if (along < 11 && sight(w, p, e)) {
      found = e
      depth = along
    }
  }
  return found
}
const layout = [
  '#################',
  '######.....######',
  '######.....######',
  '######.....######',
  '########D########',
  '##.............##',
  '##.............##',
  '##...#.....#...##',
  '##.............##',
  '##.............##',
  '##.............##',
  '##...#.....#...##',
  '##.............##',
  '##.............##',
  '##.............##',
  '##...#.....#...##',
  '##.............##',
  '#################',
]
export function demoWorld() {
  return {
    name: 'Chapel of Ash',
    region: 'The Undercroft',
    grid: layout.map((r) => [...r]),
    player: { x: 8, z: 15, hp: 86, maxHp: 100, mp: 42, maxMp: 60 },
    entities: [
      { type: 'enemy', name: 'Ash Warden', x: 8, z: 9, hp: 60, maxHp: 60, solid: true },
      { type: 'enemy', name: 'Ash Warden', x: 3, z: 6, hp: 60, maxHp: 60, solid: true },
      { type: 'door', x: 8, z: 4, solid: true, name: 'Iron gate' },
      { type: 'chest', x: 12, z: 9, solid: true, name: 'Reliquary' },
      { type: 'relic', x: 8, z: 2, name: 'Ember seal' },
    ],
    red: 3,
    blue: 2,
    cooldown: 0,
    nextEnemy: 0,
    awake: false,
  }
}
export function act(w, action, yaw, now, notify) {
  const p = w.player
  if (p.hp <= 0 || now < w.cooldown) return false
  const hit = target(w, yaw, action)
  if (action === 'use') {
    if (!hit) {
      notify('Move closer to interact')
      return false
    }
    if (hit.type === 'door') {
      w.grid[hit.z][hit.x] = '.'
      notify('The gate opens')
    }
    if (hit.type === 'chest') {
      w.red++
      w.blue++
      notify('Found two potions')
    }
    if (hit.type === 'relic') {
      w.won = true
      notify('Ember seal recovered')
    }
    w.entities.splice(w.entities.indexOf(hit), 1)
  } else if (action === 'red' || action === 'blue') {
    const red = action === 'red',
      key = red ? 'hp' : 'mp',
      max = red ? p.maxHp : p.maxMp
    if (!w[action] || p[key] >= max) {
      notify(!w[action] ? 'No potions left' : 'Already full')
      return false
    }
    w[action]--
    p[key] = Math.min(max, p[key] + (red ? 40 : 30))
    notify(red ? 'Life restored' : 'Mana restored')
  } else {
    if (action === 'spell') {
      if (p.mp < 8) {
        notify('Insufficient mana')
        return false
      }
      p.mp -= 8
    }
    w.awake = true
    if (hit) {
      hit.hp -= action === 'spell' ? 24 : 32
      hit.hurt = now + 0.2
      if (hit.hp <= 0) {
        w.entities.splice(w.entities.indexOf(hit), 1)
        notify('Warden slain')
      }
    }
  }
  w.cooldown = now + (action === 'spell' ? 0.48 : 0.35)
  return true
}
export function tickDemo(w, now) {
  if (!w.awake || w.nextEnemy > now || w.won || w.player.hp <= 0) return
  w.nextEnemy = now + 0.88
  const p = w.player
  for (const e of w.entities) {
    if (e.type !== 'enemy' || dist(e, p) > 8 || !sight(w, e, p)) continue
    if (dist(e, p) < 1.5) {
      p.hp = Math.max(0, p.hp - 10)
      p.hurt = now + 0.3
      continue
    }
    const dx = Math.sign(p.x - e.x),
      dz = Math.sign(p.z - e.z)
    for (const [x, z] of [
      [dx, dz],
      [dx, 0],
      [0, dz],
    ]) {
      if (canStep(w, e.x, e.z, x, z)) {
        e.x += x
        e.z += z
        break
      }
    }
  }
}
