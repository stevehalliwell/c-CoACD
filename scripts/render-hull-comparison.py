"""Verify ordered CoACD OBJ exports and render a matched Blender contact sheet.

Run with Blender 4.5+: blender -b --factory-startup --python-exit-code 1
  --python scripts/render-hull-comparison.py -- EXPORT_ROOT [--fixtures ID ...]
EXPORT_ROOT contains baseline/, box3d/, qhull/ OBJ directories and matching TSVs.
For --fixed-final, use baseline/, qhull/, convhull/ and matching TSVs instead.
"""

import argparse
import hashlib
import json
import math
from pathlib import Path
import re
import struct
import sys

FINAL_VARIANTS = (("baseline", "Ordered hull baseline"), ("box3d", "Box3D final"), ("qhull", "Qhull final"))
TRIAL_VARIANTS = (("baseline", "QuickHull trial"), ("qhull", "Qhull trial"), ("convhull", "convhull_3d trial"))
COLORS = (
    (0.28, 0.76, 0.95, 1), (0.98, 0.62, 0.29, 1), (0.45, 0.83, 0.55, 1), (0.83, 0.49, 0.93, 1),
    (0.98, 0.84, 0.31, 1), (0.96, 0.45, 0.55, 1), (0.48, 0.58, 0.97, 1), (0.31, 0.89, 0.79, 1),
)


def read_report(path):
    cases = {}
    for line in path.read_text(encoding="utf-8").splitlines():
        row = line.split("\t")
        if row[0] != "case":
            continue
        if len(row) != 13 or row[1] in cases:
            raise ValueError(f"Invalid case row in {path}")
        cases[row[1]] = {"input": row[2], "output": row[3], "hulls": int(row[4]), "vertices": int(row[5]),
                         "probes": row[11], "grade": row[12]}
    return cases


def read_obj(path, record):
    parts = []
    base_index = 1
    for line in path.read_text(encoding="utf-8").splitlines():
        row = line.split()
        if not row or row[0] == "#":
            continue
        if row == ["o", f"hull_{len(parts)}"]:
            if parts:
                base_index += len(parts[-1][0])
            parts.append(([], []))
        elif parts and row[0] in ("v", "f") and len(row) == 4:
            vertices, faces = parts[-1]
            if row[0] == "v" and not faces:
                xyz = tuple(map(float, row[1:]))
                if not all(map(math.isfinite, xyz)):
                    raise ValueError(f"Nonfinite vertex in {path}")
                vertices.append(xyz)
            elif row[0] == "f":
                indices = tuple(int(i) - base_index for i in row[1:])
                if len(set(indices)) != 3 or not all(0 <= i < len(vertices) for i in indices):
                    raise ValueError(f"Invalid triangle in {path}")
                faces.append(indices)
            else:
                raise ValueError(f"Vertex after faces in {path}")
        else:
            raise ValueError(f"Unexpected OBJ row in {path}")
    count = sum(len(v) for v, _ in parts)
    if len(parts) != record["hulls"] or count != record["vertices"] or not parts:
        raise ValueError(f"OBJ count differs from benchmark in {path}")
    digest = hashlib.sha256(struct.pack("<Q", len(parts)))
    for vertices, faces in parts:
        if len(vertices) < 4 or len(faces) < 4:
            raise ValueError(f"Incomplete hull in {path}")
        digest.update(struct.pack("<QQ", len(vertices), len(faces)))
        for vertex in vertices:
            digest.update(struct.pack("<3d", *vertex))
        for face in faces:
            digest.update(struct.pack("<3I", *face))
    if digest.hexdigest() != record["output"]:
        raise ValueError(f"Ordered hull hash differs from benchmark in {path}")
    return parts


def render(root, fixtures, data, variants, fixed_final):
    import bpy
    from mathutils import Vector

    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.name = f"Trial comparison - {fixed_final} final" if fixed_final else "Final hull comparison"
    comparison = bpy.data.collections.new(scene.name)
    scene.collection.children.link(comparison)
    camera_direction = Vector((1.25, -2.15, 1.35)).normalized()
    rotation = (-camera_direction).to_track_quat("-Z", "Y")
    right = rotation @ Vector((1, 0, 0))
    up = rotation @ Vector((0, 1, 0))
    spacing = 3.45
    row_step = 2.85

    def label(text, x, y, size, color):
        curve = bpy.data.curves.new(text, "FONT")
        curve.body, curve.size, curve.align_x = text, size, "CENTER"
        obj = bpy.data.objects.new(text, curve)
        obj.rotation_euler = rotation.to_euler()
        obj.location = right*x + up*y + camera_direction*1.4
        obj.color = color
        comparison.objects.link(obj)

    pale = (0.91, 0.94, 0.98, 1)
    amber = (1, 0.71, 0.35, 1)
    top = (len(fixtures) - 1) * row_step / 2
    for col, (_, heading) in enumerate(variants):
        x = (col - 1)*spacing
        label(heading, x, top + 1.42, .25, pale)
        if fixed_final:
            label(f"{fixed_final} final (fixed)", x, top + 1.20, .134, pale)
    for row, fixture in enumerate(fixtures):
        y = top - row * row_step
        # Teapot is Y-up with its spout on Z. Make it upright and face sideways.
        def display_point(v):
            return (v[2], v[0], v[1]) if fixture == "tea-pot" else v

        all_points = [display_point(v) for variant, _ in variants
                      for vertices, _ in data[fixture][variant][1] for v in vertices]
        low = Vector([min(p[i] for p in all_points) for i in range(3)])
        high = Vector([max(p[i] for p in all_points) for i in range(3)])
        center = (low + high) / 2
        scale = 2.18 / (high - low).length
        for col, (variant, heading) in enumerate(variants):
            x = (col - 1)*spacing
            origin = right*x + up*y
            record, parts = data[fixture][variant]
            collection = bpy.data.collections.new(f"{fixture} - {heading}")
            comparison.children.link(collection)
            for i, (vertices, faces) in enumerate(parts):
                name = f"{fixture} - {heading} - hull {i:02}"
                mesh = bpy.data.meshes.new(name)
                mesh.from_pydata([(Vector(display_point(v)) - center)*scale for v in vertices], [], faces)
                mesh.update()
                obj = bpy.data.objects.new(name, mesh)
                obj.location = origin
                obj.color = COLORS[i % len(COLORS)]
                collection.objects.link(obj)
            grade = record["grade"].replace("_", " ").capitalize()
            color = pale if record["grade"] in ("exact", "equivalent") else amber
            hulls = "1 hull" if len(parts) == 1 else f"{len(parts)} hulls"
            label(f"{fixture} | {grade} | {hulls}", x, y-1.26, .134, color)

    camera = bpy.data.objects.new("Matched orthographic camera", bpy.data.cameras.new("Comparison"))
    comparison.objects.link(camera)
    camera.rotation_euler = rotation.to_euler()
    camera.location = camera_direction*25 + up*.20
    camera.data.type = "ORTHO"
    width, height = 10.9, len(fixtures)*row_step + .58
    camera.data.ortho_scale = max(width, height)
    scene.camera = camera
    scene.render.engine = "BLENDER_WORKBENCH"
    scene.render.resolution_x = 1650
    scene.render.resolution_y = round(1650 * height / width)
    scene.render.resolution_percentage = 100
    shading = scene.display.shading
    shading.light = "STUDIO"
    shading.color_type = "OBJECT"
    shading.background_type = "WORLD"
    shading.show_shadows = False
    shading.show_cavity = True
    shading.cavity_type = "BOTH"
    shading.curvature_ridge_factor = 1.3
    shading.curvature_valley_factor = .8
    scene.world = bpy.data.worlds.new("Comparison background")
    scene.world.color = (.035, .045, .060)
    scene.render.image_settings.file_format = "PNG"
    scene.render.filepath = "//comparison.png"
    for screen in bpy.data.screens:
        for area in screen.areas:
            if area.type == "VIEW_3D":
                space = area.spaces.active
                space.region_3d.view_perspective = "CAMERA"
                space.shading.color_type = "OBJECT"
                space.overlay.show_overlays = False
    bpy.ops.wm.save_as_mainfile(filepath=str(root / "comparison.blend"))
    bpy.ops.render.render(write_still=True)


def main():
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path, help="existing export root with variant OBJ directories and TSVs")
    parser.add_argument("--fixtures", nargs="+", default=["cube", "l-prism", "torus", "tea-pot"])
    final_names = {"local": "Local hull", "bullet": "Bullet (historical)", "qhull": "Qhull"}
    parser.add_argument("--fixed-final", choices=final_names, help="compare trial libraries with this final library fixed")
    options = parser.parse_args(args)
    root = options.root.resolve()
    fixed_final = final_names.get(options.fixed_final)
    variants = TRIAL_VARIANTS if fixed_final else FINAL_VARIANTS
    if len(set(options.fixtures)) != len(options.fixtures) or not 1 <= len(options.fixtures) <= 8 or any(
            not re.fullmatch(r"[a-z0-9-]{1,48}", x) for x in options.fixtures):
        parser.error("select 1..8 distinct lowercase fixture IDs")
    if any((root / file).exists() for file in ("comparison.blend", "comparison.png", "verified.json")):
        parser.error("refusing to overwrite comparison outputs")
    reports = {variant: read_report(root / f"{variant}.tsv") for variant, _ in variants}
    data = {}
    for fixture in options.fixtures:
        data[fixture] = {}
        for variant, _ in variants:
            record = reports[variant][fixture]
            if record["input"] != reports["baseline"][fixture]["input"]:
                raise ValueError(f"Input mismatch for {fixture}")
            parts = read_obj(root / variant / f"{fixture}.obj", record)
            data[fixture][variant] = (record, parts)
    print(f"Verified ordered SHA-256 for {len(options.fixtures)*len(variants)} OBJ files", flush=True)
    render(root, options.fixtures, data, variants, fixed_final)
    with (root / "verified.json").open("x", encoding="utf-8") as stream:
        json.dump({mesh: {variant: entry[0] for variant, entry in values.items()}
                   for mesh, values in data.items()}, stream, indent=2)
        stream.write("\n")
    print(f"Saved {root / 'comparison.blend'} and {root / 'comparison.png'}")


if __name__ == "__main__":
    main()
