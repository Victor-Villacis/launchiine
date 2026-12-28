"""Blender 4.5.3. Render verified CC0 GLB meshes as orthographic stage props."""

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


def draw(source, target, yaw, elevation, size, part=""):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 40
    scene.cycles.use_denoising = False
    scene.cycles.max_bounces = 2
    scene.render.threads_mode = "FIXED"
    scene.render.threads = 6
    scene.render.film_transparent = True
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"
    scene.view_settings.view_transform = "Standard"
    scene.world = bpy.data.worlds.new("Daylight")
    scene.world.use_nodes = True
    scene.world.node_tree.nodes["Background"].inputs[0].default_value = (0.44, 0.52, 0.68, 1)
    bpy.ops.import_scene.gltf(filepath=str(source.resolve()))
    dg = bpy.context.evaluated_depsgraph_get()
    h, v = math.radians(yaw), math.radians(elevation)
    eye = Vector((math.sin(h) * math.cos(v), -math.cos(h) * math.cos(v), math.sin(v)))
    rot = (-eye).to_track_quat("-Z", "Y")
    inv = rot.inverted()
    pts = []
    for obj in scene.objects:
        if obj.type != "MESH":
            continue
        if part and not obj.name.endswith(part):
            obj.hide_render = True
            continue
        o = obj.evaluated_get(dg)
        pts.extend(inv @ (o.matrix_world @ vert.co) for vert in o.data.vertices)
    pmin = Vector(map(min, zip(*pts)))
    pmax = Vector(map(max, zip(*pts)))
    mid = (pmin + pmax) * 0.5
    span = pmax - pmin
    scale = max(span.x, span.y) * 1.025
    if part == "sails":
        scale = 2 * max((p - mid).xy.length for p in pts) * 1.01
        span.x = span.y = scale
    print(
        "INFO",
        source.stem,
        part,
        *[tuple(round(q, 4) for q in point) for point in (pmin, pmax)],
        round(scale, 3),
    )
    scene.render.resolution_x = math.ceil(size * span.x / max(span.x, span.y))
    scene.render.resolution_y = math.ceil(size * span.y / max(span.x, span.y))
    bpy.ops.object.camera_add(location=rot @ mid + 6 * scale * eye)
    scene.camera = bpy.context.object
    scene.camera.rotation_euler = rot.to_euler()
    cam = scene.camera.data
    cam.type = "ORTHO"
    cam.ortho_scale = scale
    cam.clip_start = 0.001
    cam.clip_end = 100 * scale

    def sun(pos, strength, color):
        bpy.ops.object.light_add(type="SUN")
        ob = bpy.context.object
        ob.rotation_euler = (-(rot @ Vector(pos))).to_track_quat("-Z", "Y").to_euler()
        ob.data.energy = strength
        ob.data.color = color
        ob.data.angle = 0.30

    sun((-5, 6, 4), 2.2, (1, 0.90, 0.72))
    sun((3, 3, -3), 2.1, (0.86, 0.94, 1))
    sun((4, 1, 3), 0.33, (1, 0.85, 0.77))
    scene.render.filepath = str(target.resolve())
    bpy.ops.render.render(write_still=True)


HERE = Path(__file__).resolve().parent
LIBRARY = HERE.parents[1] / "extras/plaza/worlds"


def verify(row, cache, fetch):
    url = row["url"]
    if not re.fullmatch(r"https://grab3d\.com/dl/([a-z-]+)/\1\.glb", url):
        raise ValueError("Unexpected model source")
    file = cache / url.rsplit("/", 1)[1]
    if not file.exists() and fetch:
        data = subprocess.check_output(
            ["curl", "-q", "-fsS", "--max-time", "45", "--max-filesize", "12000000", url]
        )
        if hashlib.sha256(data).hexdigest() != row["sha256"]:
            raise ValueError(f"Upstream model changed at {url}")
        with file.open("xb") as stream:
            stream.write(data)
    if (
        not file.is_file()
        or file.stat().st_size > 12000000
        or hashlib.sha256(file.read_bytes()).hexdigest() != row["sha256"]
    ):
        raise ValueError(f"Expected original CC0 model for {file}")
    return file


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("models", type=Path)
    parser.add_argument("destination", type=Path)
    parser.add_argument("--fetch", action="store_true", help="Download missing source models from Grab3D")
    args = parser.parse_args()
    args.models.mkdir(exist_ok=True, parents=True)
    out = args.destination.resolve()
    out.mkdir(exist_ok=False, parents=True)
    with TemporaryDirectory() as directory:
        for row in json.loads((LIBRARY / "sources.json").read_text()):
            source = verify(row, args.models, args.fetch)
            part = row.get("part", "")
            if part not in ("", "body", "sails"):
                raise ValueError("Unexpected part")
            name = part or source.stem
            target = Path(directory) / (name + ".png")
            draw(source, target, row["yaw"], row["tilt"], row["size"], part)
            if name in ("sails", "wish-sky-lantern", "airship-cozy", "sky-balloon-lift"):
                subprocess.run(
                    ["cwebp", "-q", "87", "-m", "6", "-quiet", target, "-o", out / (name + ".webp")],
                    check=True,
                )
        subprocess.run(["node", HERE / "worlds.mjs", directory, out], check=True)
    subprocess.run(
        [
            "cwebp",
            "-quiet",
            "-q",
            "78",
            "-m",
            "6",
            HERE.parents[1] / "data/images/plaza_courtyard.png",
            "-o",
            out / "classic.webp",
        ],
        check=True,
    )


if __name__ == "__main__":
    main()
