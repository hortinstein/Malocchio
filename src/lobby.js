const el = (id) => document.getElementById(id)
let worker,
  pending,
  attached = false
export function initLobby() {
  el('party').hidden = false
  function reset(error) {
    worker?.terminate()
    worker = null
    if (pending) pending.reject(Error(error || 'Left the room'))
    pending = null
    el('enterRoom').hidden = false
    el('inRoom').hidden = true
    el('load').disabled = false
    el('roomStatus').textContent = error
    if (attached) {
      el('engineStatus').hidden = false
      el('engineStatus').textContent = error + '. Reload to return to the lobby.'
    }
  }
  function connect(code) {
    el('enterRoom').hidden = true
    el('leaveRoom').disabled = false
    el('load').disabled = true
    el('roomStatus').textContent = 'Connecting…'
    worker = new Worker('relay-worker.js')
    worker.onerror = () => reset('Lobby unavailable')
    worker.onmessage = ({ data }) => {
      if (data.error) return reset(data.error)
      el('load').disabled = !!pending || attached
      el('inRoom').hidden = false
      el('invite').value = data.code
      el('roster').textContent = data.roster
        .map((p) => p.name + (p.slot === 1 ? ' (host)' : '') + (p.ready ? ' ✓' : ''))
        .join('  ·  ')
      el('roomStatus').textContent =
        'Choose Multi Player, then ' +
        (data.slot === 1
          ? 'Create Public Game. Only this room can see it.'
          : 'select the host’s game under Public Games.')
      if (pending && data.roster.some((p) => p.slot === data.slot && p.ready)) {
        pending.resolve()
        pending = null
      }
    }
    worker.postMessage({ name: el('nickname').value.trim() || 'Traveler', code })
  }
  el('createRoom').onclick = () => connect('')
  el('joinRoom').onclick = () => {
    const code = el('code').value.trim().toLowerCase()
    if (code) connect(code)
    else el('roomStatus').textContent = 'Enter a room code first.'
  }
  el('leaveRoom').onclick = () => {
    worker.postMessage({ leave: true })
    reset('')
  }
  el('invite').onclick = () => el('invite').select()
}
export async function enterGame(file) {
  if (!worker) return
  el('leaveRoom').disabled = true
  await new Promise((resolve, reject) => {
    pending = { resolve, reject }
    worker.postMessage({ edition: file.name.split('.')[0].toLowerCase() })
  })
  attached = true
  return (memory, ptr) => worker?.postMessage({ memory, ptr })
}
