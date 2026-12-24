import * as T from 'three'
import { mergeGeometries } from 'three/addons/utils/BufferGeometryUtils.js'
import { masonry, seeded, glowMap, banner, glass, figure, paint } from './art.js'
import { dist } from './world.js'

const vertexShader = `
varying vec2 tex;
varying vec3 pos, norm;
void main(){
  pos=position; norm=normal; tex=uv;
  gl_Position = projectionMatrix * viewMatrix * vec4(pos,1.);
}`
const fragmentShader = `
varying vec2 tex;
varying vec3 pos,norm;
uniform sampler2D surface;
uniform vec3 lights[6], eye;
uniform float t, chapel, luminous, flash;
void main(){
  vec4 s=texture2D(surface,tex);
  if(s.a<.5) discard;
  float d=length(pos-eye);
  vec3 n=gl_FrontFacing?norm:-norm;
  vec3 base=vec3(.18,.21,.29)*(.8+.2*n.y);
  vec3 fire=vec3(1.,.425,.115);
  float r=length(pos.xz-vec2(8.,5.));
  base += vec3(.12,.52,.63)*(2.4/(1.+r*r*.28))*chapel;
  base+= (vec3(.83,.61,.43)+flash*fire*4.)/(1.+.49*d*d);
  for(int i=0;i<6;i++){
    vec3 v=lights[i]-pos;
    float flicker=1.+.06*sin(t*11.+v.x)+.04*sin(t*19.-v.z);
    float a=max(0.,dot(n,normalize(v)));
    base+=fire*(.4+1.66*a)*flicker/(.43+dot(v,v)*1.12);
  }
  vec3 color=base*s.rgb;
  color*=.72+.28*smoothstep(.0,.42,pos.y+abs(n.y));
  color=mix(color,s.rgb*1.19,luminous);
  vec3 haze=mix(vec3(.045,.046,.085),vec3(.07,.17,.2),chapel);
  color=mix(color,haze,smoothstep(3.,20.,d)*.78);
  gl_FragColor=vec4(color*vec3(.95,.94,.98),1.);
}`

export function createView(canvas) {
  const renderer = new T.WebGLRenderer({ canvas, alpha: false, antialias: false })
  const scene = new T.Scene(),
    cam = new T.PerspectiveCamera(68, 1, 0.045, 32)
  const iso = new T.OrthographicCamera(-10, 10, 7, -7, 0.01, 80)
  scene.background = new T.Color(0x10101c)
  const glow = glowMap(),
    stone = masonry(),
    floor = masonry(true),
    trim = masonry(false, true)
  const cloth = banner(),
    windowMap = glass()
  const solid = (color) =>
    paint(2, 2, (g) => {
      g.fillStyle = color
      g.fillRect(0, 0, 2, 2)
    })
  const gold = solid('#b08341'),
    black = solid('#30232a'),
    wax = solid('#edd295')
  const flame = paint(32, 64, (g) => {
    for (const [c, d] of [
      ['#ff6300', 'M16 62Q-3 52 11 27L15 39Q23 25 15 1Q39 54 16 62Z'],
      ['#fff184', 'M14 62Q6 49 20 29L24 49L20 61Z'],
    ]) {
      g.fillStyle = c
      g.fill(new Path2D(d))
    }
  })
  const sprites = new Map(),
    maps = new Map(),
    staticGroup = new T.Group()
  scene.add(staticGroup)
  const lights = Array.from({ length: 6 }, () => new T.Vector3(0, -100, 0))
  const uniforms = {
    lights: { value: lights },
    eye: { value: new T.Vector3() },
    t: { value: 0 },
    chapel: { value: 1 },
    flash: { value: 0 },
  }
  const materials = new Map()
  const marker = new T.Group()
  const gilded = new T.MeshBasicMaterial({ color: 0xf4ca72, side: T.DoubleSide })
  const ring = new T.Mesh(new T.RingGeometry(0.48, 0.51, 32), gilded)
  ring.rotation.x = -Math.PI / 2
  const arrow = new T.Mesh(new T.ConeGeometry(0.17, 0.39, 3), gilded)
  arrow.rotation.x = -Math.PI / 2
  arrow.position.z = -0.72
  marker.add(ring, arrow)
  scene.add(marker)
  const torches = [],
    roofs = [],
    particles = []
  let lastKey = '',
    lastSize = '',
    lastWorld
  function build(w, over) {
    staticGroup.traverse((o) => {
      if (o.isMesh || o.isPoints) o.geometry.dispose()
      if (o.isSprite || o.isPoints) o.material.dispose()
    })
    staticGroup.clear()
    torches.length = roofs.length = particles.length = 0
    lights.forEach((v) => v.set(0, -100, 0))
    const rand = seeded(605),
      parts = new Map()
    const add = (map, geometry, x, y, z, rot = 0, roof = false) => {
      geometry.rotateY(rot).translate(x, y, z)
      const key = map.id + '-' + roof
      if (!parts.has(key)) parts.set(key, { map, roof, shapes: [] })
      parts.get(key).shapes.push(geometry)
    }
    function box(map, x, y, z, a, b, c, rot = 0, roof = false) {
      add(map, new T.BoxGeometry(a, b, c), x, y, z, rot, roof)
    }
    function face(map, x, y, z, a, b, rot = 0) {
      add(map, new T.PlaneGeometry(a, b), x, y, z, rot)
    }
    function sprite(map, x, y, z, a, b, color, blend = false) {
      const o = new T.Sprite(
        new T.SpriteMaterial({
          map,
          color,
          depthWrite: false,
          blending: blend ? T.AdditiveBlending : T.NormalBlending,
        }),
      )
      o.position.set(x, y, z)
      o.scale.set(a, b, 1)
      staticGroup.add(o)
      return o
    }
    function fire(x, y, z, s) {
      const orb = sprite(glow, x, y, z, s * 4, s * 4, 0xff751c, true)
      const f = sprite(flame, x, y, z, s * 0.52, s, 0xffffff, true)
      torches.push({ orb, f, s })
    }
    function column(x, z) {
      if (over) {
        box(stone, x, 0.58, z, 1, 1.16, 1)
        box(trim, x, 0.12, z, 1.29, 0.24, 1.29)
        box(trim, x, 1.17, z, 1.2, 0.12, 1.2)
        box(trim, x, 1.29, z, 1.04, 0.12, 1.04)
        const fx = x + (x < 8 ? 0.55 : -0.55)
        lights.find((v) => v.y < 0)?.set(fx, 1.13, z + 0.72)
        fire(fx, 1.05, z + 0.63, 0.59)
        return
      }
      const shaft = new T.BoxGeometry(1, 6.4, 1),
        uv = shaft.attributes.uv
      for (let k = 0; k < uv.count; k++) uv.setXY(k, uv.getX(k), uv.getY(k) * 3.5)
      add(stone, shaft, x, 3.2, z)
      for (const [y, b, a] of [
        [0.13, 0.26, 1.38],
        [0.32, 0.13, 1.24],
        [0.43, 0.09, 1.14],
        [2.76, 0.1, 1.17],
        [2.9, 0.18, 1.28],
        [3.06, 0.14, 1.42],
      ]) {
        box(trim, x, y, z, a, b, a)
      }
      for (const i of [-1, 1])
        for (const j of [-1, 1]) {
          add(trim, new T.CylinderGeometry(0.135, 0.15, 2.32, 8), x + i * 0.46, 1.6, z + j * 0.46)
        }
      face(cloth, x, 2.12, z + 0.526, 0.78, 1.79)
      box(gold, x, 3.03, z + 0.57, 1, 0.045, 0.045)
      const side = x < 8 ? 1 : -1
      const fx = x + 0.77 * side
      box(black, fx, 1.57, z + 0.3, 0.09, 0.57, 0.09)
      box(black, fx - 0.13 * side, 1.41, z + 0.3, 0.35, 0.07, 0.07)
      add(gold, new T.CylinderGeometry(0.14, 0.06, 0.18, 8), fx, 1.85, z + 0.3)
      fire(fx, 2.11, z + 0.3, 0.52)
      lights.find((v) => v.y < 0)?.set(fx, 2.05, z + 0.75)
      for (let i = 0; i < 6; i++) {
        const cx = x + side * (0.56 + rand() * 0.31),
          cz = z + 0.72 + rand() * 0.27,
          h = 0.08 + rand() * 0.24
        add(wax, new T.CylinderGeometry(0.036, 0.04, h, 7), cx, h / 2, cz)
        fire(cx, h + 0.045, cz, 0.115)
      }
      sprite(glow, x + side * 0.73, 0.21, z + 0.82, 1.4, 1, 0xff7924, true)
    }
    function arch(z) {
      // Each half of the pointed vault is a separate circular arc.
      const R = 3.22,
        span = Math.acos(1 - 2.38 / R)
      for (const s of [-1, 1])
        for (let j = 0; j < 15; j++) {
          const a = ((j + 0.5) * span) / 15
          const g = new T.BoxGeometry(0.44, (R * span) / 15 - 0.008, 0.78)
          g.rotateZ(s * a)
          add(
            j % 2 ? trim : stone,
            g,
            8 + s * (2.38 - R + R * Math.cos(a)),
            3.1 + R * Math.sin(a),
            z,
            0,
            true,
          )
        }
    }
    if (!w.live) {
      for (const z of [7, 11, 15]) {
        arch(z)
        for (const x of [5, 11]) column(x, z)
      }
      if (!over) {
        face(windowMap, 8, 4.04, 4.54, 3.18, 3.18)
        sprite(glow, 8, 4.04, 4.65, 7, 7, 0x3cc7df, true)
        for (const x of [5.9, 10.1]) face(cloth, x, 2.83, 4.54, 1.03, 2.5)
        for (const x of [7.34, 8.66]) box(trim, x, 1.03, 4.62, 0.23, 2.06, 0.26)
        box(trim, 8, 2.12, 4.62, 1.62, 0.25, 0.33)
      }
      for (let i = 0; i < 210; i++) {
        const x = 2 + rand() * 12,
          z = 5 + rand() * 11
        if (Math.abs(x - 8) < 1.7 && rand() < 0.92) continue
        const a = 0.035 + rand() * 0.15
        box(rand() < 0.5 ? stone : trim, x, 0.015, z, a, a * 0.55, a * 0.82, rand() * 4)
      }
    }
    const minX = w.live ? Math.floor(w.player.x / 6) * 6 - 13 : 0,
      minZ = w.live ? Math.floor(w.player.z / 6) * 6 - 13 : 0
    for (let z = Math.max(0, minZ); z < Math.min(w.grid.length, minZ + 32); z++) {
      for (let x = Math.max(0, minX); x < Math.min(w.grid[z].length, minX + 32); x++) {
        const tile = w.grid[z][x]
        if (tile === '#') {
          if (!w.live && (x === 5 || x === 11) && [7, 11, 15].includes(z)) continue
          if (
            [
              [0, 1],
              [1, 0],
              [-1, 0],
              [0, -1],
            ].every(([a, b]) => w.grid[z + b]?.[x + a] === '#')
          )
            continue
          const h = over ? 0.65 : w.live ? 3 : 6.4
          const g = new T.BoxGeometry(1, h, 1),
            uv = g.attributes.uv
          for (let k = 0; k < uv.count; k++) uv.setXY(k, uv.getX(k) * 0.66, uv.getY(k) * h * 0.66)
          add(stone, g, x, h / 2, z)
          box(trim, x, 0.13, z, 1.07, 0.26, 1.07)
        } else {
          add(floor, new T.PlaneGeometry(1, 1).rotateX(-Math.PI / 2), x, 0, z)

          if (tile === 'D') {
            const rot = w.grid[z - 1]?.[x] === '#' ? Math.PI / 2 : 0
            for (let i = -4; i <= 4; i++)
              box(black, x + Math.cos(rot) * i * 0.11, 1, z + Math.sin(rot) * i * 0.11, 0.057, 2, 0.057)
            for (const y of [0.2, 1.5, 1.9]) box(gold, x, y, z, 1, 0.075, 0.07, rot)
          }
        }
      }
    }
    if (!over) {
      const top = new T.PlaneGeometry(42, 42).rotateX(Math.PI / 2)
      const uv = top.attributes.uv
      for (let i = 0; i < uv.count; i++) uv.setXY(i, uv.getX(i) * 24, uv.getY(i) * 24)
      add(stone, top, w.live ? minX + 16 : 8, w.live ? 3 : 6.4, w.live ? minZ + 16 : 9)
    }
    for (const { map, roof, shapes } of parts.values()) {
      if (!materials.has(map))
        materials.set(
          map,
          new T.ShaderMaterial({
            uniforms: {
              ...uniforms,
              surface: { value: map },
              luminous: { value: map === windowMap ? 1 : 0 },
            },
            vertexShader,
            fragmentShader,
            side: T.DoubleSide,
          }),
        )
      const mesh = new T.Mesh(mergeGeometries(shapes), materials.get(map))
      staticGroup.add(mesh)
      if (roof) roofs.push(mesh)
    }
    if (!w.live) {
      for (let i = 0; i < 220; i++) particles.push(2 + rand() * 12, rand() * 5, 5 + rand() * 11)
      const g = new T.BufferGeometry()
      g.setAttribute('position', new T.Float32BufferAttribute(particles, 3))
      staticGroup.add(
        new T.Points(
          g,
          new T.PointsMaterial({ color: 0xffc789, size: 0.012, transparent: true, opacity: 0.65 }),
        ),
      )
    }
  }
  function render(w, view, time) {
    const { x, z, yaw, pitch, over, fov, flash, bob } = view
    const size = canvas.clientWidth + '/' + canvas.clientHeight
    const aspect = canvas.clientWidth / canvas.clientHeight
    if (lastSize !== size) {
      const width = Math.min(1152, canvas.clientWidth)
      renderer.setSize(width, Math.ceil(width / aspect), false)
      lastSize = size
    }
    const key = [
      over,
      w.version,
      w.live && Math.floor(w.player.x / 6),
      w.live && Math.floor(w.player.z / 6),
      w.entities.filter((e) => e.type === 'door').length,
    ].join('/')
    if (key !== lastKey || lastWorld !== w) {
      build(w, over)
      lastKey = key
      lastWorld = w
    }
    roofs.forEach((mesh) => (mesh.visible = !over))
    uniforms.eye.value.set(x, 1.42, z)
    uniforms.t.value = time
    uniforms.chapel.value = w.live ? 0 : 1
    uniforms.flash.value = flash
    cam.position.set(x, 1.42 + bob, z)
    cam.rotation.set(pitch, -yaw, 0, 'YXZ')
    cam.aspect = aspect
    cam.fov = fov
    cam.updateProjectionMatrix()
    const center = Math.max(6, Math.min(z, 11.4))
    iso.position.set(x + 7, 13, center + 7)
    iso.lookAt(x, 0, center)
    marker.visible = over
    marker.position.set(x, 0.035, z)
    marker.rotation.y = -yaw
    iso.left = -6 * aspect
    iso.right = 6 * aspect
    iso.top = 6
    iso.bottom = -6
    iso.updateProjectionMatrix()
    for (const [i, { orb, f, s }] of torches.entries()) {
      f.scale.y = s * (1 + 0.14 * Math.sin(time * 13 + i * 55))
      orb.material.opacity = 0.68 + 0.09 * Math.sin(time * 19 + i)
    }
    const active = new Set()
    for (const e of [...w.entities, ...(over ? [w.player] : [])]) {
      if (e.type === 'door' || dist(w.player, e) > 14) continue
      active.add(e)
      const hero = e === w.player,
        kind = hero ? 'npc' : e.type === 'exit' ? 'relic' : e.type
      if (!maps.has(kind)) {
        const texture = figure(kind)
        texture.colorSpace = T.SRGBColorSpace
        maps.set(kind, texture)
      }
      if (!sprites.has(e)) {
        const sprite = new T.Sprite(new T.SpriteMaterial({ map: maps.get(kind), alphaTest: 0.45 }))
        const shadow = new T.Mesh(
          new T.PlaneGeometry(1.8, 0.88),
          new T.MeshBasicMaterial({ map: glow, transparent: true, color: 0x08020a, depthWrite: false }),
        )
        shadow.rotation.x = -Math.PI / 2
        scene.add(sprite, shadow)
        sprite.userData.shadow = shadow
        sprites.set(e, sprite)
      }
      const obj = sprites.get(e),
        h = over ? 1.42 : kind === 'item' ? 1 : 1.82
      obj.position.set(
        hero ? x : e.x,
        h / (over ? 3 : 2) + (kind === 'enemy' ? 0.035 * Math.sin(time * 3) : 0),
        hero ? z : e.z,
      )
      obj.scale.set(h * 0.75, h, 1)
      obj.userData.shadow.position.set(obj.position.x, 0.012, obj.position.z)
      obj.material.color.set(e.hurt > time ? 0xff4933 : 0xffffff)
    }
    for (const [e, o] of sprites)
      if (!active.has(e)) {
        const shadow = o.userData.shadow
        scene.remove(o, shadow)
        shadow.geometry.dispose()
        shadow.material.dispose()
        o.material.dispose()
        sprites.delete(e)
      }
    renderer.render(scene, over ? iso : cam)
  }
  return render
}
