import { test } from 'node:test'
import assert from 'node:assert/strict'
import { Session, historyLimit, describe } from '../src/session.js'

test('two players can kill the same monster type on one tick with distinct loot', () => {
  const session = new Session(true, 100)
  const local = { type: 'kill', slot: 0, name: 'Ember', level: 1, enemy: 'Skeleton', source: 'local' }
  const remote = { ...local, slot: 1, name: 'Raven', source: 'peer' }
  const first = session.record(local, 120)
  session.record({ type: 'drop', kill: first, item: 'Gold', gold: 39, quality: 'normal' }, 120)
  const second = session.record(remote, 120)
  session.record(
    { type: 'drop', kill: second, item: 'Potion of Healing', gold: 0, quality: 'normal' },
    120,
  )
  assert.deepEqual(
    session.players.map((p) => [p.name, p.kills]),
    [
      ['Ember', 1],
      ['Raven', 1],
    ],
  )
  assert.deepEqual(session.totals, { kills: 2, drops: 2, goldDropped: 39 })
  assert.deepEqual(
    session.events.filter((e) => e.type === 'drop').map((e) => e.kill),
    [2, 4],
  )
  assert.match(describe(session.events[3]), /peer report/)
  assert.equal(session.events[4].ms, 20)
})

test('slot reuse and late roster updates keep kills attributed to the original hero', () => {
  const session = new Session(true, 0)
  const a = { slot: 1, name: 'Ember' }
  session.record({ ...a, type: 'kill', enemy: 'Zombie', level: 1, source: 'peer' }, 1)
  session.record({ ...a, type: 'join' }, 2)
  session.record({ type: 'leave', slot: 1, name: '' }, 3)
  session.record({ type: 'join', slot: 1, name: 'Raven' }, 4)
  assert.equal(session.events[3].name, 'Ember')
  assert.deepEqual(
    session.players.map((p) => [p.name, p.active, p.kills]),
    [
      ['Ember', false, 1],
      ['Raven', true, 0],
    ],
  )
})

test('event trimming preserves totals, sequential IDs and game boundaries', () => {
  const session = new Session(false, 0)
  for (let i = 0; i < historyLimit; i++) {
    session.record({ type: 'kill', slot: 0, name: 'A', level: 1, enemy: 'Zombie', source: 'local' }, i)
  }
  session.record({ type: 'end' }, 999)
  assert.equal(session.record({ type: 'level', level: 2 }, 1000), 0)
  assert.equal(session.omitted, 2)
  assert.equal(session.events.length, historyLimit)
  assert.equal(session.events.at(-1).id, historyLimit + 2)
  assert.equal(session.totals.kills, historyLimit)
  assert.equal(session.endedAt, 999)
  const next = new Session(false, 2000)
  assert.equal(next.totals.kills, 0)
  assert.deepEqual(next.players, [])
})
