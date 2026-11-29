import { world, system, ItemStack } from "@minecraft/server";
import "./powers.js";
import "./chaos.js";

// Ritual: Gold Block -> Mossy Cobblestone -> Netherrack (stacked), then light the netherrack.
function isRitual(dim, pos) {
  const get = (dy) => dim.getBlock({ x: pos.x, y: pos.y + dy, z: pos.z })?.typeId;
  return get(0) === "minecraft:netherrack" &&
         get(-1) === "minecraft:mossy_cobblestone" &&
         get(-2) === "minecraft:gold_block";
}

const Ease = { lin: "Linear", inOut: "InOutSine", inCubic: "InCubic", outExpo: "OutExpo", inOutBack: "InOutBack" };

function cmd(player, c) { try { player.runCommand(c); } catch {} }
function title(p, t, s = "", stay = 40) {
  p.onScreenDisplay.setTitle(t, { subtitle: s, fadeInDuration: 5, stayDuration: stay, fadeOutDuration: 10 });
}
function shot(p, loc, face, ease = 0, type = Ease.inOut) {
  const o = { location: loc, facingLocation: face };
  if (ease > 0) o.easeOptions = { easeTime: ease, easeType: type };
  try { p.camera.setCamera("minecraft:free", o); } catch {}
}
function fade(p, color, inT, hold, outT) {
  try { p.camera.fade({ fadeColor: color, fadeTime: { fadeInTime: inT, holdTime: hold, fadeOutTime: outT } }); } catch {}
}
const BLACK = { red: 0, green: 0, blue: 0 }, WHITE = { red: 1, green: 1, blue: 1 }, RED = { red: 0.6, green: 0, blue: 0 };

// Run a timeline of [secondsFromStart, fn]
function timeline(steps) { for (const [t, fn] of steps) system.runTimeout(fn, Math.round(t * 20)); }

function cutscene(player, altar) {
  const dim = player.dimension;
  const c = { x: altar.x + 0.5, y: altar.y + 1, z: altar.z + 0.5 };      // fire
  const P = () => player.location;
  const head = () => player.getHeadLocation();
  const at = (dx, dy, dz) => ({ x: c.x + dx, y: c.y + dy, z: c.z + dz });
  const pAt = (dx, dy, dz) => { const l = P(); return { x: l.x + dx, y: l.y + dy, z: l.z + dz }; };
  const bolt = (l) => { try { dim.spawnEntity("minecraft:lightning_bolt", l); } catch {} };
  const parts = (id, l, n = 1) => { for (let i = 0; i < n; i++) try { dim.spawnParticle(id, { x: l.x + (Math.random() - .5) * 2, y: l.y + Math.random() * 2, z: l.z + (Math.random() - .5) * 2 }); } catch {} };

  cmd(player, "inputpermission set @s movement disabled");
  cmd(player, "inputpermission set @s camera disabled");
  player.addTag("hb_cutscene");

  // Orbit helper: smooth circle around a point
  const orbit = (start, secs, center, r, y, from, to) => {
    const n = 8;
    const steps = [];
    for (let i = 0; i <= n; i++) {
      const a = from + (to - from) * (i / n);
      steps.push([start + secs * (i / n), () => shot(player, { x: center().x + Math.cos(a) * r, y: center().y + y, z: center().z + Math.sin(a) * r }, center(), secs / n, Ease.lin)]);
    }
    return steps;
  };

  timeline([
    // ACT 1 — the ritual
    [0, () => { fade(player, BLACK, 0.3, 0.4, 1); cmd(player, "time set midnight"); cmd(player, "weather thunder"); }],
    [0.6, () => { shot(player, at(0, 0.3, 6), c); title(player, "§7The fire crackles...", "", 50); cmd(player, "playsound ambient.cave @s"); }],
    [0.7, () => shot(player, at(0, 0.2, 2.2), c, 4, Ease.inOut)],
    ...orbit(4.8, 4, () => c, 3, 1.5, Math.PI / 2, Math.PI * 2.5),
    [5, () => title(player, "§8...", "§8Nothing happens.", 50)],
    [7, () => { for (let i = 0; i < 6; i++) parts("minecraft:basic_flame_particle", c, 1); }],

    // ACT 2 — confusion, the camera turns to YOU
    [9, () => { shot(player, at(0, 6, 0.01), c, 2.5, Ease.outExpo); title(player, "§7Why won't he come?", "", 40); }],
    [11.5, () => shot(player, pAt(0, 1.6, 4), head(), 0)],
    [11.6, () => shot(player, pAt(0, 1.7, 1.4), head(), 3, Ease.inCubic)],
    [12, () => cmd(player, "playsound mob.wither.ambient @s ~ ~ ~ 0.5 0.5")],
    [13.5, () => title(player, "§fHerobrine cannot be summoned...", "§7...because he is already here.", 60)],
    [14.6, () => { cmd(player, "camerashake add @s 0.3 2 rotational"); cmd(player, "playsound random.screenshake @s"); }],

    // ACT 3 — the storm awakens
    [16.5, () => { fade(player, WHITE, 0.05, 0.1, 0.6); bolt(pAt(5, 0, 5)); }],
    [16.7, () => shot(player, pAt(-6, 3, -6), head(), 0)],
    [16.8, () => shot(player, pAt(6, 3, -6), head(), 1.6, Ease.inOut)],
    [17.5, () => { fade(player, WHITE, 0.05, 0.05, 0.4); bolt(pAt(-5, 0, 3)); }],
    [18.4, () => { fade(player, WHITE, 0.05, 0.05, 0.4); bolt(pAt(3, 0, -6)); cmd(player, "camerashake add @s 0.8 1.5 positional"); }],
    ...orbit(18.5, 3.5, P, 3.5, 1, 0, Math.PI * 4),          // crazy double spin
    [19, () => { for (let i = 0; i < 4; i++) system.runTimeout(() => parts("minecraft:soul_particle", P(), 20), i * 5); }],

    // ACT 4 — ascension: you lift into the sky
    [22, () => { player.addEffect("levitation", 50, { amplifier: 1, showParticles: false }); cmd(player, "playsound mob.enderdragon.growl @s ~ ~ ~ 1 0.6"); }],
    [22, () => shot(player, pAt(0, -1, 7), head(), 0)],
    [22.1, () => shot(player, pAt(0, -2, 10), head(), 2.4, Ease.inOut)],
    [24.5, () => { fade(player, RED, 0.2, 0.3, 0.5); cmd(player, "camerashake add @s 1 1 positional"); }],
    [24.8, () => { for (let i = 0; i < 5; i++) bolt(pAt(Math.cos(i * 1.256) * 4, -4, Math.sin(i * 1.256) * 4)); }],

    // ACT 5 — the eyes
    [25.5, () => { const h = head(), v = player.getViewDirection(); shot(player, { x: h.x + v.x * 0.9, y: h.y, z: h.z + v.z * 0.9 }, h, 0); }],
    [25.6, () => { const h = head(), v = player.getViewDirection(); shot(player, { x: h.x + v.x * 0.45, y: h.y, z: h.z + v.z * 0.45 }, h, 2, Ease.inCubic); cmd(player, "playsound beacon.activate @s ~ ~ ~ 1 0.5"); }],
    [26, () => { for (let i = 0; i < 10; i++) system.runTimeout(() => parts("minecraft:endrod", head(), 4), i * 2); }],
    [27.4, () => fade(player, WHITE, 0.1, 1, 1.5)],

    // FINALE
    [28, () => {
      player.addTag("herobrine");
      player.nameTag = "§fHerobrine";
      title(player, "§4§lYOU ARE HEROBRINE", "§fYour eyes begin to glow.", 80);
      cmd(player, "playsound mob.wither.spawn @s");
      bolt(P());
      const soul = new ItemStack("minecraft:nether_star", 1);
      soul.nameTag = "§4§lHerobrine's Soul";
      soul.setLore(["§7Use to open your powers."]);
      player.getComponent("inventory").container.addItem(soul);
    }],
    [28.2, () => shot(player, pAt(0, 25, 0.01), P(), 0)],
    [28.3, () => shot(player, pAt(0, 2.5, 6), head(), 3, Ease.inOutBack)],
    [32, () => {
      try { player.camera.clear(); } catch {}
      cmd(player, "inputpermission set @s movement enabled");
      cmd(player, "inputpermission set @s camera enabled");
      player.removeTag("hb_cutscene");
      world.sendMessage("§e" + player.name + " has realized they are §4Herobrine§e.");
      title(player, "§4Powers unlocked", "§7Use §4Herobrine's Soul§7 to open the menu", 60);
    }],
  ]);
}

function revelation(player, pos) {
  if (player.hasTag("hb_cutscene")) return;
  if (player.hasTag("herobrine")) {
    title(player, "§4You can't summon yourself.", "§7Again.", 40);
    return;
  }
  cutscene(player, pos);
}

world.afterEvents.itemUseOn.subscribe((ev) => {
  if (ev.itemStack?.typeId !== "minecraft:flint_and_steel") return;
  const { block, source } = ev;
  const pos = block.location;
  system.runTimeout(() => {
    if (isRitual(block.dimension, pos)) revelation(source, pos);
  }, 2);
});

// Herobrine powers: night vision, speed, strength, fire resistance (refreshed constantly)
system.runInterval(() => {
  for (const p of world.getPlayers({ tags: ["herobrine"] })) {
    if (p.hasTag("hb_cutscene")) continue;
    for (const fx of ["night_vision", "speed", "strength", "fire_resistance"])
      p.addEffect(fx, 400, { amplifier: fx === "speed" ? 1 : 0, showParticles: false });
    p.dimension.spawnParticle("minecraft:endrod", { ...p.getHeadLocation(), y: p.getHeadLocation().y + 0.1 });
  }
}, 20);

// Backup detection: scan near players for a lit ritual (works even if the flint-and-steel event doesn't fire)
const used = new Set();
system.runInterval(() => {
  for (const p of world.getPlayers()) {
    if (p.hasTag("hb_cutscene")) continue;
    const l = p.location, d = p.dimension;
    for (let x = -6; x <= 6; x++) for (let z = -6; z <= 6; z++) for (let y = -3; y <= 4; y++) {
      const pos = { x: Math.floor(l.x) + x, y: Math.floor(l.y) + y, z: Math.floor(l.z) + z };
      let b; try { b = d.getBlock(pos); } catch { continue; }
      if (b?.typeId !== "minecraft:fire" && b?.typeId !== "minecraft:soul_fire") continue;
      const base = { x: pos.x, y: pos.y - 1, z: pos.z }, key = `${base.x},${base.y},${base.z}`;
      if (!isRitual(d, base)) continue;
      if (used.has(key + p.id)) continue;
      used.add(key + p.id); system.runTimeout(() => used.delete(key + p.id), 200);
      revelation(p, base);
    }
  }
}, 10);

world.afterEvents.playerSpawn.subscribe(({ player, initialSpawn }) => {
  if (initialSpawn) player.sendMessage("§4[You Are Herobrine] §7loaded. Build Gold → Mossy Cobble → Netherrack and light it.");
});
