import { world, system } from "@minecraft/server";
import { ABILITIES } from "./powers.js";

const cmd = (p, c) => { try { p.runCommand(c); } catch {} };
const bolt = (d, l) => { try { d.spawnEntity("minecraft:lightning_bolt", l); } catch {} };
const pt = (d, id, l) => { try { d.spawnParticle(id, l); } catch {} };
const add = (a, b, k = 1) => ({ x: a.x + b.x * k, y: a.y + b.y * k, z: a.z + b.z * k });
const others = (p, l, r) => p.dimension.getEntities({ location: l, maxDistance: r, excludeNames: [p.name], excludeTypes: ["minecraft:item", "minecraft:xp_orb", "minecraft:lightning_bolt"] });
const hurt = (e, n, p) => { try { e.applyDamage(n, { cause: "magic", damagingEntity: p }); } catch {} };
const fade = (p, r, g, b, i, h, o) => { try { p.camera.fade({ fadeColor: { red: r, green: g, blue: b }, fadeTime: { fadeInTime: i, holdTime: h, fadeOutTime: o } }); } catch {} };

// ───────── FEAR: grows with every kill, unlocks ultimates ─────────
world.afterEvents.entityDie.subscribe(({ deadEntity, damageSource }) => {
  const p = damageSource.damagingEntity;
  if (p?.typeId !== "minecraft:player" || !p.hasTag("herobrine")) return;
  const before = p.getDynamicProperty("hb_fear") ?? 0;
  const gain = deadEntity.typeId === "minecraft:player" ? 25 : deadEntity.typeId.includes("wither") || deadEntity.typeId.includes("dragon") ? 100 : 1;
  const now = before + gain;
  p.setDynamicProperty("hb_fear", now);
  p.onScreenDisplay.setActionBar(`§4+${gain} Fear §8(${now})`);
  for (const a of ABILITIES) if (a.fear && before < a.fear && now >= a.fear) {
    p.onScreenDisplay.setTitle("§4§lULTIMATE UNLOCKED", { subtitle: `§f${a.name}`, fadeInDuration: 5, stayDuration: 50, fadeOutDuration: 10 });
    cmd(p, "playsound mob.enderdragon.death @s ~ ~ ~ 0.6 1.5");
    fade(p, 0.6, 0, 0, 0.1, 0.2, 0.6);
  }
});

// ───────── ULTIMATES ─────────
ABILITIES.push(
  { id: "beam", name: "Eye Beam", fear: 10, cd: 8, icon: "textures/items/blaze_rod", desc: "Fire a beam of white light from your eyes.",
    run(p) {
      const d = p.dimension, start = p.getHeadLocation(), v = p.getViewDirection(), hit = new Set();
      cmd(p, "playsound beacon.power @a ~ ~ ~ 1 2");
      for (let i = 1; i <= 40; i++) system.runTimeout(() => {
        const l = add(start, v, i);
        pt(d, "minecraft:endrod", l); pt(d, "minecraft:critical_hit_emitter", l);
        for (const e of others(p, l, 1.8)) if (!hit.has(e.id)) { hit.add(e.id); hurt(e, 14, p); try { e.setOnFire(5); } catch {} }
        if (i === 40) d.createExplosion(l, 2, { breaksBlocks: false, source: p });
      }, Math.floor(i / 4));
    } },
  { id: "blackhole", name: "Black Hole", fear: 30, cd: 35, icon: "textures/items/ender_eye", desc: "Tear open a void that swallows everything.",
    run(p) {
      const d = p.dimension, c = add(p.getHeadLocation(), p.getViewDirection(), 10);
      cmd(p, "playsound mob.warden.sonic_charge @a ~ ~ ~ 1 0.5");
      let t = 0;
      const id = system.runInterval(() => {
        t++;
        for (let i = 0; i < 12; i++) { const a = t * 0.3 + i * 0.52, r = 4 - (t % 20) / 5; pt(d, "minecraft:portal_reverse_particle", { x: c.x + Math.cos(a) * r, y: c.y + Math.sin(i) * 0.5, z: c.z + Math.sin(a) * r }); }
        pt(d, "minecraft:sculk_soul_particle", c);
        for (const e of others(p, c, 16)) {
          const dx = c.x - e.location.x, dz = c.z - e.location.z, dist = Math.hypot(dx, dz) || 1;
          try { e.applyKnockback(dx / dist, dz / dist, 0.6, c.y > e.location.y ? 0.25 : 0); } catch {}
          if (dist < 2) hurt(e, 2, p);
        }
        if (t >= 80) {
          system.clearRun(id);
          d.createExplosion(c, 6, { breaksBlocks: false, source: p });
          bolt(d, c); fade(p, 0, 0, 0, 0.05, 0.1, 0.5);
          cmd(p, "camerashake add @s 1 0.8 positional");
        }
      }, 1);
    } },
  { id: "apocalypse", name: "APOCALYPSE", fear: 75, cd: 120, icon: "textures/items/magma_cream", desc: "End the world. Meteors. Fire. Silence.",
    run(p) {
      const d = p.dimension, o = { ...p.location };
      p.addEffect("resistance", 400, { amplifier: 4, showParticles: false });
      p.addEffect("fire_resistance", 600, { showParticles: false });
      cmd(p, "time set midnight"); cmd(p, "weather thunder");
      for (const q of world.getPlayers()) q.onScreenDisplay.setTitle("§4§lTHE SKY IS FALLING", { subtitle: `§7${p.name} has chosen violence`, fadeInDuration: 5, stayDuration: 50, fadeOutDuration: 10 });
      cmd(p, "playsound mob.wither.spawn @a ~ ~ ~ 1 0.5");
      try {
        p.camera.setCamera("minecraft:free", { location: add(o, { x: 0, y: 30, z: 18 }), facingLocation: o });
        p.camera.setCamera("minecraft:free", { location: add(o, { x: 18, y: 12, z: -18 }), facingLocation: o, easeOptions: { easeTime: 9, easeType: "InOutSine" } });
      } catch {}
      for (let m = 0; m < 30; m++) system.runTimeout(() => {
        const target = { x: o.x + (Math.random() - .5) * 40, y: o.y, z: o.z + (Math.random() - .5) * 40 };
        for (let h = 30; h >= 0; h -= 2) system.runTimeout(() => {
          const l = { x: target.x + h * 0.4, y: target.y + h, z: target.z };
          pt(d, "minecraft:mobflame_single", l); pt(d, "minecraft:large_explosion", l);
          if (h === 0) { d.createExplosion(target, 3.5, { breaksBlocks: false, causesFire: true, source: p }); cmd(p, "camerashake add @s 0.4 0.3 positional"); }
        }, (30 - h) / 2);
      }, m * 6 + Math.floor(Math.random() * 4));
      system.runTimeout(() => { fade(p, 1, 0.3, 0, 0.3, 0.5, 1); try { p.camera.clear(); } catch {} }, 200);
    } },
);

// ───────── PASSIVES ─────────
// Retribution: whoever hits Herobrine gets struck by lightning
world.afterEvents.entityHurt.subscribe(({ hurtEntity: p, damageSource }) => {
  const a = damageSource.damagingEntity;
  if (p.typeId !== "minecraft:player" || !p.hasTag("herobrine") || !a || a.id === p.id) return;
  if (Math.random() < 0.35) { bolt(p.dimension, a.location); p.onScreenDisplay.setActionBar("§4⚡ Retribution"); }
});

// Sprinting leaves a trail of soul fire; standing in darkness makes nearby mobs panic
system.runInterval(() => {
  for (const p of world.getPlayers({ tags: ["herobrine"] })) {
    if (p.hasTag("hb_cutscene")) continue;
    if (p.isSprinting) { pt(p.dimension, "minecraft:blue_flame_particle", p.location); pt(p.dimension, "minecraft:soul_particle", p.location); }
  }
}, 2);

// ───────── HAUNTING: normal players feel Herobrine's presence ─────────
const whispers = ["§8You feel watched...", "§8Something is standing behind you.", "§8...", "§8He sees you.", "§8White eyes in the fog.", "§7<Herobrine> §fhello"];
system.runInterval(() => {
  const hb = world.getPlayers({ tags: ["herobrine"] });
  if (!hb.length) return;
  for (const q of world.getPlayers({ excludeTags: ["herobrine"] })) {
    if (Math.random() > 0.25) continue;
    const r = Math.random();
    if (r < 0.4) q.sendMessage(whispers[Math.floor(Math.random() * whispers.length)]);
    else if (r < 0.7) cmd(q, "playsound ambient.cave @s");
    else if (r < 0.9) { fade(q, 0, 0, 0, 0.1, 0.4, 0.3); q.addEffect("darkness", 60); }
    else { const v = q.getViewDirection(); bolt(q.dimension, { x: q.location.x - v.x * 6, y: q.location.y, z: q.location.z - v.z * 6 }); q.sendMessage("§8Don't turn around."); }
  }
}, 20 * 90);
