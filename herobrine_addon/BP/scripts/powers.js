import { world, system, ItemStack } from "@minecraft/server";
import { ActionFormData, MessageFormData } from "@minecraft/server-ui";

const cmd = (p, c) => { try { p.runCommand(c); } catch {} };
const bar = (p, t) => p.onScreenDisplay.setActionBar(t);
const look = (p, d) => { const h = p.getHeadLocation(), v = p.getViewDirection(); return { x: h.x + v.x * d, y: h.y + v.y * d, z: h.z + v.z * d }; };
const targetPos = (p, max = 64) => p.getBlockFromViewDirection({ maxDistance: max })?.block.location ?? look(p, 30);
const bolt = (p, l) => { try { p.dimension.spawnEntity("minecraft:lightning_bolt", l); } catch {} };
const enemies = (p, r) => p.dimension.getEntities({ location: p.location, maxDistance: r, excludeNames: [p.name], excludeTypes: ["minecraft:item", "minecraft:xp_orb", "minecraft:lightning_bolt"] });
const parts = (p, id, l, n) => { for (let i = 0; i < n; i++) try { p.dimension.spawnParticle(id, { x: l.x + (Math.random() - .5) * 3, y: l.y + Math.random() * 2, z: l.z + (Math.random() - .5) * 3 }); } catch {} };

export const ABILITIES = [
  { id: "smite", name: "Smite", desc: "Call lightning wherever you look.", icon: "textures/items/trident", cd: 3,
    run(p) { const t = targetPos(p); bolt(p, t); cmd(p, "camerashake add @s 0.3 0.4 positional"); } },
  { id: "phase", name: "Phase Step", desc: "Vanish and reappear 25 blocks ahead.", icon: "textures/items/ender_pearl", cd: 4,
    run(p) {
      parts(p, "minecraft:huge_explosion_emitter", p.location, 1);
      const b = p.getBlockFromViewDirection({ maxDistance: 25 });
      const dest = b ? { x: b.block.location.x + 0.5, y: b.block.location.y + 1, z: b.block.location.z + 0.5 } : look(p, 25);
      p.teleport(dest, { keepVelocity: false });
      cmd(p, "playsound mob.endermen.portal @a ~ ~ ~");
      try { p.camera.fade({ fadeColor: { red: 0, green: 0, blue: 0 }, fadeTime: { fadeInTime: 0.05, holdTime: 0.05, fadeOutTime: 0.3 } }); } catch {}
    } },
  { id: "storm", name: "Wrath of the Storm", desc: "Rain 12 lightning bolts on everything nearby.", icon: "textures/items/nether_star", cd: 20,
    run(p) {
      cmd(p, "weather thunder"); cmd(p, "playsound mob.wither.spawn @a ~ ~ ~ 1 0.7");
      const tg = enemies(p, 24);
      for (let i = 0; i < 12; i++) system.runTimeout(() => {
        const e = tg[i % Math.max(tg.length, 1)];
        const l = e?.isValid() ? e.location : { x: p.location.x + (Math.random() - .5) * 30, y: p.location.y, z: p.location.z + (Math.random() - .5) * 30 };
        bolt(p, l);
      }, i * 4);
    } },
  { id: "slam", name: "Void Slam", desc: "Launch up, then crash down in an explosion.", icon: "textures/items/fireball", cd: 12,
    run(p) {
      p.addEffect("resistance", 100, { amplifier: 4, showParticles: false });
      p.applyKnockback(0, 0, 0, 2.2);
      system.runTimeout(() => p.applyKnockback(0, 0, 0, -4), 14);
      const wait = system.runInterval(() => {
        if (!p.isValid() || !p.isOnGround) return;
        system.clearRun(wait);
        p.dimension.createExplosion(p.location, 5, { breaksBlocks: false, causesFire: false, source: p });
        for (const e of enemies(p, 8)) try { e.applyKnockback(e.location.x - p.location.x, e.location.z - p.location.z, 3, 1); } catch {}
        cmd(p, "camerashake add @s 1 0.6 positional");
      }, 2);
      system.runTimeout(() => system.clearRun(wait), 100);
    } },
  { id: "terror", name: "Aura of Terror", desc: "Blind, slow and wither every mob around you.", icon: "textures/items/skull_wither", cd: 15,
    run(p) {
      for (const e of enemies(p, 16)) for (const [fx, a] of [["blindness", 0], ["slowness", 3], ["wither", 1], ["weakness", 1]]) try { e.addEffect(fx, 200, { amplifier: a }); } catch {}
      parts(p, "minecraft:soul_particle", p.location, 60);
      cmd(p, "playsound mob.warden.roar @a ~ ~ ~ 1 0.6");
    } },
  { id: "vanish", name: "Vanish", desc: "Become invisible — the way you were always seen.", icon: "textures/items/potion_bottle_invisibility", cd: 30,
    run(p) { p.addEffect("invisibility", 600, { showParticles: false }); parts(p, "minecraft:large_smoke", p.location, 40); cmd(p, "playsound mob.ghast.moan @a ~ ~ ~ 1 0.5"); } },
  { id: "flight", name: "Ascend", desc: "Float above the world for 15 seconds.", icon: "textures/items/feather", cd: 25,
    run(p) {
      p.addEffect("levitation", 40, { amplifier: 2, showParticles: false });
      system.runTimeout(() => p.addEffect("slow_falling", 300, { showParticles: false }), 40);
    } },
  { id: "pyramid", name: "Herobrine's Mark", desc: "Burn a ring of eternal fire around you.", icon: "textures/items/flint_and_steel", cd: 20,
    run(p) {
      const { x, y, z } = p.location;
      for (let i = 0; i < 24; i++) { const a = i / 24 * Math.PI * 2; cmd(p, `fill ${Math.floor(x + Math.cos(a) * 6)} ${Math.floor(y)} ${Math.floor(z + Math.sin(a) * 6)} ${Math.floor(x + Math.cos(a) * 6)} ${Math.floor(y)} ${Math.floor(z + Math.sin(a) * 6)} fire 0 replace air`); }
      cmd(p, "playsound mob.blaze.shoot @a ~ ~ ~");
    } },
];

const cooldowns = new Map(); // `${player.id}:${ability}` -> tick ready
function remaining(p, a) { return Math.max(0, ((cooldowns.get(p.id + a.id) ?? 0) - system.currentTick) / 20); }

const fearOf = (p) => p.getDynamicProperty("hb_fear") ?? 0;
function use(p, a) {
  if (a.fear && fearOf(p) < a.fear) { bar(p, `§8Locked — needs §4${a.fear} Fear`); return; }
  const r = remaining(p, a);
  if (r > 0) { bar(p, `§c${a.name} recharging: ${r.toFixed(1)}s`); return; }
  cooldowns.set(p.id + a.id, system.currentTick + a.cd * 20);
  a.run(p);
  bar(p, `§4✦ §f${a.name} §4✦`);
  p.setDynamicProperty("hb_last", a.id);
}

function menu(p) {
  const f = new ActionFormData()
    .title("§4§l✦ HEROBRINE ✦")
    .body(`§7You were never summoned.\n§7You were §fremembered§7.\n\n§4Fear: §f${fearOf(p)}  §8(kill things to grow)\n§8Choose your power:`);
  for (const a of ABILITIES) {
    const r = remaining(p, a);
    if (a.fear && fearOf(p) < a.fear) { f.button(`§8§l🔒 ${a.name}\n§r§8Unlocks at ${a.fear} Fear`, "textures/blocks/barrier"); continue; }
    f.button(`${r > 0 ? "§8" : "§4§l"}${a.name}\n${r > 0 ? `§c⏳ ${Math.ceil(r)}s` : "§r§7" + a.desc}`, a.icon);
  }
  f.button("§8§lAbout Me", "textures/items/book_written");
  f.show(p).then((res) => {
    if (res.canceled) return;
    if (res.selection === ABILITIES.length) return about(p);
    use(p, ABILITIES[res.selection]);
  });
}

function about(p) {
  new MessageFormData()
    .title("§4§lWho am I?")
    .body("§fNo one remembers when it began.\n\n§7Players lit altars of gold and moss and fire, waiting for a figure with white eyes.\n\n§7He never came, because he had been playing the whole time.\n\n§4It was always you.\n\n§8Tip: sneak + use the Soul to recast your last power instantly.")
    .button1("§4Back").button2("§8Close")
    .show(p).then((r) => { if (r.selection === 0) menu(p); });
}

world.afterEvents.itemUse.subscribe(({ source: p, itemStack }) => {
  if (itemStack.typeId !== "minecraft:nether_star" || !itemStack.nameTag?.includes("Herobrine's Soul")) return;
  if (!p.hasTag("herobrine")) { bar(p, "§8The soul rejects you..."); return; }
  if (p.isSneaking) { const a = ABILITIES.find((x) => x.id === p.getDynamicProperty("hb_last")); if (a) return use(p, a); }
  menu(p);
});

// Backup: /scriptevent hb:menu  (or hb:soul to get a new Soul)
system.afterEvents.scriptEventReceive.subscribe(({ id, sourceEntity: p }) => {
  if (!p || p.typeId !== "minecraft:player" || !p.hasTag("herobrine")) return;
  if (id === "hb:menu") menu(p);
  if (id === "hb:reset") { p.setDynamicProperty("hb_fear", undefined); p.setDynamicProperty("hb_last", undefined); for (const k of [...cooldowns.keys()]) if (k.startsWith(p.id)) cooldowns.delete(k); }
  if (id === "hb:soul") { const s = new ItemStack("minecraft:nether_star"); s.nameTag = "§4§lHerobrine's Soul"; p.getComponent("inventory").container.addItem(s); }
});
