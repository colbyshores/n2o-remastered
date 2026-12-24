"""Inside Blender (blender.sh): opens finished insects, checks each level with Blender's own mesh tools and saves
build-assets/hd/blend/NAME.blend, every level and the handles in one scene, to look at or to edit by hand.

usage: blender.sh bl_scene.py FOLDER NAME=8 NAME=74+96 ..."""
import struct
import sys
from pathlib import Path

import bmesh
import bpy
import numpy as np

VERTEX = np.dtype([("pos", "<f4", 3), ("uv", "<f4", 2), ("color", "u1", 4), ("normal", "i1", 4), ("handle", "u1", 2), ("weight", "u1", 2)])


def levels(data):
    count = struct.unpack_from("<I", data)[0]
    for at in struct.unpack_from("<4I", data, 12)[:count]:
        nv, ni, nr, _ = struct.unpack_from("<IIIf", data, at)
        ranges = [struct.unpack_from("<IIHBB", data, at + 16 + 12 * k) for k in range(nr)]
        v = np.frombuffer(data, VERTEX, nv, at + 16 + 12 * nr)
        yield v, np.frombuffer(data, "<u2", ni, at + 16 + 12 * nr + 32 * nv).astype(int).reshape(-1, 3), ranges


def material(name, path, clear):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nodes, links = m.node_tree.nodes, m.node_tree.links
    shader, picture = nodes["Principled BSDF"], nodes.new("ShaderNodeTexImage")
    picture.image = bpy.data.images.load(str(path), check_existing=True)
    picture.image.pack()
    shader.inputs["Roughness"].default_value = 0.6
    links.new(picture.outputs["Color"], shader.inputs["Base Color"])
    if clear:
        links.new(picture.outputs["Alpha"], shader.inputs["Alpha"])
        m.blend_method = "HASHED"
    return m


def add(name, v, tris, ranges, solid, clear, offset):
    """The solid triangles and, once, the wings; y up becomes z up."""
    tris = tris[:(ranges[0][1] + (ranges[1][1] if len(ranges) > 1 else 0)) // 3]
    me = bpy.data.meshes.new(name)
    turn = lambda p: np.stack([p[:, 0], p[:, 2], p[:, 1]], -1).astype(float)
    me.from_pydata((turn(v["pos"]) / 100 + offset).tolist(), [], tris[:, ::-1].tolist())    # swapping axes mirrors the faces
    me.materials.append(solid)
    me.materials.append(clear)
    me.polygons.foreach_set("material_index", (np.arange(len(tris)) >= ranges[0][1] // 3).astype(int))
    me.polygons.foreach_set("use_smooth", [True] * len(tris))
    uv = v["uv"][tris[:, ::-1].ravel()].astype(float)
    uv[:, 1] = 1 - uv[:, 1]
    me.uv_layers.new(name="skin").data.foreach_set("uv", uv.ravel())
    n = turn(v["normal"][:, :3] / 127.0)
    me.use_auto_smooth = True
    me.normals_split_custom_set_from_vertices(n.tolist())
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    for k in sorted(set(v["handle"].ravel()) - {255}):
        group = ob.vertex_groups.new(name=f"handle {k}")
        for slot in (0, 1):
            for i in np.flatnonzero((v["handle"][:, slot] == k) & (v["weight"][:, slot] > 0)):
                group.add([int(i)], v["weight"][i, slot] / 255, "ADD")
    return ob


def problems(ob):
    """Blender's own opinion: open or doubled edges, faces that disagree with their neighbours, wrong side out."""
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if f.material_index], context="FACES")
    bad = sum(not e.is_manifold or not e.is_contiguous for e in bm.edges)
    inside_out = bm.calc_volume(signed=True) <= 0
    loose = sum(not v.link_faces for v in bm.verts)
    bm.free()
    return bad, inside_out, loose


def main():
    folder, *jobs = sys.argv[sys.argv.index("--") + 1:]
    folder, failed = Path(folder), False
    for job in jobs:
        name, numbers = job.split("=")
        bpy.ops.wm.read_factory_settings(use_empty=True)
        for number in map(int, numbers.split("+")):
            path = folder / "textures" / f"{number:03d}.png"
            solid, clear = material(f"{number:03d}", path, False), material(f"{number:03d} wings", path, True)
            blobs = [folder / "models" / f"{number:03d}{end}.bin" for end in (".top", "")]
            for k, (v, tris, ranges) in enumerate(level for b in blobs for level in levels(b.read_bytes())):
                ob = add(f"{name} {number:03d} level {(12000, 1200, 600, 300)[k]}", v, tris, ranges, solid, clear, np.array((6.0 * k, 0, 0)))
                bad, inside_out, _ = problems(ob)
                failed |= bool(bad or inside_out)
                print(f"{ob.name}: {len(ob.data.polygons)} faces, {bad} bad edges{', inside out' if inside_out else ''}")
        sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
        sun.data.energy, sun.rotation_euler = 3, (0.5, 0.2, 0)
        bpy.context.scene.collection.objects.link(sun)
        out = folder / "blend" / f"{name}.blend"
        out.parent.mkdir(parents=True, exist_ok=True)
        bpy.context.preferences.filepaths.save_version = 0
        bpy.ops.wm.save_as_mainfile(filepath=str(out), compress=True)
    if failed:
        raise SystemExit(1)


main()
