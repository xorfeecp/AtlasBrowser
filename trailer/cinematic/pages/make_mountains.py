"""Mountain photographs for the demo pages, rendered with Blender Cycles (bpy). python3 make_mountains.py <name> <out.jpg> [w h spp]"""
import bpy, sys, math, time, numpy as np
from scipy.ndimage import zoom, gaussian_filter
name, out = sys.argv[1], sys.argv[2]; W, H, SPP = (int(x) for x in (sys.argv[3:6] if len(sys.argv) > 5 else (1200, 700, 48)))
P = { # sun elevation, sun azimuth offset (deg), sky/fog colour, sun colour, sun strength, sky strength, seed, snow, water, cam height
 "dusk":  dict(el=5, az=38, sky=[(.055,.035,.16),(.30,.15,.42),(.95,.42,.30)], sun=(1,.46,.26), ss=7, seed=4, snow=.40, water=None, fog=.5),
 "dawn":  dict(el=11, az=-42, sky=[(.20,.32,.62),(.62,.66,.84),(1.0,.78,.62)], sun=(1,.80,.60), ss=6, seed=9, snow=.25, water=None, fog=.65),
 "night": dict(el=30, az=62, sky=[(.006,.008,.03),(.018,.02,.075),(.06,.05,.17)], sun=(.55,.6,1), ss=2.6, seed=21, snow=.32, water=None, fog=.35),
 "fjord": dict(el=8, az=48, sky=[(.07,.13,.30),(.35,.42,.62),(.95,.66,.60)], sun=(1,.62,.45), ss=6, seed=14, snow=.42, water=.13, fog=.45),
 "ember": dict(el=2.5, az=14, sky=[(.10,.03,.13),(.55,.13,.20),(1.25,.50,.20)], sun=(1,.36,.14), ss=8, seed=33, snow=.9, water=None, fog=.6)}[name]
rng = np.random.default_rng(P["seed"]); N = 900
def noise(k):
    g = rng.standard_normal((k + 3, k + 3)); return zoom(g, (N + 40) / (k + 3), order=3)[20:20 + N, 20:20 + N]
warp = [gaussian_filter(noise(5), 3) * 26 for _ in range(2)]
yy, xx = np.mgrid[0:N, 0:N].astype(float)
from scipy.ndimage import map_coordinates
h = np.zeros((N, N)); a, w = 1.0, np.ones((N, N)); k = 4
for o in range(8):
    n = 1 - np.abs(noise(k)) * .85; n = np.clip(n, 0, 1) ** (1.15 if o < 2 else 1.7) * w; h += n * a; w = np.clip(n * 1.7, .12, 1); a *= .47; k *= 2
h = map_coordinates(h, [yy + warp[0], xx + warp[1]], order=1, mode="reflect"); h = (h - h.min()) / (h.max() - h.min())
# stream-power style erosion: carve along accumulated flow
for it in range(3):
    order = np.argsort(-h, axis=None); flow = np.ones(N * N); hf = h.ravel()
    pad = np.pad(h, 1, constant_values=9); nb = np.stack([np.roll(np.roll(pad, -dy, 0), -dx, 1)[1:-1, 1:-1] for dy in (-1, 0, 1) for dx in (-1, 0, 1) if dy or dx])
    off = np.array([dy * N + dx for dy in (-1, 0, 1) for dx in (-1, 0, 1) if dy or dx]); to = np.arange(N * N) + off[nb.argmin(0).ravel()]; low = nb.min(0).ravel() < hf
    to = np.clip(to, 0, N * N - 1).tolist(); fl = flow.tolist(); lo = low.tolist()
    for i in order.tolist():
        if lo[i]: fl[to[i]] += fl[i]
    c = np.log1p(np.array(fl).reshape(N, N)); h = h - gaussian_filter(c, .8) * .0085; h = np.maximum(h, gaussian_filter(h, 2) - .012)
h = np.clip((h - np.percentile(h, 2)) / (np.percentile(h, 99.9) - np.percentile(h, 2)), 0, 1.05) ** 1.7
d = np.linspace(0, 1, N)[:, None]; h *= .22 + 1.0 * np.clip(d * 1.9 - .1, 0, 1)              # lower foreground, tall far range
bpy.ops.wm.read_factory_settings(use_empty=True); S = bpy.context.scene
SZ = 40.0; Z = 6.4
v = np.stack([(xx / (N - 1) - .5) * SZ, yy / (N - 1) * SZ, h * Z], -1).reshape(-1, 3).astype("f4")
i = np.arange(N * N).reshape(N, N); q = np.stack([i[:-1, :-1], i[:-1, 1:], i[1:, 1:], i[1:, :-1]], -1).reshape(-1, 4)
me = bpy.data.meshes.new("t"); me.vertices.add(len(v)); me.vertices.foreach_set("co", v.ravel()); me.loops.add(q.size); me.loops.foreach_set("vertex_index", q.ravel().astype("i4"))
me.polygons.add(len(q)); me.polygons.foreach_set("loop_start", np.arange(0, q.size, 4, dtype="i4")); me.polygons.foreach_set("use_smooth", np.ones(len(q), bool)); me.update()
ob = bpy.data.objects.new("t", me); S.collection.objects.link(ob)
m = bpy.data.materials.new("rock"); m.use_nodes = True; nt = m.node_tree; bs = nt.nodes["Principled BSDF"]; L = nt.links.new; new = nt.nodes.new
geo = new("ShaderNodeNewGeometry"); sep = new("ShaderNodeSeparateXYZ"); L(geo.outputs["True Normal"], sep.inputs[0]); pos = new("ShaderNodeSeparateXYZ"); L(geo.outputs["Position"], pos.inputs[0])
nz = new("ShaderNodeTexNoise"); nz.inputs["Scale"].default_value = 2.2; nz.inputs["Detail"].default_value = 12; nz.inputs["Roughness"].default_value = .68; L(geo.outputs["Position"], nz.inputs["Vector"])
def math(op, a, b): 
    n = new("ShaderNodeMath"); n.operation = op
    for k, x in enumerate((a, b)):
        if isinstance(x, (int, float)): n.inputs[k].default_value = x
        else: L(x, n.inputs[k])
    return n.outputs[0]
sn = math("ADD", math("MULTIPLY", math("SUBTRACT", sep.outputs[2], .62), 5.0), math("MULTIPLY", math("SUBTRACT", math("DIVIDE", pos.outputs[2], Z), P["snow"]), 4.5)); sn = math("ADD", sn, math("MULTIPLY", math("SUBTRACT", nz.outputs[0], .5), 3.0))
cl = new("ShaderNodeClamp"); L(sn, cl.inputs[0])
rock = new("ShaderNodeMix"); rock.data_type = "RGBA"; rock.inputs[6].default_value = (.035, .032, .042, 1); rock.inputs[7].default_value = (.15, .13, .135, 1); L(nz.outputs[0], rock.inputs[0])
mx = new("ShaderNodeMix"); mx.data_type = "RGBA"; L(cl.outputs[0], mx.inputs[0]); L(rock.outputs[2], mx.inputs[6]); mx.inputs[7].default_value = (.78, .80, .86, 1); L(mx.outputs[2], bs.inputs["Base Color"]); bs.inputs["Roughness"].default_value = .85
bp = new("ShaderNodeBump"); bp.inputs["Strength"].default_value = .55; bp.inputs["Distance"].default_value = .12; nz2 = new("ShaderNodeTexNoise"); nz2.inputs["Scale"].default_value = 9; nz2.inputs["Detail"].default_value = 10; L(geo.outputs["Position"], nz2.inputs["Vector"]); L(nz2.outputs[0], bp.inputs["Height"]); L(bp.outputs[0], bs.inputs["Normal"])
me.materials.append(m)
import math as M
if P["water"] is not None:
    bpy.ops.mesh.primitive_plane_add(size=120, location=(0, 40, P["water"] * Z)); w_ = bpy.context.object; wm = bpy.data.materials.new("w"); wm.use_nodes = True; b = wm.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (.01, .015, .025, 1); b.inputs["Roughness"].default_value = .06; b.inputs["Metallic"].default_value = .0
    n = wm.node_tree.nodes.new("ShaderNodeTexNoise"); n.inputs["Scale"].default_value = 26; n.inputs["Detail"].default_value = 6; bb = wm.node_tree.nodes.new("ShaderNodeBump"); bb.inputs["Strength"].default_value = .05; bb.inputs["Distance"].default_value = .02
    wm.node_tree.links.new(n.outputs[0], bb.inputs["Height"]); wm.node_tree.links.new(bb.outputs[0], b.inputs["Normal"]); w_.data.materials.append(wm)
# world: vertical gradient plus sun glow
wo = bpy.data.worlds.new("w"); S.world = wo; wo.use_nodes = True; wt = wo.node_tree; bg = wt.nodes["Background"]; tc = wt.nodes.new("ShaderNodeTexCoord"); sx = wt.nodes.new("ShaderNodeSeparateXYZ"); wt.links.new(tc.outputs["Generated"], sx.inputs[0])
rp = wt.nodes.new("ShaderNodeValToRGB"); r = rp.color_ramp; r.elements[0].position = 0.0; r.elements[0].color = (*P["sky"][2], 1); r.elements[1].position = .55; r.elements[1].color = (*P["sky"][0], 1); e = r.elements.new(.16); e.color = (*P["sky"][1], 1); wt.links.new(sx.outputs[2], rp.inputs[0])
el, az = M.radians(P["el"]), M.radians(P["az"]); sd = (M.sin(az) * M.cos(el), M.cos(az) * M.cos(el), M.sin(el))
dot = wt.nodes.new("ShaderNodeVectorMath"); dot.operation = "DOT_PRODUCT"; wt.links.new(tc.outputs["Generated"], dot.inputs[0]); dot.inputs[1].default_value = sd
pw = wt.nodes.new("ShaderNodeMath"); pw.operation = "POWER"; pw.use_clamp = True; wt.links.new(dot.outputs["Value"], pw.inputs[0]); pw.inputs[1].default_value = 60
mg = wt.nodes.new("ShaderNodeMix"); mg.data_type = "RGBA"; mg.blend_type = "ADD"; mg.inputs[7].default_value = (*[c * 1.3 for c in P["sun"]], 1); wt.links.new(pw.outputs[0], mg.inputs[0]); wt.links.new(rp.outputs[0], mg.inputs[6]); wt.links.new(mg.outputs[2], bg.inputs[0])
sl = bpy.data.lights.new("s", "SUN"); sl.energy = P["ss"]; sl.color = P["sun"]; sl.angle = M.radians(1.2); so = bpy.data.objects.new("s", sl); S.collection.objects.link(so)
import mathutils
so.rotation_euler = mathutils.Vector(sd).to_track_quat("Z", "Y").to_euler()
cam = bpy.data.cameras.new("c"); co = bpy.data.objects.new("c", cam); S.collection.objects.link(co); S.camera = co; cam.lens = 38
gz = h[:90, N // 2 - 60:N // 2 + 60].max() * Z; co.location = (0, .4, max(gz + 1.5, (P["water"] or 0) * Z + .9)); co.rotation_euler = (M.radians(90.5), 0, 0)
S.render.engine = "CYCLES"; c = S.cycles; c.device = "CPU"; c.samples = SPP; c.use_denoising = True; c.max_bounces = 4; c.use_adaptive_sampling = True
S.render.resolution_x, S.render.resolution_y = W, H; S.view_settings.view_transform = "Standard"
S.view_layers[0].use_pass_z = True
S.render.image_settings.media_type = "MULTI_LAYER_IMAGE"; S.render.image_settings.file_format = "OPEN_EXR_MULTILAYER"; S.render.filepath = "/tmp/mt_" + name; t = time.time(); bpy.ops.render.render(write_still=True); print("render", time.time() - t)

import OpenEXR
from PIL import Image
f = OpenEXR.File("/tmp/mt_" + name + ".exr"); ch = {k: v.pixels for prt in f.parts for k, v in prt.channels.items()}
rgb = next(v for k, v in ch.items() if "Combined" in k)[..., :3].astype("f4"); z = np.squeeze(next(v for k, v in ch.items() if ".Z" in k or "Depth" in k)).astype("f4")
if z.ndim == 3: z = z[..., 0]
rgb = np.nan_to_num(rgb); sky = z > 1e6
sx_ = .5 + M.tan(az) * cam.lens / 36; gx = np.arange(W) / W
fogc = np.array(P["sky"][1]) * .75 + np.array(P["sky"][2]) * .35 * np.exp(-((gx[:, None] - sx_) / .42) ** 2) * 1.6
fz = (1 - np.exp(-np.clip(z - 3, 0, None) / 40 * P["fog"] * 2.4)) * ~sky; fz = np.clip(fz, 0, .93)
img = rgb * (1 - fz[..., None]) + fogc[None] * fz[..., None]
g = sum(gaussian_filter(np.clip(img, 0, 4), (s_ * H / 700, s_ * H / 700, 0)) * k_ for s_, k_ in ((10, .10), (38, .08))); img = img * .92 + g
img = 1 - np.exp(-img * 1.45); img = np.clip(img, 0, 1) ** (1 / 2.2); img = img * img * (3 - 2 * img) * .35 + img * .65
img += np.random.default_rng(1).normal(0, .008, (H, W, 1)); Image.fromarray((np.clip(img, 0, 1) * 255).astype("u1")).save(out, quality=94)
