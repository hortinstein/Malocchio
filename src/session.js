// One report per native game. Sequence numbers link a ground drop to the
// specific kill that generated it, even when several occur within one tick.
export const historyLimit = 500
export class Session {
  constructor(multiplayer, now) {
    this.version = 1
    this.multiplayer = multiplayer
    this.startedAt = now
    this.endedAt = null
    this.level = null
    this.players = []
    this.totals = { kills: 0, drops: 0, goldDropped: 0 }
    this.events = []
    this.omitted = 0
    this.record({ type: 'start' }, now)
  }
  record(event, now) {
    if (this.endedAt !== null) return 0
    const id = this.omitted + this.events.length + 1
    const { slot, name, type } = event
    switch (type) {
      case 'end':
        this.endedAt = now
        break
      case 'level':
        this.level = event.level
        break
      case 'join':
      case 'leave':
      case 'kill': {
        let player = this.players.find((p) => p.slot === slot && p.active)
        if (player && (type === 'leave' || player.name !== name)) {
          player.active = false
          if (type === 'leave') event = { ...event, name: player.name }
          player = null
        }
        if (type === 'leave') break
        if (!player) {
          player = { slot, name, active: true, kills: 0 }
          this.players.push(player)
        }
        if (type === 'kill') {
          player.kills++
          this.totals.kills++
        }
        break
      }
      case 'drop':
        this.totals.drops++
        this.totals.goldDropped += event.gold
        break
    }
    if (this.events.length === historyLimit) {
      this.events.shift()
      this.omitted++
    }
    this.events.push({ id, ms: now - this.startedAt, ...event })
    return id
  }
}

export function describe(event) {
  switch (event.type) {
    case 'start':
      return 'Session started'
    case 'end':
      return 'Session ended'
    case 'level':
      return event.level === 0 ? 'Entered town' : 'Entered level ' + event.level
    case 'join':
      return event.name + ' joined'
    case 'leave':
      return event.name + ' left'
    case 'kill':
      return event.name + ' killed ' + event.enemy + (event.source === 'peer' ? ' · peer report' : '')
    case 'drop':
      return 'Dropped ' + (event.gold ? event.gold + ' gold' : event.item + ' · ' + event.quality)
  }
}
