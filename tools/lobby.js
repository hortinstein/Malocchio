import { randomBytes } from 'node:crypto'
import { WebSocketServer, WebSocket } from 'ws'

// In-memory, same-origin, trusted parties only. Never accept a client-supplied
// sender ID or route a packet outside its socket's room.
export function installLobby(server) {
  const rooms = new Map()
  const ws = new WebSocketServer({ noServer: true, maxPayload: 2049, perMessageDeflate: false })
  server.on('upgrade', (req, socket, head) => {
    const origin = req.headers.origin
    if (
      req.url != '/room' ||
      !['http://', 'https://'].some((p) => origin === p + req.headers.host) ||
      ws.clients.size >= 128
    )
      return socket.destroy()
    ws.handleUpgrade(req, socket, head, (client) => ws.emit('connection', client))
  })
  ws.on('connection', (client) => {
    let room,
      code,
      id,
      ready = false
    const timeout = setTimeout(() => client.close(4000, 'Room timeout'), 10000)
    const fail = (reason) => client.close(4000, reason)
    function send(peer, data) {
      if (peer.readyState !== WebSocket.OPEN) return
      if (peer.bufferedAmount > 1024 * 1024) return peer.close(4000, 'Slow connection')
      peer.send(data)
    }
    function announce() {
      const roster = [...room.members].map(([slot, peer]) => ({
        slot,
        name: peer.name,
        ready: peer.ready,
      }))
      for (const [slot, peer] of room.members)
        send(peer, JSON.stringify({ code, slot, roster, edition: room.edition }))
    }
    client.on('error', () => client.terminate())
    client.on('message', (bytes, binary) => {
      if (binary) {
        if (!ready || bytes.length < 2 || bytes[0] > 4) return fail('Invalid packet')
        const target = bytes[0]
        bytes[0] = id
        for (const [slot, peer] of room.members)
          if (slot !== id && peer.ready && (!target || target === slot)) send(peer, bytes)
        return
      }
      let data
      try {
        data = JSON.parse(bytes.toString())
      } catch {
        return fail('Invalid request')
      }
      if (!room) {
        if (
          typeof data?.name !== 'string' ||
          !/^[a-zA-Z0-9 _-]{1,16}$/.test(data.name) ||
          typeof data.code !== 'string'
        )
          return fail('Use a short nickname')
        code = data.code || randomBytes(8).toString('hex')
        if (!data.code) rooms.set(code, { members: new Map() })
        const candidate = rooms.get(code)
        if (!candidate) return fail('Room not found')
        if (candidate.members.size === 4) return fail('Room full')
        room = candidate
        id = [1, 2, 3, 4].find((i) => !room.members.has(i))
        client.name = data.name
        room.members.set(id, client)
        clearTimeout(timeout)
      } else {
        if (ready || !['spawn', 'diabdat'].includes(data?.edition)) return fail('Invalid game edition')
        if (room.edition && data.edition !== room.edition) return fail('Choose the same game edition')
        room.edition = data.edition
        ready = client.ready = true
      }
      announce()
    })
    client.on('close', () => {
      clearTimeout(timeout)
      if (!room) return
      room.members.delete(id)
      if (id === 1) {
        rooms.delete(code)
        for (const peer of room.members.values()) peer.close(4000, 'Host left')
      } else announce()
    })
  })
  return ws
}
