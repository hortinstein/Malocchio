import { Session, describe } from './session.js'

function clock(ms) {
  const seconds = Math.floor(ms / 1000)
  return Math.floor(seconds / 60) + ':' + String(seconds % 60).padStart(2, '0')
}

function cell(tag, text) {
  const el = document.createElement(tag)
  el.textContent = text
  return el
}

// Installed only when the player opts in. All data stays in this document.
export function createJournal() {
  const panel = document.querySelector('#journal')
  const find = (selector) => panel.querySelector(selector)
  let session
  let pending = false

  function render() {
    pending = false
    if (panel.hidden || !session) return
    const { players, events, totals, endedAt, level } = session
    const place = level === null ? 'Loading' : level === 0 ? 'Town' : 'Level ' + level
    find('small').textContent =
      (endedAt === null ? place : 'Ended') + ' · ' + (session.multiplayer ? 'Party' : 'Solo')
    find('tbody').replaceChildren(
      ...players.map((player) => {
        const row = document.createElement('tr')
        row.append(cell('td', player.name + (player.active ? '' : ' (left)')), cell('td', player.kills))
        return row
      }),
    )
    find('#dropTotal').textContent = totals.drops
    find('#dropLabel').textContent = totals.drops === 1 ? 'Drop' : 'Drops'
    find('#goldTotal').textContent = totals.goldDropped
    find('ol').replaceChildren(
      ...events
        .slice(-5)
        .reverse()
        .map((event) => {
          const li = document.createElement('li')
          li.append(cell('time', clock(event.ms)), cell('span', describe(event)))
          return li
        }),
    )
    find('#retention').textContent = session.omitted
      ? session.omitted + ' older events omitted'
      : 'Local to this tab'
  }
  function save() {
    if (!session) return
    const blob = new Blob([JSON.stringify(session, null, 2)], { type: 'application/json' })
    const link = document.createElement('a')
    link.href = URL.createObjectURL(blob)
    link.download = 'malocchio-' + session.startedAt + '.json'
    link.click()
    setTimeout(() => URL.revokeObjectURL(link.href), 1000)
  }

  find('#exportLog').onclick = save
  find('#hideLog').onclick = () => {
    panel.hidden = true
  }
  // Keep clicks on the journal out of the native input path.
  for (const type of ['mousedown', 'mouseup', 'wheel', 'mousemove', 'pointerdown', 'pointerup'])
    panel.addEventListener(type, (e) => e.stopPropagation())
  window.addEventListener(
    'keydown',
    (event) => {
      if (!session || event.code !== 'KeyJ' || !event.altKey || event.ctrlKey || event.metaKey) return
      event.preventDefault()
      event.stopImmediatePropagation()
      if (event.repeat) return
      if (event.shiftKey) save()
      else {
        panel.hidden = !panel.hidden
        render()
      }
    },
    true,
  )

  return (event) => {
    try {
      const now = Date.now()
      if (event.type === 'start') session = new Session(event.multiplayer, now)
      if (!session) return 0
      const id = event.type === 'start' ? 1 : session.record(event, now)
      if (!panel.hidden && !pending) {
        pending = true
        requestAnimationFrame(render)
      }
      return id
    } catch (error) {
      console.warn('Session log unavailable', error)
      return 0
    }
  }
}
