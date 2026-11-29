# You Are Herobrine (MCPE / Bedrock addon)

Install: open `YouAreHerobrine.mcaddon` (includes the behavior pack and the Herobrine skin pack).
(turn on **Beta APIs** in Experiments if your version asks for it).

## How to "summon" Herobrine
Stack vertically: **Gold Block** (bottom) → **Mossy Cobblestone** → **Netherrack** (top),
then light the netherrack with **Flint and Steel**.

A ~30 second custom-camera cutscene plays (orbits, lightning, levitation, a close-up on your eyes) and you transform:
your name becomes Herobrine, your eyes glow, and you get night vision, speed, strength and fire resistance.
Try the ritual again and you'll be reminded you can't summon yourself.

To undo: `/tag @s remove herobrine`

## Skin
Bedrock addons can't force a player's skin, so the Herobrine skin ships as a skin pack:
Dressing Room → Classic Skins → **You Are Herobrine** → Herobrine.

## Powers menu
After the cutscene you receive **Herobrine's Soul** (a nether star). Use it to open the powers menu:
Smite, Phase Step, Wrath of the Storm, Void Slam, Aura of Terror, Vanish, Ascend, Herobrine's Mark.
Sneak + use recasts your last power. Lost the Soul? `/scriptevent hb:soul`. Menu backup: `/scriptevent hb:menu`.

## Fear & Ultimates
Every kill as Herobrine gives Fear (mob +1, player +25, boss +100). Fear unlocks ultimates:
**Eye Beam** (10), **Black Hole** (30), **APOCALYPSE** (75 — meteor shower with a camera shot).

Passives: attackers may get struck by lightning (Retribution), soul-fire trail while sprinting.
Other players in the world get haunted: whispers, cave sounds, blackouts, and lightning behind them.

## Reset Button addon (`HerobrineReset.mcpack`)
Separate behavior pack — enable it together with the main one. You get a **Reset Herobrine** stone button on join;
use it to confirm and go back to normal (removes powers, Fear, Soul, name, effects). Commands: `/scriptevent hb:button`, `/scriptevent hb:resetnow`.
