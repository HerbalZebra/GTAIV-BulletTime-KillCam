/// <reference path="./.config/gta_iv.d.ts" />
// -----------------------------------------------------------------------------
// MaxPayneKillCam[mem][dll].js - Max Payne 3 style slow-motion cam for GTA IV (CLEO Redux)
//
// When your gun first hits someone there's a chance the view cuts to a
// cinematic camera beside them in slow motion. While it's running:
//   RT (or left mouse)        keep shooting the body
//   Right stick hold up/down  faster / slower (let go = normal slow motion)
//   Left stick                left/right swings the camera, up/down raises it
//   B (or Backspace)          exit
// The [mem][dll] in the file name lets CLEO read the Xbox controller - keep it.
// You can't be hurt while the cam is running.
// -----------------------------------------------------------------------------

const CFG = {
  chance: 0.25,          // chance the cam starts when your gun first hits someone (0.25 = 1 in 4, 1.0 = every time)
  testMode: false,       // true = show messages on screen and write details to cleo_redux.log
  normalSpeed: 0.2,      // slow-motion speed when the right stick is let go (1.0 = normal)
  slowestSpeed: 0.05,    // right stick held fully down
  fastestSpeed: 0.7,     // right stick held fully up
  speedEase: 8.0,        // how quickly the speed follows the stick
  camDistance: 3.2,      // metres from the target
  camHeight: 0.6,        // starting height above the target
  minHeight: 0.1,
  maxHeight: 2.5,
  rotateSpeed: 1.8,      // left stick swing speed (radians per second)
  fov: 45.0,
  fireGapMs: 150,        // fastest fire rate during the cam (scaled by game speed)
  bulletDamage: 50,
  usesAmmo: true,        // cam shots use your real ammo
  realGunfire: true,     // Niko really fires his gun during the cam (sound, muzzle flash)
  shootMode: 5,          // GTA IV shoot mode used for Niko's real shots
  extraHitBullet: true,  // also fire a hidden bullet so every shot is sure to hit
  staggerShots: 5,       // keep the target standing for this many cam shots so they stagger before going down (0 = off)
  killShotDamage: 1000,  // damage of the final shot that drops them
  maxRange: 50.0,        // how far along your aim it looks for people (metres)
};

// --- constants ---------------------------------------------------------------
const KEY_LMB = 1;
const KEY_BACKSPACE = 8;
const XI_B = 0x2000;
const BONES = [1205, 1203, 1202, 417, 418, 423, 1217, 1224]; // head, chest x2, pelvis, thighs, upper arms
const MELEE_OR_THROWN = [0, 1, 2, 3, 4, 5];                  // unarmed, bat, cue, knife, grenade, molotov

// --- controller via XInput ---------------------------------------------------
let xGet = 0, xBuf = 0, xPad = -1;
try {
  const lib = DynamicLibrary.Load("xinput1_4.dll") || DynamicLibrary.Load("xinput1_3.dll") || DynamicLibrary.Load("xinput9_1_0.dll");
  if (lib) {
    xGet = (lib.getProcedure("XInputGetState") || 0) >>> 0;   // >>> 0 keeps addresses positive
    if (xGet) xBuf = Memory.Allocate(16) >>> 0;
  }
} catch (e) {
  log("MaxPayneKillCam: XInput not available (" + e + "), using keyboard/mouse only");
}

let padErrorLogged = false;
function readPad() {
  try { return readPadRaw(); }
  catch (e) {
    if (!padErrorLogged) { padErrorLogged = true; log("MaxPayneKillCam: controller read failed (" + e + ")"); }
    return { ok: false, buttons: 0, rt: 0, lx: 0, ly: 0, rx: 0, ry: 0 };
  }
}
function readPadRaw() {
  const s = { ok: false, buttons: 0, rt: 0, lx: 0, ly: 0, rx: 0, ry: 0 };
  if (!xGet || !xBuf) return s;
  const pads = xPad >= 0 ? [xPad] : [0, 1, 2, 3];
  for (const i of pads) {
    if (Memory.CallFunctionReturn(xGet, 2, 0, i, xBuf) === 0) {
      xPad = i;
      s.ok = true;
      s.buttons = Memory.ReadU16((xBuf + 4) >>> 0, false);
      s.rt = Memory.ReadU8((xBuf + 7) >>> 0, false);
      s.lx = Memory.ReadI16((xBuf + 8) >>> 0, false) / 32768;
      s.ly = Memory.ReadI16((xBuf + 10) >>> 0, false) / 32768;   // up is positive
      s.rx = Memory.ReadI16((xBuf + 12) >>> 0, false) / 32768;
      s.ry = Memory.ReadI16((xBuf + 14) >>> 0, false) / 32768;   // up is positive
      return s;
    }
  }
  xPad = -1;
  return s;
}

// Sticks straight from the game, used if XInput isn't available
function gameSticks() {
  const st = native("GET_POSITION_OF_ANALOGUE_STICKS", 0);
  if (!st) return null;
  return { lx: st.pLeftX / 128, ly: -st.pLeftY / 128, rx: st.pRightX / 128, ry: -st.pRightY / 128 };
}

// --- helpers -----------------------------------------------------------------
function first(v) {
  // Commands with outputs can come back as a value or an object of values
  if (v && typeof v === "object") { for (const k in v) return v[k]; }
  return v;
}
function vec(v) {
  if (!v) return null;
  if (typeof v.x === "number") return { x: v.x, y: v.y, z: v.z };
  const k = Object.keys(v);
  return k.length >= 3 ? { x: v[k[0]], y: v[k[1]], z: v[k[2]] } : null;
}
function exists(ped) { return ped && native("DOES_CHAR_EXIST", ped); }
function pos(ped) { return vec(native("GET_CHAR_COORDINATES", ped)); }
function bone(ped, b) { return vec(native("GET_PED_BONE_POSITION", ped, b, 0.0, 0.0, 0.0)); }
function screen(text) {
  try { native("PRINT_STRING_WITH_LITERAL_STRING_NOW", "STRING", text, 2000, true); } catch (e) {}
}
function debug(text) {
  if (!CFG.testMode) return;
  log("MaxPayneKillCam: " + text);
  screen("Kill cam: " + text);
}
function deadzone(v) { return Math.abs(v) < 0.18 ? 0 : v; }

// --- finding who you're aiming at ----------------------------------------------
// GTA IV has no "all peds" list for scripts, so look for people along the camera's aim line.
const watched = new Map();   // ped handle -> { seen: last time near your aim (real ms), health }
const handled = new Set();   // peds that already had their first hit

// --- reading the game's own list of people (Complete Edition 1.2.0.59) -------------
// The full-ped pool address comes from the popctl mod's research for this exact build.
// A ped's script handle is (slot << 8) | the slot's flag byte, so every live ped can be listed.
// The script only uses the list after confirming your own character is in it.
const POOL_ADDR_1200 = 0x14B6F1C;
let pool = null;          // { flags, size } once confirmed
let poolTries = 0, poolLastTry = 0;
let poolFrame = 0;

function u(a) { return a >>> 0; }

function tryPool(structAddr, me) {
  try {
    structAddr = u(structAddr);
    if (structAddr < 0x10000) return null;
    const flags = u(Memory.ReadU32(u(structAddr + 4), false));
    const size = Memory.ReadI32(u(structAddr + 8), false);
    if (!(size >= 32 && size <= 4096) || flags < 0x10000) return null;
    const slot = me >>> 8, gen = me & 0xFF;
    if (slot >= size) return null;
    if (Memory.ReadU8(u(flags + slot), false) !== gen) return null;
    return { flags, size };
  } catch (e) { return null; }
}

function findPool(me) {
  // A few tries, a few seconds apart, in case the first check happens mid-load
  if (pool || poolTries >= 5 || Date.now() - poolLastTry < 4000) return;
  poolTries++;
  poolLastTry = Date.now();
  let base = 0;
  try { base = u(Memory.GetImageBase()); } catch (e) {}
  const spots = [];
  if (base) {
    spots.push(u(base + POOL_ADDR_1200 - 0x400000));   // address written for the default 0x400000 base
    spots.push(u(base + POOL_ADDR_1200));               // or as an offset from the base
  }
  spots.push(POOL_ADDR_1200);
  for (const s of spots) {
    let ptr = 0;
    try { ptr = u(Memory.ReadU32(s, false)); } catch (e) {}
    const found = tryPool(ptr, me) || tryPool(s, me);
    if (found) {
      pool = found;
      log("MaxPayneKillCam: found the game's list of people (" + found.size + " slots) - base 0x" + base.toString(16) + ", spot 0x" + s.toString(16));
      return;
    }
  }
  if (poolTries >= 5) log("MaxPayneKillCam: couldn't confirm the game's list of people (base 0x" + base.toString(16) + "), using the slower search instead");
}

function poolPeds(me) {
  const out = [];
  for (let i = 0; i < pool.size; i++) {
    const f = Memory.ReadU8(u(pool.flags + i), false);
    if (f & 0x80) continue;            // empty slot
    const h = (i << 8) | f;
    if (h !== me) out.push(h);
  }
  return out;
}

// GTA IV gives scripts no list of people, so look for them with "closest person to this spot"
// searches: along the camera's aim, along the way Niko is facing, and in rings around him.
// Only the first search flag set to 1 finds people on this game version.
const FLAG_SETS = [[1, 1], [1, 0]];
const foundBy = { aim: 0, facing: 0, rings: 0, list: 0 };
let ringPoints = [], ringIdx = 0, flagIdx = 0;

function addCandidate(ped, me, now) {
  if (!ped || ped === me || !exists(ped)) return false;
  const w = watched.get(ped);
  if (w) w.seen = now;
  else watched.set(ped, { seen: now, health: first(native("GET_CHAR_HEALTH", ped)) });
  return true;
}

function probe(x, y, z, rad, me, now, kind) {
  const f = FLAG_SETS[flagIdx];
  flagIdx = (flagIdx + 1) % FLAG_SETS.length;
  if (addCandidate(first(native("GET_CLOSEST_CHAR", x, y, z, rad, f[0], f[1])), me, now)) { foundBy[kind]++; return; }
  // Second way to look: the first person inside a small box at that spot
  if (addCandidate(first(native("GET_RANDOM_CHAR_IN_AREA_OFFSET_NO_SAVE", x - rad, y - rad, z - 2.0, rad * 2, rad * 2, 4.0)), me, now)) foundBy[kind]++;
}

function buildRings(m) {
  const pts = [];
  const rings = [[3, 2.5], [6, 3], [10, 4], [15, 5], [21, 6], [28, 7], [36, 8]];
  for (const [dist, rad] of rings) {
    const n = Math.max(6, Math.round(dist * 0.9));
    for (let i = 0; i < n; i++) {
      const a = (i / n) * Math.PI * 2;
      pts.push([m.x + Math.cos(a) * dist, m.y + Math.sin(a) * dist, m.z, rad]);
    }
  }
  return pts;
}

function scanAimLine(me) {
  const now = Date.now();
  findPool(me);
  if (pool) {
    if (poolFrame++ % 3 !== 0) return;   // the list only needs reading every few frames
    try {
      for (const h of poolPeds(me)) {
        const w = watched.get(h);
        if (w) w.seen = now;
        else if (exists(h)) watched.set(h, { seen: now, health: first(native("GET_CHAR_HEALTH", h)) });
      }
      foundBy.list = watched.size;
      return;
    } catch (e) {
      log("MaxPayneKillCam: reading the list of people failed (" + e + "), using the slower search instead");
      pool = null;
    }
  }
  const m = pos(me);
  if (!m) return;

  // 1) Along the camera's aim
  const cam = first(native("GET_GAME_CAM"));
  const p = cam ? vec(native("GET_CAM_POS", cam)) : null;
  const r = cam ? vec(native("GET_CAM_ROT", cam)) : null;
  if (p && r) {
    const pitch = r.x * Math.PI / 180, yaw = r.z * Math.PI / 180;
    const dx = -Math.sin(yaw) * Math.cos(pitch), dy = Math.cos(yaw) * Math.cos(pitch), dz = Math.sin(pitch);
    for (let d = 2; d <= CFG.maxRange; d += 2.5) probe(p.x + dx * d, p.y + dy * d, p.z + dz * d, 1.8 + d * 0.03, me, now, "aim");
  }

  // 2) Along the way Niko is facing (he turns towards whatever he shoots)
  const heading = first(native("GET_CHAR_HEADING", me));
  if (typeof heading === "number") {
    const h = heading * Math.PI / 180;
    const fx = -Math.sin(h), fy = Math.cos(h);
    for (let d = 2; d <= CFG.maxRange; d += 2.5) probe(m.x + fx * d, m.y + fy * d, m.z, 2.0 + d * 0.05, me, now, "facing");
  }

  // 3) Rings around Niko, a few spots per frame
  if (ringIdx >= ringPoints.length) { ringPoints = buildRings(m); ringIdx = 0; }
  for (let n = 0; n < 12 && ringIdx < ringPoints.length; n++, ringIdx++) {
    const [x, y, z, rad] = ringPoints[ringIdx];
    probe(x, y, z, rad, me, now, "rings");
  }
}

let lastShotTime = 0;
let hitFrame = 0;
function checkHits(playerId, me) {
  const now = Date.now();
  hitFrame++;
  if (native("IS_CHAR_SHOOTING", me)) lastShotTime = now;
  for (const [ped, w] of watched) {
    if (now - w.seen > 15000 || !exists(ped)) { watched.delete(ped); continue; }
    const h = first(native("GET_CHAR_HEALTH", ped));
    const dropped = typeof h === "number" && typeof w.health === "number" && h < w.health;
    if (CFG.testMode && dropped && now - lastShotTime < 1500) {
      log("MaxPayneKillCam: person " + ped + " health " + w.health + " -> " + h +
          ", damaged by you (false/true) = " + !!native("HAS_CHAR_BEEN_DAMAGED_BY_CHAR", ped, me, false) + "/" + !!native("HAS_CHAR_BEEN_DAMAGED_BY_CHAR", ped, me, true) +
          ", dead = " + !!native("IS_CHAR_DEAD", ped) + ", ms since you fired = " + (now - lastShotTime) + (handled.has(ped) ? ", already handled" : ""));
    }
    w.health = h;
    if (handled.has(ped)) continue;

    // Hit = the game says you damaged them, or their health dropped just after you fired
    const checkFlag = dropped || ((ped >>> 8) + hitFrame) % 4 === 0;
    const byMe = checkFlag && (native("HAS_CHAR_BEEN_DAMAGED_BY_CHAR", ped, me, false) || native("HAS_CHAR_BEEN_DAMAGED_BY_CHAR", ped, me, true));
    const shotJustNow = dropped && now - lastShotTime < 1500;
    if (!byMe && !shotJustNow) continue;

    handled.add(ped);
    watched.delete(ped);
    const roll = Math.random() < CFG.chance;
    debug("hit detected (" + (byMe ? "damage flag" : "health drop") + ")" + (roll ? " - starting cam" : " - no cam this time"));
    if (roll) { startCam(playerId, me, ped); return; }
  }
  if (handled.size > 500) handled.clear();
}

// --- the kill cam --------------------------------------------------------------
let kc = null;

function startCam(playerId, me, victim) {
  const v = pos(victim), m = pos(me);
  if (!v || !m) return;
  // Start off to one side of the line between you and them
  const base = Math.atan2(m.y - v.y, m.x - v.x);
  const angle = base + (Math.random() < 0.5 ? -1 : 1) * 1.1;

  const cam = first(native("CREATE_CAM", 14));
  if (!cam) { debug("couldn't create camera"); return; }
  native("SET_CAM_FOV", cam, CFG.fov);
  native("SET_CAM_POS", cam, v.x + Math.cos(angle) * CFG.camDistance, v.y + Math.sin(angle) * CFG.camDistance, v.z + CFG.camHeight);
  native("POINT_CAM_AT_PED", cam, victim);
  native("SET_CAM_ACTIVE", cam, true);
  native("SET_CAM_PROPAGATE", cam, true);
  native("ACTIVATE_SCRIPTED_CAMS", true, true);

  native("SET_PLAYER_CONTROL", playerId, false);
  native("SET_CHAR_INVINCIBLE", me, true);
  native("SET_TIME_SCALE", CFG.normalSpeed);

  const t = Date.now();
  kc = { cam, victim, me, playerId, angle, height: CFG.camHeight, speed: CFG.normalSpeed,
         start: t, last: t, lastShot: 0, weapon: first(native("GET_CURRENT_CHAR_WEAPON", me)),
         alive: false, shotsLeft: 0, origHealth: 0 };

  // Keep a living target on their feet for a few shots so they stagger instead of dropping at once
  if (CFG.staggerShots > 0 && !native("IS_CHAR_DEAD", victim)) {
    kc.origHealth = first(native("GET_CHAR_HEALTH", victim));
    kc.alive = true;
    kc.shotsLeft = CFG.staggerShots;
    native("SET_CHAR_HEALTH", victim, 5000);
  }
}

function endCam() {
  if (!kc) return;
  const k = kc;
  kc = null;
  stopGun(k);
  // Left before the final shot: put their health back to what it was
  try { if (k.alive && exists(k.victim) && !native("IS_CHAR_DEAD", k.victim)) native("SET_CHAR_HEALTH", k.victim, Math.max(110, k.origHealth || 150)); } catch (e) {}
  try { native("SET_TIME_SCALE", 1.0); } catch (e) {}
  try { native("ACTIVATE_SCRIPTED_CAMS", false, false); } catch (e) {}
  try { native("DESTROY_CAM", k.cam); } catch (e) {}
  try { native("CAM_RESTORE"); } catch (e) {}
  try { native("SET_PLAYER_CONTROL", k.playerId, true); } catch (e) {}
  try { if (exists(k.me)) native("SET_CHAR_INVINCIBLE", k.me, false); } catch (e) {}
}

function aimPoint(k) {
  const to = bone(k.victim, BONES[Math.floor(Math.random() * BONES.length)]) || pos(k.victim);
  if (!to) return null;
  to.x += (Math.random() - 0.5) * 0.12; to.y += (Math.random() - 0.5) * 0.12; to.z += (Math.random() - 0.5) * 0.12;
  return to;
}

function fireAtBody(k) {
  const ammo = first(native("GET_AMMO_IN_CHAR_WEAPON", k.me, k.weapon));
  if (CFG.usesAmmo && !(ammo > 0)) return false;
  // On the last stagger shot, aim at the chest or head and make it count
  let killShot = false;
  if (k.alive) {
    k.shotsLeft--;
    if (k.shotsLeft <= 0) {
      killShot = true;
      k.alive = false;
      native("SET_CHAR_HEALTH", k.victim, 120);
    } else if (first(native("GET_CHAR_HEALTH", k.victim)) < 1000) {
      native("SET_CHAR_HEALTH", k.victim, 5000); // top up so real gunfire can't drop them early
    }
  }
  const to = killShot ? (bone(k.victim, Math.random() < 0.5 ? 1205 : 1203) || aimPoint(k)) : aimPoint(k);
  if (!to) return false;

  // Niko fires his own gun at that spot: real gunshot sound, muzzle flash and ammo use
  if (CFG.realGunfire) {
    native("TASK_SHOOT_AT_COORD", k.me, to.x, to.y, to.z, 400, CFG.shootMode);
    k.gunTask = true;
  } else if (CFG.usesAmmo) {
    native("SET_CHAR_AMMO", k.me, k.weapon, ammo - 1);
  }

  // A hidden bullet from just in front of the body, so the hit always lands
  if (CFG.extraHitBullet || !CFG.realGunfire || killShot) {
    const from = bone(k.me, 1232) || pos(k.me); // right hand
    if (from) {
      let dx = to.x - from.x, dy = to.y - from.y, dz = to.z - from.z;
      const len = Math.sqrt(dx * dx + dy * dy + dz * dz) || 1;
      dx /= len; dy /= len; dz /= len;
      native("FIRE_SINGLE_BULLET", to.x - dx * 1.2, to.y - dy * 1.2, to.z - dz * 1.2, to.x + dx * 0.3, to.y + dy * 0.3, to.z + dz * 0.3, killShot ? CFG.killShotDamage : CFG.bulletDamage);
    }
  }
  return true;
}

function stopGun(k) {
  if (k && k.gunTask) {
    k.gunTask = false;
    try { native("CLEAR_CHAR_TASKS", k.me); } catch (e) {}
  }
}

function updateCam() {
  const k = kc;
  const now = Date.now();
  let dt = (now - k.last) / 1000;
  if (dt > 0.1) dt = 0.1;
  k.last = now;

  if (!exists(k.victim) || !exists(k.me)) { endCam(); return; }
  if (native("IS_PAUSE_MENU_ACTIVE")) return;

  const pad = readPad();
  if (!pad.ok) {
    const g = gameSticks();
    if (g) { pad.lx = g.lx; pad.ly = g.ly; pad.rx = g.rx; pad.ry = g.ry; pad.sticksOnly = true; }
  }
  const sticks = pad.ok || pad.sticksOnly;

  // Exit
  if (now - k.start > 300 && ((pad.ok && (pad.buttons & XI_B)) || Pad.IsKeyDown(KEY_BACKSPACE))) { endCam(); return; }

  // Speed: hold right stick up = faster, down = slower, let go = normal slow motion
  const ry = sticks ? deadzone(pad.ry) : 0;
  let target = CFG.normalSpeed;
  if (ry > 0) target = CFG.normalSpeed + (CFG.fastestSpeed - CFG.normalSpeed) * Math.min(1, ry);
  else if (ry < 0) target = CFG.normalSpeed - (CFG.normalSpeed - CFG.slowestSpeed) * Math.min(1, -ry);
  k.speed += (target - k.speed) * Math.min(1, dt * CFG.speedEase);
  native("SET_TIME_SCALE", k.speed);

  // Camera: left stick swings round / raises and lowers
  if (sticks) {
    k.angle -= deadzone(pad.lx) * CFG.rotateSpeed * dt;
    k.height = Math.max(CFG.minHeight, Math.min(CFG.maxHeight, k.height + deadzone(pad.ly) * 1.5 * dt));
  }
  const v = pos(k.victim);
  if (v) {
    native("SET_CAM_POS", k.cam, v.x + Math.cos(k.angle) * CFG.camDistance, v.y + Math.sin(k.angle) * CFG.camDistance, v.z + k.height);
  }

  // Shooting
  const firing = (pad.ok && pad.rt > 40) || Pad.IsKeyPressed(KEY_LMB);
  const gap = CFG.fireGapMs / Math.max(k.speed, 0.1);
  if (firing && now - k.lastShot >= gap && fireAtBody(k)) k.lastShot = now;
  if (!firing && k.gunTask && now - k.lastShot > 250) stopGun(k);
}

// --- main loop -------------------------------------------------------------------
log("MaxPayneKillCam loaded" + (xGet ? " (controller via XInput)" : " (no XInput, keyboard/mouse only)"));
let frame = 0;
let lastStatus = 0;
let announced = false;

while (true) {
  wait(0);
  try {
    if (kc) { updateCam(); continue; }

    const playerId = native("GET_PLAYER_ID");
    if (!native("IS_PLAYER_PLAYING", playerId)) continue;
    const me = first(native("GET_PLAYER_CHAR", playerId));
    if (!me || native("IS_CHAR_IN_ANY_CAR", me)) continue;
    if (native("IS_PAUSE_MENU_ACTIVE") || native("IS_SCREEN_FADED_OUT")) continue;

    const weapon = first(native("GET_CURRENT_CHAR_WEAPON", me));
    if (weapon === undefined || MELEE_OR_THROWN.indexOf(weapon) >= 0) { watched.clear(); continue; }

    if (!announced) { announced = true; if (CFG.testMode) screen("Kill cam loaded (test mode)"); }

    frame++;
    scanAimLine(me);
    checkHits(playerId, me);

    if (CFG.testMode && Date.now() - lastStatus > 3000 && native("IS_CHAR_SHOOTING", me)) {
      lastStatus = Date.now();
      log("MaxPayneKillCam: shooting, people being watched = " + watched.size + ", weapon = " + weapon + ", pad = " + (readPad().ok ? "ok" : "not found") + ", " + (pool ? "using the game's list of people" : "found by aim/facing/rings = " + foundBy.aim + "/" + foundBy.facing + "/" + foundBy.rings));
      const m = pos(me);
      let list = [];
      for (const [ped, w] of watched) {
        const q = pos(ped);
        const dist = q && m ? Math.sqrt((q.x - m.x) ** 2 + (q.y - m.y) ** 2 + (q.z - m.z) ** 2).toFixed(1) : "?";
        list.push(ped + "@" + dist + "m hp" + w.health);
        if (list.length >= 8) break;
      }
      if (!pool) log("MaxPayneKillCam: watching " + list.join(", "));
    }
  } catch (e) {
    log("MaxPayneKillCam error: " + e);
    endCam();
    wait(500);
  }
}
