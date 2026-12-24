// The native join loop blocks the main thread. Keep both directions moving
// independently. See engine/relay.cpp for the shared ring layout.
const capacity = 256,
  stride = 2056,
  ring = 8 + capacity * stride
let socket,
  words,
  bytes,
  peers = 0,
  timer
function publish(mask) {
  if (words) {
    Atomics.or(words, 2, peers & ~mask)
    Atomics.store(words, 1, mask)
    Atomics.store(words, 0, mask ? 1 : 0)
  }
  peers = mask
}
function pump() {
  if (socket.readyState !== WebSocket.OPEN) return
  const start = 12 + ring,
    index = start / 4
  let read = Atomics.load(words, index)
  while (read !== Atomics.load(words, index + 1)) {
    if (socket.bufferedAmount > 1024 * 1024) return socket.close(4000, 'Slow connection')
    const slot = start + 8 + read * stride
    const frame = new Uint8Array(1 + words[slot / 4 + 1])
    frame[0] = words[slot / 4]
    frame.set(bytes.subarray(slot + 8, slot + 8 + frame.length - 1), 1)
    socket.send(frame)
    read = (read + 1) % capacity
    Atomics.store(words, index, read)
  }
}
self.onmessage = ({ data }) => {
  if (data.memory) {
    words = new Uint32Array(data.memory, data.ptr, (12 + 2 * ring) / 4)
    bytes = new Uint8Array(data.memory, data.ptr, 12 + 2 * ring)
    publish(peers)
    timer = setInterval(pump, 5)
  } else if (data.edition) socket.send(JSON.stringify(data))
  else if (data.leave) socket.close()
  else {
    const url = new URL('/room', self.location.href)
    url.protocol = url.protocol === 'https:' ? 'wss:' : 'ws:'
    socket = new WebSocket(url)
    socket.binaryType = 'arraybuffer'
    socket.onopen = () => socket.send(JSON.stringify(data))
    socket.onclose = (e) => {
      clearInterval(timer)
      publish(0)
      self.postMessage({ error: e.reason || 'Room disconnected' })
    }
    socket.onmessage = ({ data }) => {
      if (typeof data === 'string') {
        const update = JSON.parse(data)
        publish(update.roster.reduce((m, p) => (p.ready ? m | (1 << p.slot) : m), 0))
        return self.postMessage(update)
      }
      if (!words) return // still loading the game, discovery will retry
      const frame = new Uint8Array(data)
      const write = Atomics.load(words, 4),
        next = (write + 1) % capacity,
        slot = 20 + write * stride
      if (
        next === Atomics.load(words, 3) ||
        frame.length < 2 ||
        frame.length > 2049 ||
        frame[0] < 1 ||
        frame[0] > 4
      )
        return socket.close(4000, 'Invalid or overflowing packet queue')
      words[slot / 4] = frame[0]
      words[slot / 4 + 1] = frame.length - 1
      bytes.set(frame.subarray(1), slot + 8)
      Atomics.store(words, 4, next)
    }
  }
}
