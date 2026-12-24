#!/usr/bin/env python3
"""The 3DS HOME Menu's banner: the red beetle crawls on the spot under the logo.

usage: build.py [--out build-assets/banner] [--model build-assets/hd] [--preview]

  art/logo.png, the detailed beetle (tools/hd_models, from the player's disc)  ->  scene.gltf  ->  banner.cgfx
  --preview: also preview.png and preview.gif, drawn here through the HOME Menu's camera

The result holds the game's beetle: like everything made from the disc it stays in build-assets/. The same input gives the
same bytes. Run it through `tools/build_port.sh banner`, which has the right versions of the Python packages.

What a banner may be was found on consoles by the sibling ports (../forsaken/banner/SPEC.md, ../t2k). check() holds to it:
  - The model and its animation are named COMMON; under 512 KB; textures RGB565 or RGBA4, at most 256 wide.
  - Skinned models freeze the console. So each leg is a mesh of its own that a node turns at the hip.
  - The menu turns the whole scene about the vertical axis. What shall stay put needs its node at the origin and a billboard;
    what turns has to sit on the axis.
  - Drawing order is the material's layer. Colours cannot be animated."""
import argparse
import json
import math
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / "third_party/pycgfx"), str(ROOT / "tools/assets")]
import gltflib                                                              # noqa: E402
import main as pycgfx                                                       # noqa: E402
import n2o_detail                                                           # noqa: E402
import n2o_logo                                                             # noqa: E402
import n2o_pack                                                             # noqa: E402
from cgfx import swizzler                                                   # noqa: E402
from cgfx.canm import FloatAnimationCurve, FloatSegment, InterpolationType, QuantizationType, StepLinear64Key      # noqa: E402
from cgfx.mtob import DepthFlag, MTOBFlag                                   # noqa: E402
from cgfx.sobj import BillboardMode                                         # noqa: E402
from cgfx.txob import TextureFormat                                         # noqa: E402

# ---------------------------------------------------------------- the picture. The camera is the menu's: pycgfx/banner-camera.gltf
CAMERA_Y, CAMERA_Z, FIELD, ASPECT = 1.0, 44.786, 0.523599, 400 / 240
# On a New 3DS the menu cut the logo off above 0.16 of the picture (its own bar lies there). The logo was 0.54 high from 0.075;
# a third smaller it is 0.36, from 0.20 to 0.56, which keeps it clear of that and of the beetle. Owner's photo, 2026-12-24.
LOGO_Z, LOGO_WIDE, LOGO_TOP = -7.0, 0.58 * 0.67, 0.20       # depth; of the picture's width; from its top. Behind the beetle
BEETLE = 8                                          # model number: 4 yellow, 8 red, 9 blue
BEETLE_LONG = 17.5                                  # head to tail; the camera sees 40 x 24 there
BEETLE_AT = 0.745                                   # height of its middle in the picture, from the top
LOGO_COLORS = ((255, 112, 0), (255, 0, 34), (66, 0, 134), (0, 198, 226), (255, 250, 226), (255, 246, 0), (45, 0, 100))
YAW, TILT = -52.0, 24.0                             # degrees: seen from its front left, and from above
# ---------------------------------------------------------------- the crawl: 800333E4, as in n2o_core/src/game/view_anim.c
LOOP = 12                                           # steps of 1/60 s for 4096 / 341: one up and down of a foot
LIFT = 32.0                                         # model units up and down
THIRD = (0, 2, 1, 0, 2, 1)                          # of a turn, for the legs k_beetle
LEGS = [f"leg{i}" for i in range(6)]
NODES = ["seat", "body", *LEGS, "logo"]
SIDE = {"beetle": (256, 256), "logo": (256, 128)}
FORMAT = {"beetle": (TextureFormat.RGB565, (31, 63, 31, 255)), "logo": (TextureFormat.RGBA4, (15, 15, 15, 15))}
LIMIT = 512 * 1024


def half_view(z):
    high = (CAMERA_Z - z) * math.tan(FIELD / 2)
    return high * ASPECT, high


def dithered(rgba, levels):
    """Floyd-Steinberg down to the steps the format has. Clear and solid stay clear and solid."""
    a, levels = rgba.astype(np.float64), np.array(levels, np.float64)
    a = np.pad(a, ((0, 1), (1, 1), (0, 0)))
    for y in range(rgba.shape[0]):
        for x in range(1, rgba.shape[1] + 1):
            new = np.clip(np.rint(a[y, x] / 255 * levels), 0, levels) / levels * 255
            error, a[y, x] = a[y, x] - new, new
            a[y, x + 1] += error * 7 / 16
            a[y + 1, x - 1:x + 2] += error * np.array([[3], [5], [1]]) / 16
    return np.clip(np.rint(a[:-1, 1:-1]), 0, 255).astype(np.uint8)


def logo_picture():
    """Flat colours: one of the format's 16 steps for each is better than a pattern of two, and hides the grain of the file."""
    w, h = SIDE["logo"]
    art = n2o_logo.resized(n2o_logo.logo(), w, h)
    clear = art[..., 3] < 8
    solid = art[(art[..., 3] > 250) & (art[..., 2] > 180) & (art[..., 0] < 60)]
    art[clear] = (*np.median(solid[:, :3], 0).astype(np.uint8), 0)
    rgb = art[..., :3].astype(int)
    for flat in LOGO_COLORS:
        art[..., :3][np.abs(rgb - flat).max(-1) < 28] = flat
    return (np.rint(art / 17) * 17).astype(np.uint8)


# ---------------------------------------------------------------- the beetle

VERTEX = np.dtype([("at", "<f4", 3), ("uv", "<f4", 2), ("light", "u1", 4), ("normal", "i1", 4), ("handle", "u1", 2), ("weight", "u1", 2)])


def beetle(folder):
    """(vertices, triangles) of the finest level that every pack has."""
    _, _, levels = n2o_detail.levels_of((folder / f"models/{BEETLE:03d}.bin").read_bytes())
    count, indices, ranges, _ = n2o_pack.MODEL_HEADER.unpack_from(levels[0])
    at = n2o_pack.MODEL_HEADER.size + ranges * n2o_pack.RANGE.size
    vertices = np.frombuffer(levels[0], VERTEX, count, at)
    return vertices, np.frombuffer(levels[0], "<u2", indices, at + count * VERTEX.itemsize).reshape(-1, 3).astype(int)


def painted(folder, v, triangles):
    """The beetle's picture times the light that the model has in its vertices (128: as it is), so that no light is needed."""
    w, h = SIDE["beetle"]
    skin = np.asarray(Image.open(folder / f"textures/{BEETLE:03d}.png").convert("RGB").resize((w, h), Image.Resampling.LANCZOS), np.float64)
    light, seen = np.zeros((h, w, 3)), np.zeros((h, w))
    for t in triangles:
        p, c = v["uv"][t] * (w, h), v["light"][t][:, :3].astype(np.float64)
        low, high = np.maximum(np.floor(p.min(0) - 1.5), 0).astype(int), np.minimum(np.ceil(p.max(0) + 1.5), (w, h)).astype(int)
        area = (p[1, 0] - p[0, 0]) * (p[2, 1] - p[0, 1]) - (p[1, 1] - p[0, 1]) * (p[2, 0] - p[0, 0])
        if abs(area) < 1e-9:
            continue
        y, x = np.mgrid[low[1]:high[1], low[0]:high[0]] + 0.5
        k = [((p[(i + 1) % 3, 0] - x) * (p[(i + 2) % 3, 1] - y) - (p[(i + 1) % 3, 1] - y) * (p[(i + 2) % 3, 0] - x)) / area for i in range(3)]
        far = 1.5 * max(np.ptp(p[:, 0]), np.ptp(p[:, 1])) / abs(area)       # one and a half texels round it, for the filter
        inside = np.minimum.reduce(k) >= -far
        weight = np.where(np.minimum.reduce(k) >= 0, 1.0, 1e-3) * inside
        k = np.clip(np.stack(k, -1), 0, 1)
        colour = (k / k.sum(-1, keepdims=True)) @ c
        light[low[1]:high[1], low[0]:high[0]] += colour * weight[..., None]
        seen[low[1]:high[1], low[0]:high[0]] += weight
    light = np.where(seen[..., None] > 0, light / np.maximum(seen, 1e-9)[..., None], 128)
    return np.dstack([np.clip(skin * light / 128, 0, 255).round(), np.full((h, w), 255)]).astype(np.uint8)


def parts(v, triangles):
    """({name: (vertex numbers, triangles)}, {leg: (hip, foot)}): a triangle goes to the leg that moves any of its corners."""
    handle = np.where(v["weight"][:, 0] > 0, v["handle"][:, 0], 255)
    of = np.array([min(handle[t]) for t in triangles])
    # The rest of a leg has no handle but hangs together with what has one, and with the body only at the hip.
    _, same = np.unique(v["at"].round(3), axis=0, return_inverse=True)
    root = np.arange(same.max() + 1)

    def find(i):
        while root[i] != i:
            i = root[i]
        return i
    for t in triangles:
        a, b, c = (find(same[i]) for i in t)
        root[b] = root[c] = a
        root[a] = a
    piece = np.array([find(same[t[0]]) for t in triangles])
    for leg in range(6):
        pieces = set(piece[of == leg])
        rest = np.isin(piece, list(pieces)) & (of == 255)
        if np.isin(piece, list(pieces)).mean() < 0.2:                       # a piece by itself, not the body
            of[rest] = leg
    out, joints = {}, {}
    for number, name in [(255, "body"), *enumerate(LEGS)]:
        mine = triangles[of == number]
        used, local = np.unique(mine, return_inverse=True)
        out[name] = used, local.reshape(-1, 3)
        if number < 6:
            at, side = v["at"][used], np.sign(v["at"][used][:, 0].mean())
            order = np.argsort(at[:, 0] * side)
            joints[name] = at[order[:6]].mean(0), v["at"][handle == number][np.argsort(-v["weight"][handle == number][:, 0])[:6]].mean(0)
    return out, joints


def angles(hip, foot, leg):
    """What the leg turns by in each step so that its foot goes up and down as in the game."""
    phase = (np.arange(LOOP + 1) / LOOP + THIRD[leg] / 3) * 2 * math.pi
    x, y = foot[0] - hip[0], foot[1] - hip[1]
    turned = np.arctan2(y - LIFT * np.sin(phase), abs(x)) - math.atan2(y, abs(x))
    return turned * np.sign(x)


# ---------------------------------------------------------------- glTF

def turn(axis, degrees):
    half = math.radians(degrees) / 2
    return np.array([*(math.sin(half) * np.eye(3)["xyz".index(axis)]), math.cos(half)])


def times(a, b):
    (ax, ay, az, aw), (bx, by, bz, bw) = a, b
    return np.array([aw * bx + ax * bw + ay * bz - az * by, aw * by - ax * bz + ay * bw + az * bx,
                     aw * bz + ax * by - ay * bx + az * bw, aw * bw - ax * bx - ay * by - az * bz])


def scene(folder):
    """{node: {at, turn, mesh, parent, joint}} and the pictures."""
    v, triangles = beetle(folder)
    pieces, joints = parts(v, triangles)
    low, high = v["at"].min(0), v["at"].max(0)
    scale, middle = BEETLE_LONG / (high[2] - low[2]), (low + high) / 2
    seat = (0.0, CAMERA_Y + (0.5 - BEETLE_AT) * 2 * half_view(0.0)[1], 0.0)
    nodes = {"seat": {"at": seat, "turn": times(turn("x", TILT), turn("y", YAW))}}
    for name, (used, local) in pieces.items():
        pivot = joints[name][0] if name in joints else middle
        normal = v["normal"][used][:, :3].astype(np.float32)
        normal /= np.maximum(np.linalg.norm(normal, axis=1, keepdims=True), 1e-6)
        nodes[name] = {"at": tuple(float(x) for x in (pivot - middle) * scale), "parent": "seat", "picture": "beetle",
                       "mesh": (((v["at"][used] - pivot) * scale).astype(np.float32), normal, v["uv"][used].astype(np.float32), local.astype(np.uint16))}
        if name in joints:
            nodes[name]["angles"] = angles(*joints[name], LEGS.index(name))
    wide, tall = half_view(LOGO_Z)
    w = LOGO_WIDE * 2 * wide
    h = w * n2o_logo.DRAWN[1] / n2o_logo.DRAWN[0]
    top = CAMERA_Y + (0.5 - LOGO_TOP) * 2 * tall
    corners = np.array([[-w / 2, top, LOGO_Z], [w / 2, top, LOGO_Z], [w / 2, top - h, LOGO_Z], [-w / 2, top - h, LOGO_Z]], np.float32)
    nodes["logo"] = {"at": (0.0, 0.0, 0.0), "picture": "logo", "mesh": (corners, np.tile(np.float32([0, 0, 1]), (4, 1)),
                     np.float32([[0, 0], [1, 0], [1, 1], [0, 1]]), np.uint16([[0, 3, 2], [0, 2, 1]]))}
    pictures = {"beetle": painted(folder, v, triangles), "logo": logo_picture()}
    return nodes, pictures | {"beetle": dithered(pictures["beetle"], FORMAT["beetle"][1])}


def write_gltf(nodes, pictures, out):
    data, views, accessors, meshes = bytearray(), [], [], []

    def add(array, kind, what, target=None):
        while len(data) % 4:
            data.append(0)
        raw = np.ascontiguousarray(array).tobytes()
        views.append({"buffer": 0, "byteOffset": len(data), "byteLength": len(raw)} | ({"target": target} if target else {}))
        data.extend(raw)
        flat = array.reshape(array.shape[0], -1)
        accessors.append({"bufferView": len(views) - 1, "componentType": what, "count": len(flat), "type": kind,
                          "min": [float(x) for x in flat.min(0)], "max": [float(x) for x in flat.max(0)]})
        return len(accessors) - 1

    names, made = list(pictures), []
    for name in NODES:
        n = nodes[name]
        node = {"name": name, "translation": list(n["at"])}
        if "turn" in n:
            node["rotation"] = [float(x) for x in n["turn"]]
        if name == "seat":
            node["children"] = [i for i, other in enumerate(NODES) if nodes[other].get("parent") == name]
        if "mesh" in n:
            at, normal, uv, index = n["mesh"]
            node["mesh"] = len(meshes)
            meshes.append({"name": name, "primitives": [{"attributes": {"POSITION": add(at, "VEC3", 5126, 34962), "NORMAL": add(normal, "VEC3", 5126, 34962),
                           "TEXCOORD_0": add(uv, "VEC2", 5126, 34962)}, "indices": add(index.reshape(-1, 1), "SCALAR", 5123, 34963), "material": names.index(n["picture"])}]})
        made.append(node)
    channels, samplers = [], []
    times_of = add(np.float32([[0], [LOOP / 60]]), "SCALAR", 5126)
    for name in LEGS:                       # stand-ins: patch() puts the real curves there
        for path, kind, value in (("translation", "VEC3", nodes[name]["at"]), ("rotation", "VEC4", (0, 0, 0, 1))):
            channels.append({"sampler": len(samplers), "target": {"node": NODES.index(name), "path": path}})
            samplers.append({"input": times_of, "output": add(np.float32([value, value]), kind, 5126), "interpolation": "LINEAR"})
    (out / "scene.bin").write_bytes(data)
    doc = {"asset": {"version": "2.0", "generator": "n2o tools/banner/build.py"}, "scene": 0,
           "scenes": [{"nodes": [i for i, name in enumerate(NODES) if "parent" not in nodes[name]]}], "nodes": made, "meshes": meshes,
           "materials": [{"name": f"{n}_mat", "alphaMode": "BLEND" if n == "logo" else "OPAQUE",
                          "pbrMetallicRoughness": {"baseColorTexture": {"index": i}, "metallicFactor": 0.0, "roughnessFactor": 1.0}} for i, n in enumerate(names)],
           "textures": [{"source": i, "sampler": 0} for i in range(len(names))], "images": [{"name": n, "uri": f"{n}.png"} for n in names],
           "samplers": [{"magFilter": 9729, "minFilter": 9729, "wrapS": 33071, "wrapT": 33071}],
           "buffers": [{"uri": "scene.bin", "byteLength": len(data)}], "bufferViews": views, "accessors": accessors,
           "animations": [{"name": "crawl", "channels": channels, "samplers": samplers}]}
    (out / "scene.gltf").write_text(json.dumps(doc, indent=1))
    return out / "scene.gltf"


# ---------------------------------------------------------------- CGFX

def items(of):
    return list(of.data.contents) if hasattr(getattr(of, "data", None), "contents") else [of[n] for n in of]


def curve(values):
    c, s = FloatAnimationCurve(), FloatSegment()
    c.segments.append(s)
    c.start_frame = s.start_frame = 0.0
    c.end_frame = s.end_frame = float(LOOP)
    s.interpolation, s.quantization = InterpolationType.Linear, QuantizationType.StepLinear64
    s.keys = [StepLinear64Key(float(i), float(x)) for i, x in enumerate(values)]
    return c


def patch(cgfx, nodes):
    """What glTF cannot say."""
    model = cgfx.data.models["COMMON"]
    model.skeleton.bones["logo"].billboard_mode = BillboardMode.YAxial
    for m in items(model.meshes):
        m.mesh_node_name = m.name.split("_")[0]
    for name, layer, flags in (("beetle_mat", 0, DepthFlag.TestEnabled | DepthFlag.MaskEnabled), ("logo_mat", 1, DepthFlag.TestEnabled)):
        m = model.materials[name]
        m.flags = MTOBFlag(0)               # no light: the texture as it is, and the later stages pass it on
        first, *rest = m.fragment_shader.texture_combiners
        first.src_rgb = first.src_alpha = 0x003
        first.combine_rgb = first.combine_alpha = 0
        for c in rest:
            c.src_rgb = c.src_alpha = 0xFFF
            c.combine_rgb = c.combine_alpha = 0
        m.transluscency_kind = layer
        depth = m.fragment_operations.depth_operation
        depth.flags = flags
        depth.commands[0].param |= 1
    crawl = cgfx.data.skeletal_animations["COMMON"]
    for name in LEGS:
        bone = crawl.member_animations_data[name]
        bone.rot_x = bone.rot_y = 0.0
        bone.rot_z = curve(nodes[name]["angles"])
    crawl.frame_size = float(LOOP)
    crawl.looping = True


def check(cgfx, data):
    model, bones = cgfx.data.models["COMMON"], cgfx.data.models["COMMON"].skeleton.bones
    crawl = cgfx.data.skeletal_animations["COMMON"]
    root, *order = list(bones)
    logo, seat = bones["logo"].position, bones["seat"].position
    streams = [a.usage.name for s in items(model.shapes) for a in items(s.vertex_attributes)]
    wrong = {
        "names": list(cgfx.data.models) != ["COMMON"] or list(cgfx.data.skeletal_animations) != ["COMMON"],
        "order of the nodes": order != NODES,
        "parents": any(bones[n].parent.name != ("seat" if n == "body" or n in LEGS else root) for n in NODES),
        "billboards": any(int(bones[n].billboard_mode) != (5 if n == "logo" else 0) for n in list(bones)),
        "the logo is not at the origin": (logo.x, logo.y, logo.z) != (0, 0, 0), "the beetle is off the axis": (seat.x, seat.z) != (0, 0),
        "skinning": any(p.skinning_mode for s in items(model.shapes) for p in items(s.primitive_sets)) or "BoneIndex" in streams or "BoneWeight" in streams,
        "what moves": sorted(crawl.member_animations_data) != LEGS or any(int(crawl.member_animations_data[n].primitive_type) != 5 for n in LEGS),
        "colour animation": bool(list(cgfx.data.material_animations)), "too large": len(data) > LIMIT,
    }
    return [what for what, bad in wrong.items() if bad]


def convert(path, nodes, pictures):
    def texture(cgfx, gltf, number, normal=False):          # pycgfx knows only RGBA4
        name = gltf.model.images[number].name
        if name not in cgfx.data.textures:
            made = swizzler.to_txob(Image.fromarray(pictures[name]).transpose(Image.Transpose.FLIP_TOP_BOTTOM), FORMAT[name][0])
            made.name = name
            cgfx.data.textures.add(name, made)
        return cgfx.data.textures[name]
    pycgfx.gltf_get_texture = texture
    cgfx = pycgfx.convert_gltf(gltflib.GLTF.load(str(path), load_file_resources=True))
    patch(cgfx, nodes)
    data = bytes(pycgfx.write(cgfx))
    return data, check(cgfx, data)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", type=Path, default=ROOT / "build-assets/banner")
    ap.add_argument("--model", type=Path, default=ROOT / "build-assets/hd")
    ap.add_argument("--preview", action="store_true")
    a = ap.parse_args()
    a.out.mkdir(parents=True, exist_ok=True)
    nodes, pictures = scene(a.model)
    for name, picture in pictures.items():
        Image.fromarray(picture).save(a.out / f"{name}.png")
    data, wrong = convert(write_gltf(nodes, pictures, a.out), nodes, pictures)
    if a.preview:
        import preview
        preview.write(nodes, pictures, a.out)
    if wrong:
        print("banner: FAILED:", "; ".join(wrong))
        return 1
    n2o_pack.write_atomic(a.out / "banner.cgfx", data)
    print(f"{a.out / 'banner.cgfx'}: {len(data)} bytes, {sum(len(n['mesh'][3]) for n in nodes.values() if 'mesh' in n)} triangles")
    return 0


if __name__ == "__main__":
    sys.exit(main())
