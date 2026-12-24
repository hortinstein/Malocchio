import test from 'node:test'
import assert from 'node:assert/strict'
import { demoWorld, canStep, act, sight, target, direction, tickDemo } from '../src/world.js'
import { pack, snapshot } from '../src/bridge.js'

test('camera-relative cardinal and diagonal controls', () => {
  const vectors = [
    [0, -1],
    [1, -1],
    [1, 0],
    [1, 1],
    [0, 1],
    [-1, 1],
    [-1, 0],
    [-1, -1],
  ]
  vectors.forEach(([x, z], i) => {
    const a = (i * Math.PI) / 4
    const [dx, dz] = direction(a)
    assert.ok(dx === x && dz === z)
    assert.ok(direction(a, 0, 1).every((v, j) => v === vectors[(i + 2) % 8][j]))
  })
  assert.deepEqual(direction(1, 0, 0), [0, 0])
})
test('solid tiles, diagonal corners, map limits and actors block movement', () => {
  const w = demoWorld()
  assert.equal(canStep(w, 8, 15, 0, -1), true)
  assert.equal(canStep(w, 8, 10, 0, -1), false)
  assert.equal(canStep(w, 6, 11, -1, -1), false)
  assert.equal(canStep(w, 8, 5, 0, -1), false)
  assert.equal(canStep(w, 0, 0, 0, -1), false)
})
test('demo attacks distinguish reach, mana, timing and line of sight', () => {
  const w = demoWorld()
  assert.equal(target(w, 0, 'attack'), null)
  assert.equal(target(w, 0, 'spell').type, 'enemy')
  assert.ok(act(w, 'spell', 0, 0, () => {}))
  assert.equal(w.player.mp, 34)
  assert.equal(w.entities[0].hp, 36)
  assert.equal(
    act(w, 'spell', 0, 0.1, () => {}),
    false,
  )
  w.grid[12][8] = '#'
  assert.equal(target(w, 0, 'spell'), null)
  assert.equal(sight(w, w.player, w.entities[0]), false)
  tickDemo(w, 1)
  assert.equal(w.entities[0].z, 9)
})
test('study can be completed through the gate', () => {
  const w = demoWorld(),
    use = (kind, t) => act(w, kind, 0, t, () => {})
  use('spell', 0)
  use('spell', 1)
  use('spell', 2)
  assert.equal(target(w, 0, 'spell'), null)
  while (w.player.z > 5) {
    assert.ok(canStep(w, 8, w.player.z, 0, -1))
    w.player.z--
  }
  assert.ok(use('use', 3))
  assert.ok(canStep(w, 8, 5, 0, -1))
  w.player.z = 3
  assert.ok(use('use', 4))
  assert.ok(w.won)
})
test('local potion inventory is finite and clamps at full health', () => {
  const w = demoWorld()
  assert.ok(act(w, 'red', 0, 0, () => {}))
  assert.equal(w.player.hp, 100)
  assert.equal(w.red, 2)
  assert.equal(
    act(w, 'red', 0, 1, () => {}),
    false,
  )
  assert.equal(w.red, 2)
})
test('frame decoding preserves the live player and never mutates engine memory', () => {
  const cells = Uint8Array.from([1, 1, 1, 1, 3, 1, 0, 0, 0])
  const copy = cells.slice()
  const w = snapshot(null, cells, 3, 3, 1, 2, 32, 56, 4, 8, 1, 1, 0)
  assert.equal(w.name, 'Cathedral · 1')
  assert.equal(w.player.hp, 32)
  assert.equal(pack(w, 'attack', 0), 0x020101)
  assert.equal(pack(w, 'attack', Math.PI), 0)
  assert.equal(pack(w, 'move', 0, [1, 0]), 0x010202)
  assert.deepEqual(cells, copy)
  const prev = w.version
  cells[4] = 2
  snapshot(w, cells, 3, 3, 1, 2, 20, 56, 4, 8, 1, 1, 0)
  assert.equal(w.version, prev + 1)
  assert.equal(pack(w, 'use', 0), 0x040101)
  assert.equal(pack(w, 'attack', 0), 0)
  assert.equal(w.player.hp, 20)
})
test('live primary click talks to a nearby NPC and attacks an enemy', () => {
  const cells = new Uint8Array(25)
  cells[7] = 4
  const w = snapshot(null, cells, 5, 5, 2, 2, 70, 70, 0, 0, 0, 0, 0)
  assert.equal(pack(w, 'primary', 0), 0x040201)
  assert.equal(pack(w, 'attack', 0), 0)
  assert.equal(pack(w, 'primary', Math.PI), 0)
  w.player.z = 3
  assert.equal(pack(w, 'primary', 0), 0)
  cells[7] = 3
  snapshot(w, cells, 5, 5, 2, 2, 70, 70, 0, 0, 1, 1, 0)
  assert.equal(pack(w, 'primary', 0), 0x020201)
  cells[7] = 2
  snapshot(w, cells, 5, 5, 2, 2, 70, 70, 0, 0, 1, 1, 0)
  assert.equal(pack(w, 'primary', 0), 0)
})
test('free clicks select the exact visible tile and respect reach, sight and changing occupants', () => {
  const cells = new Uint8Array(81)
  const w = snapshot(null, cells, 9, 9, 4, 4, 70, 70, 0, 0, 1, 1, 0)
  const refresh = () => snapshot(w, cells, 9, 9, 4, 4, 70, 70, 0, 0, 1, 1, 0)
  const pick = (kind, x, z) => (3 << 20) | (kind << 16) | (x << 8) | z
  cells[3 * 9 + 4] = 3
  for (const [type, kind] of [
    [3, 1],
    [4, 2],
    [5, 3],
    [2, 4],
    [6, 4],
    [8, 5],
  ]) {
    cells[4 * 9 + 5] = type
    refresh()
    const selected = pick(kind, 5, 4)
    assert.equal(pack(w, selected, 0), selected)
    cells[4 * 9 + 5] = 0
    refresh()
    assert.equal(pack(w, selected, 0), 0)
  }
  const far = pick(1, 7, 4)
  cells[4 * 9 + 7] = 3
  refresh()
  assert.equal(pack(w, far, 0), 0)
  const cast = far | 0x80000000
  assert.equal(pack(w, cast, 0), cast)
  assert.equal(pack(w, pick(2, 7, 4) | 0x80000000, 0), 0)
  w.player.ranged = true
  assert.equal(pack(w, far, 0), far)
  assert.equal(pack(w, pick(2, 7, 4), 0), 0)
  w.grid[4][6] = '#'
  assert.equal(pack(w, far, 0), 0)
})
