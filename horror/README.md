# THE QUIET FLOORS

An ARG horror series. Every episode is found footage of **empty places** in one apartment
building, Harlow House, rendered photoreal in Blender Cycles from a script in this folder.

Nobody is ever on screen. That's a hard rule, and it's enforced in code.

## The realism rule

CG falls apart on hands, faces, bodies, animals, and readable signs. So the series never
shows any of them. It only shows things a path tracer gets right: plaster, carpet, concrete,
light, haze, doors, darkness.

Every scare is **implied presence**:

| Tool          | What the viewer sees                                                     |
|---------------|--------------------------------------------------------------------------|
| `flicker`     | A fluorescent tube stutters.                                             |
| `light_die`   | A light goes out, and doesn't come back.                                 |
| `door`        | A door that was shut is now open, or one closes very slowly.             |
| `shadow`      | Something person-sized crosses a light. Only its shadow is rendered: the occluder is invisible to the camera, reflections and refraction. |

`render.py` refuses any episode whose JSON contains `person`, `human`, `hand`, `face`,
`body`, `figure`, `animal`, or `text`. All on-screen text (ARG codes) is added in post as a
flat overlay, never as a sign inside the world.

## Story (for the writers only, never stated on screen)

The uploader, "the tenant", is filming Harlow House at 03:17 every night. Floors are
emptying. Each episode the tenant's camera reaches a little lower in the building. Doors
numbered 1–7 matter. The tenant never speaks and never appears; you only hear room tone,
and in later episodes the tenant's footsteps stop when the camera keeps moving.

| Ep  | Title              | Place                              | Turn                                      |
|-----|--------------------|------------------------------------|-------------------------------------------|
| E01 | Unit 4B            | 4th-floor corridor, stairwell, basement | Lights die floor by floor; the boiler door opens on its own. |
| E02 | Room Tone          | Corridor, locked CCTV angle        | Ten minutes of nothing. One door is open in the last frame and was never seen opening. |
| E03 | The Seventh Door   | Stairwell, a floor that shouldn't exist (B2) | Steps keep going down past the basement. |
| E04 | Laundry            | Basement                           | Washer doors open one at a time, in sync with the Morse tone. |
| E05 | 03:17              | All sets, same timestamp           | The shadow appears in every location at once. |

Only E01 is scripted so far (`episodes/e01_unit_4b.json`).

## The ARG layer

Clues are hidden so viewers have to dig, and they lead from one episode to the next:

1. **Frame flash.** A 2-frame hex string (E01: `51 55 49 45 54 20 34 42` = "QUIET 4B").
   You only see it frame by frame.
2. **Spectrogram Morse.** An 18.4 kHz tone sits under the room tone. You can't hear it, but
   a spectrogram shows it as Morse (E01: `ROOM 7`).
3. **Metadata.** Uploads go out at 03:17. Descriptions are only a door number. Video
   titles across the series spell a phrase.
4. **Environment continuity.** Which doors are open, and which lights are dead, carries
   over between episodes. Attentive viewers can map the building.

Out of scope here (needs a real-world decision from you): a companion website, social
accounts, phone line. If you build those, use domains and numbers **you own** and never
look like a real company, police department or person.

## Making an episode

```bash
sudo apt-get install -y blender ffmpeg fonts-dejavu-core xvfb
# look-dev: one still of shot 0 at frame 150
blender -b --factory-startup -P horror/render.py -- horror/episodes/e01_unit_4b.json build/look --preview --shot 0 --still 150
# full episode -> build/horror/e01/e01.mp4
horror/build.sh horror/episodes/e01_unit_4b.json            # 1080p, 256 spp (slow on CPU; use a GPU box)
horror/build.sh horror/episodes/e01_unit_4b.json --preview  # 540p, fast-ish draft
```

An episode JSON is a list of shots: `environment` (`corridor`, `stairwell`, `basement`),
`seconds`, camera `mode` (`handheld` adds breathing/walk noise; `locked` reads as CCTV),
`lens` in mm, a camera `path` of points, a `look` target, and timed `events`.

### What makes it look real

- Cycles path tracing, AgX view transform, motion blur, depth of field.
- Every material has noise-driven roughness, grime and bump; edges are bevelled.
- A thin volumetric haze, so light has a body.
- Post: lens distortion with chromatic aberration, vignette, sensor grain, slightly lower
  saturation, 60 Hz mains hum.
- Handheld cameras never move perfectly smoothly.

### Where to push realism next

Swap the procedural materials for scanned PBR textures (Poly Haven, CC0), add HDRI spill
through a window, render with OIDN denoising on a GPU, and add 2–3 photo-scanned props per
set (fire extinguisher, radiator, light switch). Still no people.
