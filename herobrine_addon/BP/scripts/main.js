import { world, system } from "@minecraft/server";

// Ritual: Gold Block -> Mossy Cobblestone -> Netherrack (stacked), then light the netherrack.
function isRitual(dim, pos) {
  const get = (dy) => dim.getBlock({ x: pos.x, y: pos.y + dy, z: pos.z })?.typeId;
  return get(0) === "minecraft:netherrack" &&
         get(-1) === "minecraft:mossy_cobblestone" &&
         get(-2) === "minecraft:gold_block";
}

const lines = [
  ["§7The fire crackles...", ""],
  ["§7...", "§8Nothing happens."],
  ["§7Why won't he come?", ""],
  ["§fHerobrine cannot be summoned...", "§7...because he is already here."],
  ["§4§lYOU ARE HEROBRINE", "§fYour eyes begin to glow."],
];

function revelation(player, pos) {
  if (player.hasTag("herobrine")) {
    player.onScreenDisplay.setTitle("§4You can't summon yourself.", { subtitle: "§7Again.", fadeInDuration: 10, stayDuration: 40, fadeOutDuration: 10 });
    return;
  }
  const dim = player.dimension;
  lines.forEach(([t, s], i) => {
    system.runTimeout(() => {
      player.onScreenDisplay.setTitle(t, { subtitle: s, fadeInDuration: 10, stayDuration: 50, fadeOutDuration: 10 });
      if (i === lines.length - 1) {
        dim.spawnEntity("minecraft:lightning_bolt", { x: pos.x + 0.5, y: pos.y + 1, z: pos.z + 0.5 });
        player.addTag("herobrine");
        player.nameTag = "§fHerobrine";
        world.sendMessage("§e" + player.name + " has realized they are §4Herobrine§e.");
        dim.runCommand("weather thunder");
        dim.runCommand("time set midnight");
      }
    }, i * 60);
  });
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
    for (const fx of ["night_vision", "speed", "strength", "fire_resistance"])
      p.addEffect(fx, 400, { amplifier: fx === "speed" ? 1 : 0, showParticles: false });
    p.dimension.spawnParticle("minecraft:endrod", { ...p.getHeadLocation(), y: p.getHeadLocation().y + 0.1 });
  }
}, 20);
