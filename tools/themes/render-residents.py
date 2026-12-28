"""Optional Blender 4.5.3 studio for the original Gobkit CC0 models in catalog.json."""

import argparse
import hashlib
import json
import math
import re
import subprocess
from pathlib import Path
from tempfile import TemporaryDirectory

import bpy
from mathutils import Vector

HERE = Path(__file__).resolve().parent
CATALOG = HERE.parents[1] / "extras/plaza/catalog.json"


def shadow(center, rotation, scale):
    # Soft contact ellipse just behind the model, attached to the sprite.
    offset = Vector((0, -0.447, -1)) * scale
    bpy.ops.mesh.primitive_plane_add(size=1, location=rotation @ (center + offset))
    ob = bpy.context.object
    ob.rotation_euler = rotation.to_euler()
    ob.scale = Vector((0.59, 0.105, 1)) * scale
    ob.visible_shadow = False
    material = bpy.data.materials.new("Grounding")
    material.use_nodes = True
    nodes, link = material.node_tree.nodes, material.node_tree.links.new
    dist = nodes.new("ShaderNodeVectorMath")
    dist.operation = "DISTANCE"
    dist.inputs[1].default_value = (0.5, 0.5, 0)
    link(nodes.new("ShaderNodeTexCoord").outputs["UV"], dist.inputs[0])
    ramp = nodes.new("ShaderNodeMapRange")
    ramp.interpolation_type = "SMOOTHERSTEP"
    ramp.inputs["From Max"].default_value = 0.5
    ramp.inputs["To Min"].default_value = 0.33
    ramp.inputs["To Max"].default_value = 0
    link(dist.outputs["Value"], ramp.inputs["Value"])
    mix = nodes.new("ShaderNodeMixShader")
    ink = nodes.new("ShaderNodeEmission")
    ink.inputs["Color"].default_value = (0.016, 0.035, 0.078, 1)
    link(ramp.outputs["Result"], mix.inputs[0])
    link(nodes.new("ShaderNodeBsdfTransparent").outputs[0], mix.inputs[1])
    link(ink.outputs[0], mix.inputs[2])
    link(mix.outputs[0], nodes.get("Material Output").inputs["Surface"])
    ob.data.materials.append(material)


def shoot(source, output, yaw, phase):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 64
    scene.cycles.use_denoising = False
    scene.cycles.max_bounces = 2
    scene.render.threads_mode = "FIXED"
    scene.render.threads = 5
    scene.render.film_transparent = True
    scene.render.resolution_percentage = 100
    scene.render.resolution_x, scene.render.resolution_y = 256, 360
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"
    scene.view_settings.view_transform = "Standard"
    scene.world = bpy.data.worlds.new("Skylight")
    scene.world.use_nodes = True
    scene.world.node_tree.nodes["Background"].inputs[0].default_value = (0.54, 0.57, 0.65, 1)
    bpy.ops.import_scene.gltf(filepath=str(source))
    act = next(a for a in bpy.data.actions if a.name.lower() == "walk")
    for obj in scene.objects:
        if obj.type == "ARMATURE":
            obj.animation_data.action = act
    f0, f1 = act.frame_range
    t = f0 + (f1 - f0) * phase
    scene.frame_set(int(t), subframe=t - int(t))
    for mat in bpy.data.materials:
        if not mat.use_nodes:
            continue
        bsdf = mat.node_tree.nodes.get("Principled BSDF")
        if bsdf:
            bsdf.inputs["Metallic"].default_value = 0
            bsdf.inputs["Roughness"].default_value = 0.83
            bsdf.inputs["Specular IOR Level"].default_value = 0.11
    dg = bpy.context.evaluated_depsgraph_get()
    s, c = math.sin, math.cos
    h, v = math.radians(yaw), math.radians(9)
    eye = Vector((s(h) * c(v), -c(h) * c(v), s(v)))
    rot = (-eye).to_track_quat("-Z", "Y")
    inv = rot.inverted()
    pts = []
    for ob in scene.objects:
        if ob.type == "MESH" and not ob.hide_render and not ob.name.startswith("Icosphere"):
            o = ob.evaluated_get(dg)
            pts.extend(inv @ (o.matrix_world @ v.co) for v in o.data.vertices)
    pmin = Vector(map(min, zip(*pts)))
    pmax = Vector(map(max, zip(*pts)))
    span = pmax - pmin
    scale = max(span.y / 0.93, span.x * 360 / 256 / 0.957)
    mid = (pmin + pmax) * 0.5
    mid.y = pmin.y + scale * 0.46
    bpy.ops.object.camera_add(location=rot @ mid + 6 * scale * eye)
    scene.camera = bpy.context.object
    scene.camera.rotation_euler = rot.to_euler()
    cam = scene.camera.data
    cam.type = "ORTHO"
    cam.ortho_scale = scale
    cam.clip_start = 0.001
    cam.clip_end = 100 * scale
    shadow(mid, rot, scale)

    def sun(pos, strength, color):
        bpy.ops.object.light_add(type="SUN")
        ob = bpy.context.object
        ob.rotation_euler = (-(rot @ Vector(pos))).to_track_quat("-Z", "Y").to_euler()
        ob.data.energy = strength
        ob.data.color = color
        ob.data.angle = 0.32

    sun((-3, 5, 5), 2.2, (1, 0.93, 0.81))
    sun((3, 3, -3), 2, (0.7, 0.89, 1))
    sun((4, 0, 3), 0.52, (1, 0.86, 0.85))
    scene.render.filepath = str(output)
    bpy.ops.render.render(write_still=True)


def model(entry, cache, download):
    url = entry["url"]
    if not re.fullmatch(r"https://gobkit\.com/freebies/[a-zA-Z0-9]+/[a-zA-Z]+\.glb", url):
        raise ValueError("Unexpected model source")
    path = cache / url.rsplit("/", 1)[1]
    if download and not path.exists():
        data = subprocess.check_output(
            ["curl", "-q", "-fsS", "--max-time", "45", "--max-filesize", "4194304", url]
        )
        if hashlib.sha256(data).hexdigest() != entry["sha256"]:
            raise ValueError(f"Source changed at {url}")
        with path.open("xb") as file:
            file.write(data)
    if not path.is_file() or path.stat().st_size > 4194304:
        raise ValueError(f"Invalid model file at {path}")
    with path.open("rb") as file:
        digest = hashlib.sha256(file.read(4194305)).hexdigest()
    if digest != entry["sha256"]:
        raise ValueError(f"Unexpected GLB at {path}")
    return path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("models", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument(
        "--fetch", action="store_true", help="Download missing source models from Gobkit"
    )
    args = parser.parse_args()
    args.models.mkdir(parents=True, exist_ok=True)
    args.output.mkdir(parents=True, exist_ok=False)
    groups = json.loads(CATALOG.read_text())
    for group in groups:
        if not re.fullmatch(r"[a-z]+", group["id"]) or len(group["characters"]) != 8:
            raise ValueError("Invalid catalog group")
        with TemporaryDirectory() as work:
            images = []
            for entry in group["characters"]:
                source = model(entry, args.models.resolve(), args.fetch)
                png = Path(work) / (source.stem + ".png")
                shoot(source, png, entry["yaw"], entry["phase"])
                images.append(png)
            folder = args.output / group["id"]
            folder.mkdir()
            subprocess.run(
                ["node", HERE / "pack-residents.mjs", "--output", folder / "residents.lpr", *images],
                check=True,
            )


if __name__ == "__main__":
    main()
