import { world, system, ItemStack } from "@minecraft/server";
import { MessageFormData } from "@minecraft/server-ui";

const NAME = "§c§lReset Herobrine";
const cmd = (p, c) => { try { p.runCommand(c); } catch {} };

function giveButton(p) {
  const inv = p.getComponent("inventory").container;
  for (let i = 0; i < inv.size; i++) if (inv.getItem(i)?.nameTag === NAME) return;
  const it = new ItemStack("minecraft:stone_button", 1);
  it.nameTag = NAME;
  it.setLore(["§7Use to stop being Herobrine.", "§7(Lets you redo the ritual.)"]);
  inv.addItem(it);
}

function reset(p) {
  cmd(p, "scriptevent hb:reset");               // clears Fear + cooldowns in the main addon
  for (const t of ["herobrine", "hb_cutscene"]) p.removeTag(t);
  p.nameTag = "";
  for (const fx of ["night_vision", "speed", "strength", "fire_resistance", "invisibility", "levitation", "slow_falling", "resistance"]) try { p.removeEffect(fx); } catch {}
  try { p.camera.clear(); } catch {}
  cmd(p, "inputpermission set @s movement enabled");
  cmd(p, "inputpermission set @s camera enabled");
  const inv = p.getComponent("inventory").container;
  for (let i = 0; i < inv.size; i++) if (inv.getItem(i)?.nameTag?.includes("Herobrine's Soul")) inv.setItem(i);
  cmd(p, "weather clear"); cmd(p, "time set day");
  try { p.camera.fade({ fadeColor: { red: 1, green: 1, blue: 1 }, fadeTime: { fadeInTime: 0.2, holdTime: 0.3, fadeOutTime: 1 } }); } catch {}
  p.onScreenDisplay.setTitle("§fYou are just you again.", { subtitle: "§7...for now.", fadeInDuration: 10, stayDuration: 50, fadeOutDuration: 10 });
}

function confirm(p) {
  new MessageFormData()
    .title("§c§lRESET")
    .body("§fStop being Herobrine?\n\n§7Removes your powers, Fear, glowing eyes and the Soul.\nYou can do the ritual again afterwards.")
    .button1("§cReset").button2("§8Cancel")
    .show(p).then((r) => { if (r.selection === 0) reset(p); });
}

// Using the button item opens the confirm screen (instead of placing it)
world.beforeEvents.itemUseOn.subscribe((ev) => {
  if (ev.itemStack?.nameTag !== NAME) return;
  ev.cancel = true;
  system.run(() => confirm(ev.source));
});
world.afterEvents.itemUse.subscribe(({ source, itemStack }) => { if (itemStack?.nameTag === NAME) confirm(source); });

world.afterEvents.playerSpawn.subscribe(({ player, initialSpawn }) => {
  if (initialSpawn) system.runTimeout(() => giveButton(player), 40);
});
system.afterEvents.scriptEventReceive.subscribe(({ id, sourceEntity: p }) => {
  if (p?.typeId !== "minecraft:player") return;
  if (id === "hb:button") giveButton(p);
  if (id === "hb:resetnow") reset(p);
});
