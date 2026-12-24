import { createJournal } from './journal.js'
import { enterGame } from './lobby.js'
import { target, direction, blocked, dist, sight } from './world.js'

const tiles = ['floor', 'wall', 'door', 'enemy', 'npc', 'item', 'object', 'exit', 'portal']
const names = ['Town', 'Cathedral', 'Catacombs', 'Caves', 'Hell', 'Nest', 'Crypt']
const codes = ['', 'move', 'attack', 'spell', 'use', 'red', 'blue']
export function snapshot(prev, cells, width, height, x, z, hp, maxHp, mp, maxMp, level, type, ranged) {
  const w = prev ?? { live: true, version: 0, grid: [], player: {} }
  let changed = false
  Object.assign(w.player, { x, z, hp, maxHp, mp, maxMp, ranged })
  w.region = 'DevilutionX'
  w.name = names[type] + (level ? ' · ' + level : '')
  const previous = new Map((w.entities ?? []).map((e) => [e.z * width + e.x, e]))
  w.entities = []
  for (let j = 0; j < height; j++) {
    const row = (w.grid[j] ??= [])
    for (let i = 0; i < width; i++) {
      const n = cells[j * width + i],
        tile = n === 1 ? '#' : n === 2 ? 'D' : '.'
      if (row[i] !== tile) {
        row[i] = tile
        changed = true
      }
      if (n < 2) continue
      const kind = tiles[n]
      const last = previous.get(j * width + i)
      w.entities.push(
        last?.type === kind
          ? last
          : { type: kind, name: kind, x: i, z: j, solid: [2, 3, 4, 6].includes(n) },
      )
    }
  }
  if (changed) w.version++
  return w
}
// Free-pointer clicks carry a sprite selection from engine/selection.hpp.
// Keep the usual reach checks but do not search along the camera heading.
const pickedTypes = [[], ['enemy'], ['npc'], ['item'], ['door', 'object'], ['portal']]
function clicked(w, selection) {
  const x = (selection >>> 8) & 255
  const z = selection & 255
  const types = pickedTypes[(selection >>> 16) & 15]
  if (!types || !((selection >>> 20) & 2047) || (selection < 0 && types[0] !== 'enemy')) return 0
  const entity = w.entities.find((e) => e.x === x && e.z === z && types.includes(e.type))
  if (!entity) return 0
  const p = w.player
  const inReach =
    entity.type === 'enemy' && (p.ranged || selection < 0)
      ? dist(p, entity) < 11
      : Math.max(Math.abs(p.x - x), Math.abs(p.z - z)) <= 1
  return inReach && sight(w, p, entity) ? selection : 0
}
export function pack(w, action, yaw, step) {
  if (typeof action === 'number') return clicked(w, action)
  const p = w.player
  if (action === 'primary') {
    // Only an adjacent townsperson can change a click into a conversation.
    // Doors, items and other objects retain the explicit Use binding.
    action = target(w, yaw, 'use')?.type === 'npc' ? 'use' : 'attack'
  }
  let x = p.x,
    z = p.z
  if (action === 'move') {
    x += step[0]
    z += step[1]
  }
  if (['attack', 'use', 'spell'].includes(action)) {
    const e = target(w, yaw, action === 'attack' && p.ranged ? 'spell' : action)
    if (e) {
      x = e.x
      z = e.z
    } else if (action === 'spell') {
      const [dx, dz] = direction(yaw)
      for (let k = 0; k < 7 && !blocked(w, x + dx, z + dz); k++) {
        x += dx
        z += dz
      }
    } else return 0
  }
  return (codes.indexOf(action) << 16) | (x << 8) | z
}
export async function loadEngine(file, onFrame, camera, status) {
  if (!/^(diabdat|spawn)\.mpq$/i.test(file.name))
    throw Error('Choose DIABDAT.MPQ or the shareware spawn.mpq.')
  const head = new Uint8Array(await file.slice(0, 4).arrayBuffer())
  if (head.join() !== '77,80,81,26') throw Error('This file is missing the MPQ header.')
  if (!crossOriginIsolated) throw Error('Use the included local server for WebAssembly.')
  const response = await fetch('engine/devilutionx.js', { method: 'HEAD' })
  if (!response.ok) throw Error('Engine missing. Build it first with bash engine/build.sh.')
  status('Reading your local MPQ…')
  const bytes = new Uint8Array(await file.arrayBuffer())
  const attachLobby = await enterGame(file)
  window.Module = {
    attachLobby,
    canvas: document.querySelector('#canvas'),
    arguments: ['-n', '--data-dir', '/'],
    locateFile: (name) => 'engine/' + name,
    malocchio: onFrame,
    malocchioCamera: camera,
    malocchioEvent: document.querySelector('#recordLog').checked ? createJournal() : undefined,
    preRun: [
      function () {
        window.Module.FS.createDataFile('/', file.name.toLowerCase(), bytes, true, false, true)
      },
    ],
    onAbort: (err) => status('Engine stopped. Reload to return to the study. ' + err),
    onRuntimeInitialized: () => {
      if (attachLobby) window.Module._MalocchioRelay()
      status('')
    },
    printErr: console.warn,
  }
  status('Loading DevilutionX…')
  const script = document.createElement('script')
  script.src = 'engine/devilutionx.js'
  script.onerror = () => status('Could not start the engine. Reload to try again.')
  document.body.append(script)
}
