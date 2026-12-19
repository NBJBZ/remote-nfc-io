import sys
sys.path.insert(0, r"C:\Users\王熠博\AppData\Local\Temp")
import importlib, tb_lib
importlib.reload(tb_lib)
from tb_lib import *
import bmesh
from math import radians

MM = 0.001
sc = bpy.context.scene
bpy.ops.object.select_all(action='SELECT')
bpy.ops.object.delete(use_global=False)
for m in list(bpy.data.meshes):
    bpy.data.meshes.remove(m)


def clean(o):
    me = o.data
    bm = bmesh.new()
    bm.from_mesh(me)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(me)
    bm.free()
    me.update()


def bev_vert(o, w, seg=10):
    me = o.data
    bm = bmesh.new()
    bm.from_mesh(me)
    es = [e for e in bm.edges
          if abs((e.verts[0].co - e.verts[1].co).normalized().z) > 0.9]
    bmesh.ops.bevel(bm, geom=es, offset=w * MM, segments=seg,
                    affect='EDGES', clamp_overlap=True, profile=0.5)
    bm.to_mesh(me)
    bm.free()


def bev_axis(o, axis, w, seg=4):
    me = o.data
    bm = bmesh.new()
    bm.from_mesh(me)
    idx = 'xyz'.index(axis)
    es = [e for e in bm.edges
          if abs((e.verts[0].co - e.verts[1].co).normalized()[idx]) > 0.9]
    bmesh.ops.bevel(bm, geom=es, offset=w * MM, segments=seg,
                    affect='EDGES', clamp_overlap=True, profile=0.5)
    bm.to_mesh(me)
    bm.free()


def cyl(name, x, y, z, r, h, axis='Z'):
    bpy.ops.mesh.primitive_cylinder_add(radius=r * MM, depth=h * MM,
                                        location=(x * MM, y * MM, z * MM), vertices=28)
    o = bpy.context.object
    o.name = name
    if axis == 'Y':
        o.rotation_euler = (radians(90), 0, 0)
    elif axis == 'X':
        o.rotation_euler = (0, radians(90), 0)
    bpy.ops.object.transform_apply(rotation=True)
    return o


# ================= 主体 85 x 50 x 21 =================
body = box('Body', -42.5, 42.5, -25, 25, 0, 21)
bev_vert(body, 8)
bevel(body, 2, 4)

# 内腔：四角 R5.5 与外形同心，底部内棱 R1.5
cav = box('cav_c', -40, 40, -22.5, 22.5, 2.0, 60)
bev_vert(cav, 5.5)
bevel(cav, 1.5, 3)
cut(body, cav)

# 嵌盖框：R6.8，留 1.2 边圈
rim = box('rim_c', -41.2, 41.2, -23.7, 23.7, 18.6, 60)
bev_vert(rim, 6.8)
cut(body, rim)

# Type-C（-X 端面，中心距底 5.45，沿孔轴倒角 R0.8 圆角）
usb = box('usb', -48, -38, 4.8, 14.6, 3.4, 7.5)
bev_axis(usb, 'x', 0.8, 4)
cut(body, usb)

# 指示灯 Ø2（+Y 侧面）
cut(body, cyl('led', -33, 25, 4.6, 1.0, 10, 'Y'))

# 卡扣凹槽（深 0.8，凸筋尖端 22.9 落入，干涉 0.4）
for i, (x1, x2) in ((0, (-13, -3)), (1, (3, 13))):
    for y1, y2 in ((22.5, 23.3), (-23.3, -22.5)):
        cut(body, box('g%d%s' % (i, str(y1)), x1 - 0.6, x2 + 0.6, y1, y2, 16.5, 17.8))
bevel(body, 0.4, 4)
clean(body)
clay(body)

# ================= 挂绳耳 =================
ear = box('Ear', 41, 52, -10, 10, 0, 6)
bev_vert(ear, 4)
cut(ear, cyl('ear_hole', 47, 0, 3, 3, 24))
bevel(ear, 1.2, 4)
clean(ear)
clay(ear)

# 挂绳耳与主体合并成一个物件
bpy.ops.object.select_all(action='DESELECT')
ear.select_set(True)
body.select_set(True)
bpy.context.view_layer.objects.active = body
bpy.ops.object.join()

# ================= 嵌入式盖 =================
lid = box('Lid', -41.1, 41.1, -23.6, 23.6, 18.6, 21)
bev_vert(lid, 6.7)
cut(lid, box('l_notch', 16, 30, -25, -20, 18.2, 21.2))
bevel(lid, 1.0, 4)
clean(lid)
clay(lid)

# 裙边：厚 1.5 的整圈
sk = box('Skirt', -39.7, 39.7, -22.2, 22.2, 16.2, 18.7)
bev_vert(sk, 5.2)
sk_in = box('sk_in', -38.2, 38.2, -20.7, 20.7, 15, 19)
bev_vert(sk_in, 3.7)
cut(sk, sk_in)

# 卡扣舌片：凸筋两端开 1mm 竖缝，让舌片能独立回弹
for y1, y2 in ((20.5, 22.4), (-22.4, -20.5)):
    for x1, x2 in ((-14.4, -13.4), (-2.6, -1.6), (1.6, 2.6), (13.4, 14.4)):
        cut(sk, box('sl%d%s' % (int(x1 * 10), str(y1)),
                    x1, x2, y1, y2, 16.0, 18.0))
clean(sk)
clay(sk)
sk.parent = lid
sk.matrix_parent_inverse = lid.matrix_world.inverted()

# 卡扣凸筋：尖端 22.9（干涉 0.4），坐在弹性舌片上，带 R0.25 导入
for i, (x1, x2) in ((0, (-13, -3)), (1, (3, 13))):
    for j, (y1, y2) in ((0, (22.2, 22.9)), (1, (-22.9, -22.2))):
        b = box('Snap_%d%d' % (i, j), x1, x2, y1, y2, 16.85, 17.65)
        bevel(b, 0.25, 3)
        clean(b)
        clay(b)
        b.parent = lid
        b.matrix_parent_inverse = lid.matrix_world.inverted()

for f, z in ((1, 0.0), (28, 0.045), (52, 0.045), (80, 0.0)):
    lid.location = (0, 0, z)
    lid.keyframe_insert('location', frame=f)
for fc in lid.animation_data.action.fcurves:
    for k in fc.keyframe_points:
        k.interpolation = 'BEZIER'
sc.frame_start, sc.frame_end = 1, 80
sc.frame_set(1)

# 盖 + 裙边 + 卡扣合并成一个物件，便于单独导出
bpy.ops.object.select_all(action='DESELECT')
for n in ('Skirt',) + tuple('Snap_%d%d' % (i, j) for i in (0, 1) for j in (0, 1)):
    o = bpy.data.objects.get(n)
    if o:
        o.select_set(True)
lid.select_set(True)
bpy.context.view_layer.objects.active = lid
bpy.ops.object.join()

# 导出两个 STL（单位 mm）
import os
STL = r'D:\tool-projects\remote-nfc-io\models\nfc-case\stl'
os.makedirs(STL, exist_ok=True)
for fname, obj in (('case_body.stl', body), ('case_lid.stl', lid)):
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    p = os.path.join(STL, fname)
    try:
        bpy.ops.wm.stl_export(filepath=p, export_selected_objects=True,
                              global_scale=1000.0)
    except Exception:
        bpy.ops.export_mesh.stl(filepath=p, use_selection=True, global_scale=1000.0)

# ================= 场景 =================
bpy.ops.mesh.primitive_plane_add(size=2, location=(0, 0, -0.0004))
fl = bpy.context.object
fl.name = 'ShadowCatcher'
fl.is_shadow_catcher = True


def area(name, loc, size, power, tgt=(0, 0, 0.011)):
    bpy.ops.object.light_add(type='AREA', location=loc)
    l = bpy.context.object
    l.name = name
    l.data.size, l.data.energy = size, power
    l.rotation_euler = (Vector(tgt) - l.location).to_track_quat('-Z', 'Y').to_euler()


area('Key', (-0.26, -0.30, 0.34), 0.5, 1.8)
area('Fill', (0.34, -0.22, 0.14), 0.7, 0.65)
area('Rim', (0.05, 0.30, 0.26), 0.4, 0.9)
area('Top', (-0.02, -0.04, 0.28), 0.3, 0.5)

bpy.ops.object.camera_add(location=(-0.19, -0.26, 0.12))
cam = bpy.context.object
cam.name = 'Cam'
cam.data.lens = 70
sc.camera = cam
cam.rotation_euler = (Vector((0, 0, 0.010)) - cam.location).to_track_quat('-Z', 'Y').to_euler()

sc.world = bpy.data.worlds.new('W')
sc.world.use_nodes = True
sc.world.node_tree.nodes['Background'].inputs[0].default_value = (1, 1, 1, 1)
sc.world.node_tree.nodes['Background'].inputs[1].default_value = 0.12

sc.render.engine = 'CYCLES'
sc.cycles.device = 'CPU'
sc.cycles.samples = 64
sc.cycles.use_denoising = True
sc.render.resolution_x = sc.render.resolution_y = 1100
sc.render.film_transparent = True
sc.view_settings.view_transform = 'Standard'
sc.view_settings.look = 'None'

sc.use_nodes = True
nt = sc.node_tree
nt.nodes.clear()
rl = nt.nodes.new('CompositorNodeRLayers')
bg = nt.nodes.new('CompositorNodeRGB')
bg.outputs[0].default_value = (1, 1, 1, 1)
ao = nt.nodes.new('CompositorNodeAlphaOver')
cp = nt.nodes.new('CompositorNodeComposite')
nt.links.new(bg.outputs[0], ao.inputs[1])
nt.links.new(rl.outputs['Image'], ao.inputs[2])
nt.links.new(ao.outputs[0], cp.inputs[0])

bpy.ops.wm.save_as_mainfile(filepath=r'D:\tool-projects\remote-nfc-io\models\nfc-case\nfc-case.blend')
print('BUILT', len(body.data.vertices))
