# Squishy Lab 🍑 (3DS / New 2DS XL)

20 satisfying squishies (Mochi Cat, Squish Peach, Teddy Bun, Bunny Mochi, Ducky, Penguin, Strawberry, Donut, Cloud, Avocado, Star Jelly, Dumpling, Piggy, Panda, Galaxy Slime, Egg Yolk and more). Menu: L/R or tap < > to change page.

**Controls:** Stylus = squish & leave dents · L/R/ZL/ZR = squeeze · A = poke · Y = reset · ◀▶ = switch · B = menu · START = exit

## Get the CIA + QR code (no PC tools needed)
1. Create a **public** GitHub repo and upload this whole folder (incl. `.github`).
2. GitHub builds it automatically (Actions tab, ~2 min).
3. Open **Releases → Squishy Lab** → download `SquishyLab-QR.png`.
4. On the 2DS XL: open **FBI → Remote Install → Scan QR Code**, scan it, install.
5. Squishy Lab is now on your HOME menu.

Sound needs `sdmc:/3ds/dspfirm.cdc` (run *DSP1* once). Without it the app works silently.

## Build locally
devkitPro (`3ds-dev`) + `makerom` + `bannertool` in PATH → `make cia`
