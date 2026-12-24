# Malocchio

A switchable first-person camera and input adapter for a local browser build of [DevilutionX](https://github.com/diasurgical/DevilutionX). Press **G** to change perspective in the same session. The live camera runs inside the WebAssembly build, between the engine’s world and interface passes. The engine owns movement, combat, inventory, quests and saves.

**For the game’s own graphics and interface**, follow [Build the live camera](#build-the-live-camera). The images below are from the separate control study. The downloadable source excludes game artwork.

![Original test chapel in first person](screenshots/chapel.png)

[Isometric study](screenshots/isometric.png) · [Combat](screenshots/encounter.png) · [Controls](screenshots/controls.png)

## Try the standalone control study

The screenshots show **Chapel of Ash**, an independent test room with original artwork. No game archive is required. Start with a recent desktop browser with WebGL 2, keyboard and mouse. Open the standalone HTML download, or use Node.js 22 or 24 in this directory.

```sh
npm ci
npm start
```

Open <http://127.0.0.1:3000>. Click an empty part of the world to capture the mouse. Aim at the warden, cast with F and move toward the gate. Use E while adjacent and facing the gate, then recover the seal beyond it. Press H to restart or change the field of view and mouse sensitivity. The isometric test camera shows the same room, with a gold triangle indicating your facing direction.

| Input | Action |
| --- | --- |
| G or eye icon | Switch perspectives |
| W / A / S / D | Step forward, strafe or back up relative to camera heading |
| Mouse or arrow keys | Look around |
| Left click or Space | Attack |
| Right click or F | Cast the selected spell |
| E | Interact with a nearby target |
| 1 / 2 | Use a healing or mana potion |
| M | Toggle a local map |
| Ctrl | Release the mouse. Click in the world to capture again |
| H | Open study settings |

The demonstration uses its own small simulation to exercise the renderer. These rules, entities and inventory never enter DevilutionX. All targeting is horizontal and tile-based. Vertical look adjusts the camera only.

## Build the live camera

The adapter links into an Emscripten build of DevilutionX. It does not attach to an existing desktop process. The source checkout stays clean. The default path is solo. The live launcher also offers an experimental private lobby for trusted players. Sound is disabled.

The Linux x86-64 build was tested with Emscripten 4.0.23, CMake 3.31.6, Ninja, Git, Python 3 and Bash. Install the [Emscripten SDK](https://emscripten.org/docs/getting_started/downloads.html), then run the following from the project directory. Use the actual SDK path on your machine.

```sh
/path/to/emsdk/emsdk install 4.0.23
/path/to/emsdk/emsdk activate 4.0.23
source /path/to/emsdk/emsdk_env.sh
npm ci
npm run engine
npm start
```

The first engine build downloads [the pinned revision](https://github.com/diasurgical/DevilutionX/tree/9c2c9388771be059df9e2ffd4c8fae636cd26199) and dependencies. Set DX_SOURCE to an existing clean checkout at that commit, DX_BUILD to a build directory or JOBS to change parallelism. By default, downloads and intermediates stay under .engine/. The compiled files go in dist/engine/. Running npm start rebuilds the front end and preserves this directory.

1. Open <http://127.0.0.1:3000/?live> in a recent desktop Chromium browser to skip the study and go straight to the local file picker. Use the included server for the cross-origin isolation headers needed by WebAssembly threads. A page opened directly from disk runs the study only.
2. Set your field of view and look speed, then select **[spawn.mpq](https://github.com/diasurgical/devilutionx-assets/releases/latest/download/spawn.mpq)** for the free shareware portion or your own legally obtained **DIABDAT.MPQ** for the full game. The [upstream README](https://github.com/diasurgical/DevilutionX#readme) links to the shareware download. Keep the original filename. The browser mounts the archive in memory for this page. The local server serves build artifacts only and has no upload endpoint. Expect to select the file again after a reload.
3. Start a single-player game in the native UI. Once gameplay starts, press **G**. Press **G** again to return to the isometric camera. The engine draws the control panel, belt, flasks, spell icon, inventory and menus in both views. The study HUD stays hidden. In dungeons the camera draws the equipped weapon in first person.
   - Use WASD to move. Click an empty part of the world to capture the mouse. Turn with the mouse or arrow keys. Aim at an enemy and attack with left click or Space. Cast with right click or F. E interacts with adjacent objects, townspeople, portals and stair triggers.
   - Tap Ctrl to release the pointer and hover over an entity. A visible enemy has a red outline, a townsperson or interactive object has a gold outline and loot has a blue outline. In mouse look, the center reticle replaces the glove. The native info box identifies the outlined entity. Left-click a highlighted entity to target that exact sprite. Adjacent townspeople, items and objects use the native interaction. Enemies use the equipped weapon. Right-click a visible enemy with the free pointer to request the selected spell at its tile. The engine still checks casting rules. A click outside reach leaves the pointer free. Click empty space to resume mouse look.
   - To talk, stand one tile from a townsperson and face them. With the mouse captured, left-click to open their native menu. The game takes the mouse back while the menu is open. Press Escape to leave, then click empty space to resume looking around. In shareware, the shop opens but selecting Talk to Griswold displays the shareware restriction.
   - Press **Tab** to toggle the native automap over the current view. The map keeps its original isometric orientation as you turn. In the standalone study, use M for its separate local map.
   - Hold Ctrl to interact directly with the engine across the full canvas. Click empty space again to resume looking around. Long loading screens can also release the mouse. After 20 seconds without a frame the adapter returns to the native view.
   - Use the engine’s usual interface keys, including I for inventory, C for character, and number keys for belt slots. Close panels before resuming movement. You can also launch from the study with **H** and **Play with DevilutionX**.
4. Use a fresh test character. The upstream browser port uses IndexedDB for saves. A test Warrior with a purchased bow reloaded successfully from a persistent Chromium profile. Keep backups of existing saves.

### Private multiplayer rooms

1. Run one copy of the included Node server. Open `/?live` in two separate Chromium profiles with fresh saves. Each participant needs their own local game archive of the same edition.
2. **Before choosing files**, the host enters a nickname and clicks **Create room**. Share the code privately. The guest enters it and clicks **Join room**. The roster shows lobby membership. A checkmark means the file selection was accepted.
3. Each player chooses their MPQ locally, selects **Multi Player** in the game menu and creates or selects a multiplayer hero. The host chooses **Create Public Game**, difficulty and speed. Guests wait for **ROOM** under **Public Games** and select it. The native UI calls the discovery provider ZeroTier. This build routes discovery and play over the room's WebSocket connection. Other rooms cannot see a public game.
4. Keep the host tab open. Each player can press **G** independently. Chat, death screens and menus return control to the native UI. Quit from the game menu before closing the tab. Reload to change rooms.

The relay listens on 127.0.0.1 by default. It keeps only live room state in memory. For different devices a trusted operator would need to provide the same HTTPS origin for the page and WebSocket upgrade at `/room`, preserve Host and the COOP/COEP headers, and restrict access. No public server is provided. Invite codes are bearer secrets. The relay can read packets and has no accounts, moderation or end-to-end encryption. Only use this build with trusted peers. A hard disconnect may require everyone to reload. The host closing the lobby ends it. Host migration and reconnect are unsupported.

[relay.cpp](engine/relay.cpp) instantiates the engine's existing network protocol with a browser transport. A [Web Worker](src/relay-worker.js) drains two bounded shared-memory queues even when the native menu is waiting for a join response. The [server](tools/lobby.js) only forwards packets within a room. Browser camera state and MPQs stay local. The engine sends native gameplay and character data. [network_threads.hpp](engine/network_threads.hpp) selects a real worker thread and recursive locks for two networking translation units at compile time. The upstream browser thread helper would run the network handler inline and block gameplay. The engine source files remain unchanged.

### Local session log

Enable **Local session log** before choosing your MPQ. It starts disabled. During a game, press **Alt+J** to show or hide the panel in either view. Press **Alt+Shift+J** to download a JSON snapshot, or release the pointer with Ctrl and click **Save JSON**. Opening the panel leaves the game running.

The report belongs to one browser tab. Nothing is uploaded, added to game saves or sent to the room. Each new game replaces the previous report. Download it before starting another game or reloading. Exports include in-game hero names. Review the file before sharing it.

| Measurement | What the client saw |
| --- | --- |
| Hero kills | A player kill callback increased the engine's kill count for that monster type. Minions are excluded as victims. Slot and character name identify the hero. A new occupant starts a new row. |
| Drops | Ground items appended while processing an observed kill. One gold pile counts as one drop. |
| Gold dropped | The sum of those piles, regardless of who picks them up. |
| Timeline | Game start and end, observed roster changes, local level changes, kills and their drops. The panel shows the five most recent entries. |

[The observer](engine/observations.cpp) wraps game start, exit and the local and synchronized player kill functions in the pinned build. It forwards every call once. The existing game tick callback checks the roster and level even in the original view. Deaths that bypass these functions, including some scripted deaths, can be absent. Floor items already present, chests, player discards, pickups, damage and assists are outside this version.

In multiplayer, `source` distinguishes a local callback from a death reported by a peer on the active level. The engine supplies the credited player. A peer report can reflect a scripted death. Different clients may see the same kill, and events on other levels can be missing. Never sum two clients' reports as a party total or use them as authoritative evidence for enforcement.

The [version 1 JSON report](src/session.js) includes per-hero counts, full-session totals and up to 500 recent events. `omitted` counts discarded events. The timestamps `startedAt` and `endedAt` are Unix milliseconds. A null end time indicates a snapshot taken during play. Each event has a session-local `id` and elapsed wall-clock `ms`. Each drop's `kill` references its kill event ID, which may have aged out of the history. The item name is the base label, with quality and gold amount stored separately.

### What is verified

The engine compiles and links with the adapter, with a clean upstream Git diff. Chromium initializes the WebAssembly runtime, loads the packaged assets and mounts a synthetic test file. Browser tests exercise camera toggling and command encoding with synthetic frames. A separate live test used the shareware archive in Chromium. It created a Warrior, entered Tristram, switched to first person, compared the lower panel pixel for pixel, opened and closed inventory, moved north and switched back with the character at the new tile. A separate walk entered level 1 of the Cathedral from Tristram, kept first person selected through loading, then turned and switched to the isometric view at the same tile. The town check opened the automap and clicked Griswold with both captured and free pointers. A distant click left the shop closed. A live Cathedral run used repeated direct clicks on a Fallen One, observed the kill, clicked the dropped gold and checked inventory. Object clicks, explicit spell targets and portals have command-level tests. Live object and portal coverage is incomplete. Two recorded Cathedral runs used Space for melee, showing a skeleton falling and the warrior taking damage during a second fight. The game continues to resolve hits and damage. A separate test used a short bow bought at the forge, equipped through inventory and fired at enemies in the Cathedral. Spells, other weapon classes and the retail archive remain unverified.

The live renderer uses the tiles, animations, objects, items and effects currently available to the engine. An archive is required for live graphics. Shareware has fewer assets than the retail release. The original artwork is isometric. The camera estimates building depth and wall height, groups neighboring town tiles into facades and adds a palette-based horizon where the game has no sky. Roof seams, flat structures, missing surfaces and imperfect occlusion can occur. The camera selects view-relative frames for directional monsters, corpses and other players. Some sprites have only one view. [actors.hpp](engine/actors.hpp) converts projectile offsets back to tile coordinates and limits close-up actor scaling. Torch glow follows the engine animation frame. The ceiling, masonry, contact shadows and fire glow are camera effects. Press G for the original view whenever needed.

The two-profile Chromium check used the shareware archive on one machine. Both game instances entered Tristram, reported two participants, agreed on a host movement and switched views independently. Room tests cover four seats, rejection of a fifth, private routing, edition mismatch and host departure. An earlier run showed the native timeout warning and a movement check failed. Repeat tests with a forward step succeeded. Long sessions, internet latency, four actual game clients, cooperative combat, portal travel, death and revival still need live verification.

### Movement and combat

The render pass reads DevilutionX’s own walking fraction from `AnimationInfo::getAnimationProgress()` for the player and walking monsters. [stride.hpp](engine/stride.hpp) interpolates from the current tile to the accepted adjacent destination. Each frame uses only the current engine state. Standing, interrupted movement and level changes clear the step offset immediately. The slight vertical camera motion also returns to zero at the end of a step. This has no effect on command timing, collision, hit checks or saves.

[picking.hpp](engine/picking.hpp) tests the pointer against visible sprite pixels and depth, with a small tolerance for gaps. A drawing hook temporarily supplies the selected entity to the native info box. [cursor_scope.hpp](engine/cursor_scope.hpp) restores the previous cursor selection before game logic resumes.

### Equipped items in first person

In a dungeon, open **I** to compare the first-person equipment with the items in both hand slots. Close the inventory to see any changes. Town, spellcasting and the native panels keep the equipment out of the way. The standalone study uses separate demonstration artwork.

The adapter asks DevilutionX for each usable equipped item's inventory sprite via `GetInvItemSprite`. It renders it on a temporary indexed surface in the running game. [equipment.hpp](engine/equipment.hpp) uses the visible bounds to align the grip, projects the weapon in perspective and curves the shield over the other arm. No item images are stored in this repository or exported by the renderer. Items that share inventory artwork also share it here.

The game supplies the timing for swings, bow release and shield blocks. The original inventory art is a flat, low-resolution view. Enlargement, grip placement and bending are approximations, particularly for diagonal and custom items. The hands, bracers and nocked arrow use original geometry. Once fired, missiles come from DevilutionX, as do damage, monster death animations and corpses.

### Walking out of Tristram

In the shareware town, walk from the starting cottages past the blacksmith at (62, 63) and the tavern at (55, 62). Follow the outskirts past the trees and stone walls to the red path leading to the cathedral. The entrance trigger is at (25, 29). Stop a few tiles short of it for an exterior view. The town map and movement rules come from the running game.

The outdoor camera uses a pitched perspective projection. Screen rays intersect the ground, and the inverse transform projects surfaces and animated characters into a shared depth buffer. The camera clips triangles near the eye and interpolates texture coordinates using reciprocal depth. Try strafing at the forge and looking up under its canopy. The posts should move past the wall behind them.

[engine/town.hpp](engine/town.hpp) registers six structures to the stock Tristram map. These include the starting cottage, smithy, tavern, Gillian’s cottage, a cottage on the outskirts and the cathedral exterior. Walls, gables, roofs, posts and the rounded porch use hand-fitted dimensions. Their texture coordinates refer to the live isometric view in units of an 80 × 40 diamond. The renderer assembles that view from the current tiles in memory. Hidden sides reuse visible surfaces, so some doors and windows repeat. The hearth and threshold have additional palette lighting. These shapes and lights only affect the camera.

The low stone walls along the route are projected one tile at a time, including their tops and end caps. Areas with too little visible stone use generated masonry in the town palette. Trees, other props and unmapped buildings still use flat projections. Their silhouettes can change when adjoining tiles enter view. Some seams, exaggerated slopes and discrepancies between a reconstructed wall and a collision tile remain possible. Alternate town layouts use the general projection. The dungeon renderer has its own camera geometry.

### Cathedral rendering

The camera uses the live floor, objects, animated sprites, palette and visibility checks. The original isometric tiles lack a complete front or rear view. The renderer therefore builds rounded steps, risers, recessed arches and stone columns from geometry and procedural shading. These features are a visual interpretation. The room layout, lighting levels, collision and level triggers remain with DevilutionX. The stair treatment targets the paired entrance tiles 128 and 129 in the Cathedral. Stairs down and other tilesets still rely on the general projection. The light halo on visible braziers is a camera effect.

### How the boundary works

[Open the architecture diagram](engine/architecture.svg) or edit the [Graphviz source](engine/architecture.dot).

The browser runs a single WebAssembly build. The two world views share one player, level, inventory and timeline. The adapter links against the pinned engine at build time.

```mermaid
flowchart TD
    controls["WASD, mouse and keys"] --> bridge["Malocchio input adapter"]
    mpq[("Local MPQ")] -->|Tiles, sprites and palettes| dx["DevilutionX game loop"]
    bridge -->|Native action or move request| dx
    dx -->|Player and nearby tiles| bridge
    dx -->|World and animation state| views{"G · view switch"}
    views -->|Isometric| iso["Keep the native world view"]
    views -->|First person| camera["Project visible tiles and actors"]
    camera --> gear["Place equipped sprites and hands"]
    gear --> pick["Outline the visible target"]
    pick -.->|Free click supplies tile and entity ID| bridge
    pick --> hud["Native automap, info box and HUD"]
    iso --> hud
    hud --> canvas["Browser canvas"]
    dx -->|Opt-in local events| log["Session log in this tab"]
    log -->|Manual export| file["JSON snapshot"]
    dx <-->|Native multiplayer packets| transport["Optional browser transport"]
    transport <-->|Shared queues| worker["Web Worker"]
    worker <-->|WebSocket| room["Private room relay"]
    room <-->|WebSocket| peer["Other browser with its own engine and MPQ"]
```

The camera samples each accepted step at the engine's animation progress. It draws the first-person world over the native viewport before the interface pass. Pressing G again bypasses that camera pass. The controls in the original view go directly to the engine.

- [engine/selection.hpp](engine/selection.hpp) identifies the visible entity under a free click by its tile, type and slot. The bridge checks reach and sight, then the adapter checks the current occupant before acting. Covered pixels and empty ground cannot target an entity behind them.
- [engine/attach.cmake](engine/attach.cmake) links the camera and controller adapter at configure time. The linker hooks are specific to the pinned revision. No upstream file is edited.
- [engine/adapter.cpp](engine/adapter.cpp) samples nearby cells and player values during active gameplay ticks. The adapter sends existing walk commands and uses the game's action, spell and belt functions. A scoped cursor selection temporarily supplies the aimed tile and restores the prior selection afterward.
- [engine/perspective.cpp](engine/perspective.cpp) draws the camera once before the native automap when it is active, or before item labels when the map is closed. It uses the engine’s existing tile and sprite drawing functions and indexed palette. [engine/projection.hpp](engine/projection.hpp) handles tilt, near clipping and perspective-correct texture sampling for town. The rest of the native interface pass runs in its normal order. Temporary render surfaces stay in WebAssembly memory. [engine/cathedral.hpp](engine/cathedral.hpp) contains the step intersections used by the camera.
- [src/bridge.js](src/bridge.js) decodes a frame, maps input to one tile command and mounts a local archive. The JavaScript side does not retain WebAssembly memory views between frames.
- [src/scene.js](src/scene.js) and [src/art.js](src/art.js) build the Three.js study only. [src/world.js](src/world.js) contains camera math, targeting and the isolated study. Only the study applies its own damage or advances enemy positions.

### Reproduce the checks

```sh
npm test
npm run build
npx playwright install chromium
npm run screenshots
npm run smoke
```

The smoke test exercises the journal controls and export with sample events. The Cathedral test checks the exported hero and level history. The multiplayer test enables logging for the host only and checks both hero names. The smoke test requires the optional engine build. It stops before the game's main function and sends synthetic frames across the browser interface. Set CHROME to an existing Chromium executable to use that browser instead of installing Playwright's Chromium. The screenshot script replaces the four PNG files under screenshots/. Only run it with the test room.

To check the real game loop, run the following with a local copy of the shareware archive after building the engine and browser page. This test uses a fresh, temporary Chromium profile and the default English menus. It does not touch your personal saves.

```sh
npm run shareware -- /path/to/spawn.mpq
```

Add `--town` to walk to the forge, verify the hover label, test an out-of-range click, toggle the automap and open the shop using both mouse look and the free pointer. The test saves screenshots in review/ and checks that the menu takes control of the pointer. The shop and the cathedral can be tested separately.

```sh
npm run shareware -- /path/to/spawn.mpq --town
```

For a repeatable visual check, the longer test walks from Tristram using WASD events, takes a few steps back, captures the entrance, inventory and equipped items, turns and toggles to isometric. It writes PNGs to the ignored review/ directory. The dungeon layout and encounters vary from run to run. The geometry checks use a C++17 compiler and require no game data.

```sh
npm run shareware -- /path/to/spawn.mpq --cathedral
c++ -std=c++17 test/stairs.cpp -o dist/check-stairs
./dist/check-stairs
c++ -std=c++17 test/projection.cpp -o dist/check-projection
./dist/check-projection
c++ -std=c++17 test/camera.cpp -o dist/check-camera
./dist/check-camera
c++ -std=c++17 test/actors.cpp -o dist/check-actors
./dist/check-actors
```

Run the two-profile multiplayer check with English menus and the same local shareware archive. Test screenshots go to `review/multiplayer/`.

```sh
npm run multiplayer -- /path/to/spawn.mpq
```

## Licensing

The original Malocchio source and original artwork are offered under [MIT](LICENSE). The standalone HTML includes the Three.js MIT and Cinzel SIL Open Font License notices. No MPQ, upstream engine binary, proprietary game data or code from the [Drelvak project](https://drelvak.pages.dev/diablo-first-person/) is included in the source distribution. Its published description inspired the switchable perspective and controls.

DevilutionX is separately licensed under the [Sustainable Use License](https://github.com/diasurgical/DevilutionX/blob/9c2c9388771be059df9e2ffd4c8fae636cd26199/LICENSE.md). This restricts redistribution to free, noncommercial use. The combined build is subject to those terms. The build script copies the upstream license and [modification notice](engine/NOTICE.md) into dist/engine/. Preserve upstream and third-party notices and review dependency licenses before distributing any combined binary. Keep game archives and saves out of Git.

An independent project, unaffiliated with Blizzard Entertainment, DevilutionX or Drelvak.
