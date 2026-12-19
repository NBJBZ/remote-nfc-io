# 壁挂抽纸盒 · 白模参数化建模 + 白底渲染
import bpy, bmesh, os
from math import radians
from mathutils import Vector

ROOT = r"D:\tool-projects\remote-nfc-io\models\tissue-box"
REND = os.path.join(ROOT, "renders")
os.makedirs(REND, exist_ok=True)
MM = 0.001
CAM_TARGET = (0, 0, 0.105)

bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene


# ---------------- 基础工具 ----------------
def box(name, x0, x1, y0, y1, z0, z1):
    bpy.ops.object.select_all(action='DESELECT')
    bpy.ops.mesh.primitive_cube_add(size=2, location=(
        (x0 + x1) * .5 * MM, (y0 + y1) * .5 * MM, (z0 + z1) * .5 * MM))
    o = bpy.context.object
    o.name = name
    o.scale = ((x1 - x0) * .5 * MM, (y1 - y0) * .5 * MM, (z1 - z0) * .5 * MM)
    bpy.ops.object.transform_apply(location=True, rotation=False, scale=True)
    return o


def bevel(o, w, seg):
    bpy.context.view_layer.objects.active = o
    m = o.modifiers.new("bev", "BEVEL")
    m.width, m.segments = w * MM, seg
    m.limit_method, m.angle_limit = 'ANGLE', radians(30)
    bpy.ops.object.modifier_apply(modifier=m.name)


def cut(target, tool):
    bpy.context.view_layer.objects.active = target
    m = target.modifiers.new("cut", "BOOLEAN")
    m.operation, m.solver, m.object = 'DIFFERENCE', 'EXACT', tool
    bpy.ops.object.modifier_apply(modifier=m.name)
    bpy.data.objects.remove(tool, do_unlink=True)


def smooth(o, ang=32):
    me = o.data
    bm = bmesh.new()
    bm.from_mesh(me)
    for f in bm.faces:
        f.smooth = True
    for e in bm.edges:
        e.smooth = not (len(e.link_faces) == 2 and e.calc_face_angle(0) > radians(ang))
    bm.to_mesh(me)
    bm.free()


def look_at(o, target):
    d = Vector(target) - o.location
    o.rotation_euler = d.to_track_quat('-Z', 'Y').to_euler()


# ---------------- 壳体 ----------------
# 可 FDM 打印：118(W) x 96(D) x 212(H)，壁厚 2.4（0.4 喷嘴 6 线）
body = box("Shell", -59, 59, -48, 48, 0, 212)
bevel(body, 4, 4)
cut(body, box("c_chamber", -56.6, 56.6, -45.6, 16.4, 2.4, 320))  # 纸仓 113.2x62x209.6 顶开
cut(body, box("c_slot",    -56.6, 70, 18.8, 48, 2.4, 209.6))     # 暗格区：右侧+背部全开
cut(body, box("c_slit",     -6, 6, -70, -40, 46, 166))           # 正面竖直出纸缝 12x120
bevel(body, 0.5, 2)

# 顶面挂耳（单孔，背面保持全平）
tab = box("HangTab", -22, 22, 38, 48, 210, 234)
cut(tab, box("h_hole", -4.5, 4.5, 34, 52, 220, 229))             # Ø9 挂孔
bevel(tab, 1.2, 3)

# 暗格抽屉：右侧抽出，背板即外壳背板（NFC 只隔 2.4 一层）
drawer = box("Drawer", -56.6, 60.4, 18.8, 48, 2.4, 209.6)
cut(drawer, box("d_in", -54.2, 62, 21.2, 45.6, 4.8, 207.2))
bevel(drawer, 0.8, 2)

# 右侧拉手凸片
pull = box("Pull", 58, 67.5, 22, 44, 2, 16)
bevel(pull, 1.5, 3)
pull.parent = drawer

# 模块压紧凸台（贴背板内侧）
bosses = []
for i, (bx, bz) in enumerate([(-30, 60), (30, 60), (-30, 160), (30, 160)]):
    b = box(f"Boss_{i}", bx - 4, bx + 4, 44.4, 45.6, bz - 4, bz + 4)
    bevel(b, 0.6, 2)
    b.parent = drawer
    bosses.append(b)

PARTS = [body, tab, drawer, pull] + bosses

# ---------------- 材质 ----------------
mat = bpy.data.materials.new("Clay_White")
mat.use_nodes = True
bsdf = mat.node_tree.nodes["Principled BSDF"]
bsdf.inputs["Base Color"].default_value = (0.82, 0.82, 0.82, 1)
bsdf.inputs["Roughness"].default_value = 0.5
for o in PARTS:
    o.data.materials.append(mat)
    smooth(o)


def group(objs, name):
    c = bpy.data.collections.new(name)
    sc.collection.children.link(c)
    for o in objs:
        for old in list(o.users_collection):
            old.objects.unlink(o)
        c.objects.link(o)
    return c


coll_full = group(PARTS, "Full")
coll_mount = group([], "Mount")  # 占位，保持结构清晰

# ---------------- 剖切副本 ----------------
sec_objs = []
for o in PARTS:
    n = o.copy()
    n.data = o.data.copy()
    n.name = o.name + "_sec"
    sc.collection.objects.link(n)
    sec_objs.append(n)

half = box("c_half", -400, 0, -400, 400, -100, 400)
for o in sec_objs:
    cut(o, half.copy())
    o.data.materials.clear()
    o.data.materials.append(mat)
bpy.data.objects.remove(half, do_unlink=True)
coll_sec = group(sec_objs, "Section")
coll_sec.hide_render = True

# ---------------- 场景 / 相机 / 灯光 ----------------
bpy.ops.mesh.primitive_plane_add(size=3, location=(0, 0, -0.0004))
floor = bpy.context.object
floor.name = "ShadowCatcher"
floor.is_shadow_catcher = True


def area(name, loc, size, power):
    bpy.ops.object.light_add(type='AREA', location=loc)
    l = bpy.context.object
    l.name = name
    l.data.size, l.data.energy = size, power
    look_at(l, CAM_TARGET)
    return l


area("Key", (-0.55, -0.62, 0.78), 0.8, 10)
area("Fill", (0.75, -0.45, 0.34), 1.1, 3.2)
area("Rim", (0.10, 0.75, 0.62), 0.6, 4.5)

bpy.ops.object.camera_add(location=(-0.34, -0.50, 0.30))
cam = bpy.context.object
cam.data.lens = 65
sc.camera = cam

world = bpy.data.worlds.new("W")
sc.world = world
world.use_nodes = True
world.node_tree.nodes["Background"].inputs[0].default_value = (1, 1, 1, 1)
world.node_tree.nodes["Background"].inputs[1].default_value = 0.12

QUICK = bool(os.environ.get("TISSUE_QUICK"))

# ---------------- 渲染设置 ----------------
sc.render.engine = 'CYCLES'
sc.cycles.device = 'CPU'
sc.cycles.samples = 32 if QUICK else 128
sc.cycles.use_adaptive_sampling = True
sc.cycles.adaptive_threshold = 0.02
sc.cycles.use_denoising = True
sc.cycles.max_bounces = 6
sc.render.resolution_x = sc.render.resolution_y = 720 if QUICK else 1200
sc.render.resolution_percentage = 100
sc.render.film_transparent = True
sc.render.image_settings.file_format = 'PNG'
sc.render.image_settings.color_mode = 'RGBA'
sc.view_settings.view_transform = 'Standard'
sc.view_settings.look = 'None'

sc.use_nodes = True
nt = sc.node_tree
nt.nodes.clear()
rl = nt.nodes.new("CompositorNodeRLayers")
bg = nt.nodes.new("CompositorNodeRGB")
bg.outputs[0].default_value = (1, 1, 1, 1)
ao = nt.nodes.new("CompositorNodeAlphaOver")
cp = nt.nodes.new("CompositorNodeComposite")
nt.links.new(bg.outputs[0], ao.inputs[1])
nt.links.new(rl.outputs["Image"], ao.inputs[2])
nt.links.new(ao.outputs[0], cp.inputs[0])

# ---------------- 开合动画：抽屉向右抽出 ----------------
for f, x in ((1, 0.0), (36, 0.08), (60, 0.08), (96, 0.0)):
    drawer.location = (x, 0, 0)
    drawer.keyframe_insert("location", frame=f)
for fc in drawer.animation_data.action.fcurves:
    for k in fc.keyframe_points:
        k.interpolation = 'BEZIER'
sc.frame_start, sc.frame_end = 1, 96
sc.frame_set(1)

bpy.ops.wm.save_as_mainfile(filepath=os.path.join(ROOT, "tissue-box.blend"))


# ---------------- 渲染各视角 ----------------
def shoot(name, loc, target=CAM_TARGET, ortho=None, res=None):
    coll_sec.hide_render = not name.startswith("section")
    cam.location = loc
    look_at(cam, target)
    cam.data.type = 'ORTHO' if ortho else 'PERSP'
    if ortho:
        cam.data.ortho_scale = ortho
    r = res or (720 if QUICK else 1200)
    sc.render.resolution_x = sc.render.resolution_y = r
    sc.render.filepath = os.path.join(REND, name + ".png")
    bpy.ops.render.render(write_still=True)


shoot("01_hero", (-0.34, -0.50, 0.30))
if not QUICK:
    shoot("02_section", (-0.34, -0.50, 0.30))
    shoot("03_back", (0.32, 0.46, 0.30))
    shoot("04_front", (0, -0.90, 0.11), ortho=0.30)
    shoot("05_top", (-0.06, -0.24, 0.66), target=(0, 0, 0.13))
print("DONE")
