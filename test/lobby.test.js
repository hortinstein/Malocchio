import { test } from 'node:test'
import assert from 'node:assert/strict'
import { once } from 'node:events'
import WebSocket from 'ws'
import { serve } from '../tools/serve.js'

test('private rooms enforce origin, membership, same edition, routing and host departure', async (t) => {
  const server = await serve()
  const origin = 'http://127.0.0.1:' + server.address().port
  const clients = []
  t.after(() => {
    for (const s of clients) s.terminate()
    server.close()
  })
  const open = async (from = origin) => {
    const s = new WebSocket(origin.replace('http:', 'ws:') + '/room', { origin: from })
    clients.push(s)
    await once(s, 'open')
    return s
  }
  await assert.rejects(open('https://elsewhere.invalid'), /socket|reset/i)
  async function join(name, code = '', edition = 'spawn') {
    const s = await open()
    s.send(JSON.stringify({ name, code }))
    const [welcome] = await once(s, 'message')
    s.room = JSON.parse(welcome)
    s.send(JSON.stringify({ edition }))
    if (edition === 'spawn') await once(s, 'message')
    return s
  }
  const host = await join('host')
  const code = host.room.code
  const guest = await join('guest', code)
  assert.equal(guest.room.slot, 2)
  const other = await join('other')
  assert.notEqual(code, other.room.code)
  const retail = await join('retail', code, 'diabdat')
  assert.equal((await once(retail, 'close'))[1].toString(), 'Choose the same game edition')
  const third = await join('third', code)
  await join('fourth', code)
  const fifth = await open()
  fifth.send(JSON.stringify({ name: 'extra', code }))
  assert.equal((await once(fifth, 'close'))[1].toString(), 'Room full')
  const packets = []
  for (const s of [guest, third, other])
    s.on('message', (data, binary) => {
      if (binary) packets.push([s.room.code, s.room.slot, ...data])
    })
  const delivery = once(guest, 'message')
  host.send(Buffer.from([2, 11, 12]))
  await delivery
  const broadcast = once(third, 'message')
  host.send(Buffer.from([0, 44]))
  await broadcast
  await new Promise((r) => setTimeout(r, 20))
  assert.deepEqual(packets.sort(), [
    [code, 2, 1, 11, 12],
    [code, 2, 1, 44],
    [code, 3, 1, 44],
  ])
  const gone = once(guest, 'close')
  host.close()
  assert.equal((await gone)[1].toString(), 'Host left')
  assert.equal(other.readyState, WebSocket.OPEN)
})
