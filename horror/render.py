"""THE QUIET FLOORS - realistic environment renderer (Blender 4.x, Cycles).

    blender -b --factory-startup -P horror/render.py -- horror/episodes/e01_unit_4b.json OUT_DIR [--preview] [--shot N]

Hard rule, enforced here: the renderer has NO way to build a person, hand, face, animal
or readable in-world text. Presence is only ever implied: a door moving, a light dying,
a shadow crossing a wall (cast by an invisible occluder that never appears on camera),
footstep dust, a sound. If something can't be made photoreal, it isn't in the toolbox.
"""
import bpy, json, math, random, sys
from mathutils import Vector

FORBIDDEN = {"person", "human", "hand", "hands", "face", "body", "figure", "animal", "text"}


def args():
    a = sys.argv[sys.argv.index("--") + 1:]
    shot = int(a[a.index("--shot") + 1]) if "--shot" in a else None
    still = int(a[a.index("--still") + 1]) if "--still" in a else None
    global SAMPLES, RANGE
    if "--range" in a:  # render only frames A..B of the shot (CI sharding)
        i = a.index("--range")
        RANGE = (int(a[i + 1]), int(a[i + 2]))
    global RES
    if "--res" in a:
        i = a.index("--res")
        RES = (int(a[i + 1]), int(a[i + 2]))
    if "--samples" in a:  # override for quick drafts on slow machines
        SAMPLES = int(a[a.index("--samples") + 1])
    return a[0], a[1], "--preview" in a, shot, still


# ---------------------------------------------------------------- materials
def mat(name, base, rough=0.6, bump=0.15, scale=8.0, dirt=0.35, emit=None, metal=0.0):
    """Principled BSDF with noise-driven roughness/colour variation, grime and bump.
    Flat CG surfaces are the #1 realism killer, so every material gets breakup."""
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt, L = m.node_tree, m.node_tree.links
    bsdf = nt.nodes["Principled BSDF"]
    tc = nt.nodes.new("ShaderNodeTexCoord")
    noise = nt.nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = scale
    noise.inputs["Detail"].default_value = 12
    noise.inputs["Roughness"].default_value = 0.65
    grime = nt.nodes.new("ShaderNodeTexMusgrave") if hasattr(bpy.types, "ShaderNodeTexMusgrave") else nt.nodes.new("ShaderNodeTexNoise")
    grime.inputs["Scale"].default_value = scale * 0.25
    L.new(tc.outputs["Object"], noise.inputs["Vector"])
    L.new(tc.outputs["Object"], grime.inputs["Vector"])
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].position = 0.45
    ramp.color_ramp.elements[1].position = 0.75
    L.new(grime.outputs[0], ramp.inputs["Fac"])
    mix = nt.nodes.new("ShaderNodeMix")
    mix.data_type = "RGBA"
    mix.inputs[6].default_value = (*base, 1)
    dark = tuple(c * (1 - dirt) * 0.6 for c in base)
    mix.inputs[7].default_value = (*dark, 1)
    L.new(ramp.outputs["Color"], mix.inputs["Factor"])
    L.new(mix.outputs[2], bsdf.inputs["Base Color"])
    rr = nt.nodes.new("ShaderNodeMapRange")
    rr.inputs["To Min"].default_value = max(0.05, rough - 0.2)
    rr.inputs["To Max"].default_value = min(1.0, rough + 0.2)
    L.new(noise.outputs["Fac"], rr.inputs["Value"])
    L.new(rr.outputs["Result"], bsdf.inputs["Roughness"])
    bmp = nt.nodes.new("ShaderNodeBump")
    bmp.inputs["Strength"].default_value = bump
    L.new(noise.outputs["Fac"], bmp.inputs["Height"])
    L.new(bmp.outputs["Normal"], bsdf.inputs["Normal"])
    bsdf.inputs["Metallic"].default_value = metal
    if emit:
        bsdf.inputs["Emission Color"].default_value = (*emit, 1)
        bsdf.inputs["Emission Strength"].default_value = 6.0
    return m


def box(name, loc, size, material, bevel=0.01):
    bpy.ops.mesh.primitive_cube_add(location=loc)
    o = bpy.context.object
    o.name = name
    o.scale = (size[0] / 2, size[1] / 2, size[2] / 2)
    bpy.ops.object.transform_apply(scale=True)
    if bevel:  # real edges are never perfectly sharp; catches highlights
        b = o.modifiers.new("bevel", "BEVEL")
        b.width, b.segments = bevel, 2
    o.data.materials.append(material)
    return o


def ceiling_light(name, loc, color=(1.0, 0.95, 0.85), power=60):
    housing = box(name + "_housing", loc, (0.3, 1.2, 0.06), M["fixture"], 0.005)
    bpy.ops.object.light_add(type="AREA", location=(loc[0], loc[1], loc[2] - 0.05))
    lt = bpy.context.object
    lt.name = name
    lt.data.shape, lt.data.size, lt.data.size_y = "RECTANGLE", 0.25, 1.1
    lt.data.energy, lt.data.color = power, color
    lt.rotation_euler = (0, 0, 0)
    return lt


def door(name, hinge, width=0.9, height=2.05, facing=0.0):
    """Hinged door: an empty at the hinge is the pivot we animate."""
    bpy.ops.object.empty_add(location=hinge)
    piv = bpy.context.object
    piv.name = name
    leaf = box(name + "_leaf", (hinge[0] + width / 2, hinge[1], hinge[2] + height / 2),
               (width, 0.045, height), M["door"], 0.006)
    knob = box(name + "_knob", (hinge[0] + width - 0.08, hinge[1] - 0.05, hinge[2] + 1.0),
               (0.05, 0.06, 0.05), M["brass"], 0.02)
    for o in (leaf, knob):
        o.parent = piv
        o.matrix_parent_inverse = piv.matrix_world.inverted()
    piv.rotation_euler.z = facing  # rotate after parenting so the leaf swings into the wall
    return piv


# ---------------------------------------------------------------- environments
def build_corridor(e):
    """Apartment-block corridor, 2.1 m wide, 30 m long, doors both sides."""
    L, W, H = 30, 2.1, 2.6
    box("floor", (0, L / 2, -0.05), (W, L, 0.1), M["carpet"], 0)
    box("ceiling", (0, L / 2, H + 0.05), (W, L, 0.1), M["ceiling"], 0)
    box("wall_l", (-W / 2 - 0.05, L / 2, H / 2), (0.1, L, H), M["wall"], 0)
    box("wall_r", (W / 2 + 0.05, L / 2, H / 2), (0.1, L, H), M["wall"], 0)
    box("wall_end", (0, L + 0.05, H / 2), (W, 0.1, H), M["wall"], 0)
    box("skirt_l", (-W / 2 + 0.01, L / 2, 0.06), (0.02, L, 0.12), M["trim"], 0.003)
    box("skirt_r", (W / 2 - 0.01, L / 2, 0.06), (0.02, L, 0.12), M["trim"], 0.003)
    for i, y in enumerate(range(3, L - 1, 4)):
        side = -1 if i % 2 else 1
        door(f"door_{i}", (side * (W / 2 - 0.03), y, 0), facing=math.radians(90 * side))
    lights = [ceiling_light(f"lamp_{i}", (0, y, H - 0.04)) for i, y in enumerate(range(2, L, 5))]
    return lights


def build_stairwell(e):
    """Concrete stairwell, switchback flights, one bare bulb per landing."""
    for lvl in range(4):
        z = lvl * 3.0
        box(f"landing_{lvl}", (0, 3.2, z - 0.1), (3.0, 1.4, 0.2), M["concrete"], 0.01)
        for s in range(10):
            dirn = 1 if lvl % 2 == 0 else -1
            x = -0.85 if dirn == 1 else 0.85
            box(f"step_{lvl}_{s}", (x, 2.2 - s * 0.28, z + 0.15 * (s + 1) - 0.08),
                (1.2, 0.3, 0.16), M["concrete"], 0.008)
        box(f"rail_{lvl}", (0, 1.0, z + 1.0), (0.04, 3.0, 0.04), M["steel"], 0.01)
    box("shaft_l", (-1.55, 1.5, 6), (0.1, 5, 14), M["concrete"], 0)
    box("shaft_r", (1.55, 1.5, 6), (0.1, 5, 14), M["concrete"], 0)
    box("shaft_b", (0, 3.95, 6), (3.2, 0.1, 14), M["concrete"], 0)
    box("shaft_f", (0, -1.0, 6), (3.2, 0.1, 14), M["concrete"], 0)
    door("door_fire", (-0.45, 3.88, 0), facing=0)
    lights = []
    for lvl in range(4):
        bpy.ops.object.light_add(type="POINT", location=(0, 3.3, lvl * 3.0 + 2.4))
        lt = bpy.context.object
        lt.name, lt.data.energy, lt.data.shadow_soft_size = f"bulb_{lvl}", 40, 0.03
        lt.data.color = (1.0, 0.78, 0.5)
        lights.append(lt)
    return lights


def build_basement(e):
    """Basement laundry room: pipes, washers (plain boxes w/ porthole), drain, one tube light."""
    box("floor", (0, 3, -0.05), (6, 6, 0.1), M["concrete"], 0)
    box("ceiling", (0, 3, 2.45), (6, 6, 0.1), M["concrete"], 0)
    for n, loc, sz in [("wb", (0, 6.05, 1.2), (6, 0.1, 2.5)), ("wl", (-3.05, 3, 1.2), (0.1, 6, 2.5)),
                       ("wr", (3.05, 3, 1.2), (0.1, 6, 2.5)), ("wf", (0, -0.05, 1.2), (6, 0.1, 2.5))]:
        box(n, loc, sz, M["block"], 0)
    for i in range(3):
        box(f"washer_{i}", (-2.0 + i * 0.75, 5.6, 0.43), (0.68, 0.65, 0.86), M["enamel"], 0.03)
        bpy.ops.mesh.primitive_cylinder_add(radius=0.2, depth=0.04, location=(-2.0 + i * 0.75, 5.26, 0.48),
                                            rotation=(math.pi / 2, 0, 0))
        bpy.context.object.data.materials.append(M["glass"])
    for i, z in enumerate((2.15, 2.25)):
        bpy.ops.mesh.primitive_cylinder_add(radius=0.05, depth=6, location=(0, 1 + i * 0.3, z),
                                            rotation=(0, math.pi / 2, 0))
        bpy.context.object.data.materials.append(M["steel"])
    bpy.ops.mesh.primitive_cylinder_add(radius=0.12, depth=0.01, location=(0.5, 3, 0.0))
    bpy.context.object.data.materials.append(M["steel"])
    door("door_boiler", (2.98, 1.2, 0), facing=math.radians(90))
    return [ceiling_light("tube", (0, 3, 2.38), color=(0.85, 1.0, 0.9), power=45)]


ENVIRONMENTS = {"corridor": build_corridor, "stairwell": build_stairwell, "basement": build_basement}


# ---------------------------------------------------------------- events (implied presence only)
def ev_flicker(e, lights, fps):
    lt = lights[e.get("light", 0)]
    base = lt.data.energy
    rnd = random.Random(e.get("seed", 1))
    f = int(e["at"] * fps)
    for k in range(int(e.get("dur", 2) * fps)):
        lt.data.energy = base * (rnd.choice([0, 0.05, 0.3, 1, 1, 1]))
        lt.data.keyframe_insert("energy", frame=f + k)
    lt.data.energy = base
    lt.data.keyframe_insert("energy", frame=f + k + 1)


def ev_light_die(e, lights, fps):
    lt = lights[e.get("light", 0)]
    f = int(e["at"] * fps)
    lt.data.keyframe_insert("energy", frame=f)
    lt.data.energy = 0
    lt.data.keyframe_insert("energy", frame=f + 2)


def ev_door(e, lights, fps):
    piv = bpy.data.objects[e["door"]]
    f0, f1 = int(e["at"] * fps), int((e["at"] + e.get("dur", 4)) * fps)
    piv.keyframe_insert("rotation_euler", index=2, frame=f0)
    piv.rotation_euler.z += math.radians(e.get("angle", 25))
    piv.keyframe_insert("rotation_euler", index=2, frame=f1)


def ev_shadow(e, lights, fps):
    """A tall soft occluder that only exists as a shadow: invisible to camera, glossy and
    transmission rays, so nothing is ever 'seen' - only the light is interrupted."""
    bpy.ops.mesh.primitive_cylinder_add(radius=0.22, depth=1.75)
    o = bpy.context.object
    o.name = "occluder"
    o.visible_camera = o.visible_glossy = o.visible_transmission = False
    a, b = Vector(e["from"]), Vector(e["to"])
    f0, f1 = int(e["at"] * fps), int((e["at"] + e.get("dur", 1.5)) * fps)
    o.location = a
    o.keyframe_insert("location", frame=f0)
    o.location = b
    o.keyframe_insert("location", frame=f1)
    o.hide_render = True
    o.keyframe_insert("hide_render", frame=f0 - 1)
    o.keyframe_insert("hide_render", frame=f1 + 1)
    o.hide_render = False
    o.keyframe_insert("hide_render", frame=f0)
    o.keyframe_insert("hide_render", frame=f1)


EVENTS = {"flicker": ev_flicker, "light_die": ev_light_die, "door": ev_door, "shadow": ev_shadow}


# ---------------------------------------------------------------- camera (handheld / CCTV)
def camera(shot, fps, frames):
    bpy.ops.object.camera_add()
    cam = bpy.context.object
    bpy.context.scene.camera = cam
    cam.data.lens = shot.get("lens", 24)
    cam.data.sensor_width = 23.5
    cam.data.dof.use_dof = shot.get("dof", True)
    cam.data.dof.aperture_fstop = 2.8
    path = [Vector(p) for p in shot["path"]]
    target = Vector(shot["look"])
    bpy.ops.object.empty_add(location=target)
    tgt = bpy.context.object
    cam.data.dof.focus_object = tgt
    tr = cam.constraints.new("TRACK_TO")
    tr.target, tr.track_axis, tr.up_axis = tgt, "TRACK_NEGATIVE_Z", "UP_Y"
    for i, p in enumerate(path):
        cam.location = p
        cam.keyframe_insert("location", frame=1 + round(i * (frames - 1) / max(1, len(path) - 1)))
    if shot.get("mode", "handheld") == "handheld":  # breathing + walk bob, never perfectly smooth
        for fc in cam.animation_data.action.fcurves:
            n = fc.modifiers.new("NOISE")
            n.scale, n.strength = 18, 0.035
            n.phase = random.random() * 100
        tgt.keyframe_insert("location", frame=1)
        tgt.animation_data_create()
        for fc in tgt.animation_data.action.fcurves:
            n = fc.modifiers.new("NOISE")
            n.scale, n.strength = 25, 0.06


# ---------------------------------------------------------------- render + "real camera" post
def setup_render(out, preview, fps, frames, tag):
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.samples = 24 if preview else 256
    import _cycles  # distro builds may lack OIDN; then fall back to more samples
    has_oidn = getattr(_cycles, "with_openimagedenoise", False)
    sc.cycles.use_denoising = bool(has_oidn)
    if not has_oidn:
        sc.cycles.samples *= 2
    if SAMPLES:
        sc.cycles.samples = SAMPLES
    sc.cycles.max_bounces = 8
    sc.render.resolution_x, sc.render.resolution_y = (960, 540) if preview else (1920, 1080)
    if RES:
        sc.render.resolution_x, sc.render.resolution_y = RES
    sc.render.fps = fps
    sc.frame_start, sc.frame_end = 1, frames
    sc.render.use_motion_blur = True
    sc.view_settings.view_transform = "AgX" if "AgX" in [v for v in sc.view_settings.bl_rna.properties["view_transform"].enum_items.keys()] else "Filmic"
    sc.view_settings.look = "None"
    sc.view_settings.exposure = 0.0
    # volumetric haze: dust in the air makes light read as real
    w = bpy.data.worlds.new("w")
    sc.world = w
    w.use_nodes = True
    w.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.0
    vol = w.node_tree.nodes.new("ShaderNodeVolumePrincipled")
    vol.inputs["Density"].default_value = 0.015
    w.node_tree.links.new(vol.outputs[0], w.node_tree.nodes["World Output"].inputs["Volume"])
    # compositor: lens distortion + chromatic aberration, vignette, sensor grain
    sc.use_nodes = True
    nt = sc.node_tree
    nt.nodes.clear()
    rl = nt.nodes.new("CompositorNodeRLayers")
    ld = nt.nodes.new("CompositorNodeLensdist")
    ld.inputs["Distortion"].default_value = -0.02
    ld.inputs["Dispersion"].default_value = 0.012
    ell = nt.nodes.new("CompositorNodeEllipseMask")
    ell.width, ell.height = 0.95, 0.85
    blur = nt.nodes.new("CompositorNodeBlur")
    blur.size_x = blur.size_y = 200
    blur.use_relative = False
    vig = nt.nodes.new("CompositorNodeMixRGB")
    vig.blend_type = "MULTIPLY"
    vig.inputs[0].default_value = 0.55
    comp = nt.nodes.new("CompositorNodeComposite")
    L = nt.links
    L.new(rl.outputs["Image"], ld.inputs["Image"])
    L.new(ell.outputs["Mask"], blur.inputs["Image"])
    L.new(ld.outputs["Image"], vig.inputs[1])
    L.new(blur.outputs["Image"], vig.inputs[2])
    L.new(vig.outputs["Image"], comp.inputs["Image"])
    sc.render.image_settings.file_format = "PNG"
    sc.render.filepath = f"{out}/{tag}_"


def main():
    ep_path, out, preview, only, still = args()
    ep = json.load(open(ep_path))
    blob = json.dumps(ep).lower()
    bad = [w for w in FORBIDDEN if f'"{w}"' in blob]
    if bad:
        raise SystemExit(f"Refusing: episode asks for things we can't render photoreal: {bad}")
    fps = ep.get("fps", 24)
    for i, shot in enumerate(ep["shots"]):
        if only is not None and i != only:
            continue
        bpy.ops.wm.read_factory_settings(use_empty=True)
        random.seed(shot.get("seed", i))
        global M
        M = {
            "wall": mat("wall", (0.55, 0.52, 0.44), 0.75, 0.05, 3),
            "ceiling": mat("ceiling", (0.62, 0.61, 0.57), 0.9, 0.2, 14),
            "carpet": mat("carpet", (0.18, 0.09, 0.07), 0.95, 0.6, 60, 0.5),
            "trim": mat("trim", (0.28, 0.2, 0.13), 0.4, 0.05, 6),
            "door": mat("door", (0.34, 0.22, 0.13), 0.45, 0.04, 2),
            "brass": mat("brass", (0.7, 0.55, 0.3), 0.3, 0.02, 30, 0.4, metal=1.0),
            "fixture": mat("fixture", (0.8, 0.8, 0.78), 0.4, 0.01, 10, emit=(1, 0.96, 0.88)),
            "concrete": mat("concrete", (0.42, 0.41, 0.39), 0.85, 0.35, 9, 0.45),
            "block": mat("block", (0.5, 0.5, 0.48), 0.9, 0.12, 5, 0.4),
            "steel": mat("steel", (0.5, 0.5, 0.5), 0.35, 0.05, 20, 0.5, metal=1.0),
            "enamel": mat("enamel", (0.85, 0.84, 0.8), 0.25, 0.02, 4, 0.3),
            "glass": mat("glass", (0.05, 0.06, 0.06), 0.05, 0.0, 4, 0.1),
        }
        frames = int(shot["seconds"] * fps)
        lights = ENVIRONMENTS[shot["environment"]](shot)
        for e in shot.get("events", []):
            EVENTS[e["type"]](e, lights, fps)
        camera(shot, fps, frames)
        setup_render(out, preview, fps, frames, f"shot{i:02d}")
        if still is not None:  # one frame, for look-dev
            bpy.context.scene.frame_set(still)
            bpy.context.scene.render.filepath += f"{still:04d}.png"
            bpy.ops.render.render(write_still=True)
        else:
            if RANGE:
                sc = bpy.context.scene
                sc.frame_start, sc.frame_end = RANGE[0], min(RANGE[1], frames)
            bpy.ops.render.render(animation=True)


M = {}
SAMPLES = None
RES = None
RANGE = None
main()
