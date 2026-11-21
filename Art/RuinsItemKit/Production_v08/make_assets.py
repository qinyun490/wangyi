"""Blender 4.4 background entry point. Arguments after --: module [item IDs]."""
import importlib
import json
import math
import sys
from pathlib import Path

import bpy
from mathutils import Vector
from bpy_extras.object_utils import world_to_camera_view

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
RESOLUTION = 768
VIEWS = {
    "Front": ((0, -1, 0), (90, 0, 0), (0, 2)),
    "Right": ((1, 0, 0), (90, 0, 90), (1, 2)),
    "Top": ((0, 0, 1), (0, 0, 0), (0, 1)),
}


def mesh_info():
    bpy.context.view_layer.update()
    deps = bpy.context.evaluated_depsgraph_get()
    points = []
    tris = 0
    for obj in bpy.context.scene.objects:
        if obj.type not in {'MESH', 'CURVE', 'SURFACE', 'FONT'} or obj.hide_render:
            continue
        evaluated = obj.evaluated_get(deps)
        mesh = evaluated.to_mesh()
        try:
            points.extend(evaluated.matrix_world @ v.co for v in mesh.vertices)
            mesh.calc_loop_triangles()
            tris += len(mesh.loop_triangles)
        finally:
            evaluated.to_mesh_clear()
    assert points and tris > 12
    assert all(math.isfinite(v) for p in points for v in p)
    low = Vector(tuple(min(p[i] for p in points) for i in range(3)))
    high = Vector(tuple(max(p[i] for p in points) for i in range(3)))
    return points, low, high, tris


def camera(scene, rig, label, direction, center, length, span, angles=None):
    data = bpy.data.cameras.new(label)
    data.type = 'ORTHO'
    data.ortho_scale = span
    data.clip_start = length * 0.005
    data.clip_end = length * 20
    data.display_size = length * .12
    obj = bpy.data.objects.new(label, data)
    rig.objects.link(obj)
    obj.location = center + direction.normalized() * length * 4
    if angles is None:
        obj.rotation_euler = (-direction).to_track_quat('-Z', 'Y').to_euler()
    else:
        obj.rotation_euler = tuple(math.radians(a) for a in angles)
    scene.camera = obj
    bpy.context.view_layer.update()
    return obj


def setup_studio(scene, rig, center, length):
    scene.render.engine = 'CYCLES'
    scene.cycles.samples = 10
    scene.cycles.use_denoising = True
    scene.render.threads_mode = 'FIXED'
    scene.render.threads = 8
    scene.world = bpy.data.worlds.new('Neutral studio')
    scene.world.use_nodes = True
    scene.world.node_tree.nodes['Background'].inputs[0].default_value = (.55, .55, .55, 1)
    scene.world.node_tree.nodes['Background'].inputs[1].default_value = .45
    for name, offset, watts, size in (
        ('Key softbox', (-1.7,-2.6,3.6), 290, 2.8),
        ('Fill softbox', (2.1,-1.5,1.5), 125, 2.3),
        ('Rim softbox', (1.3,2.6,3.1), 235, 2.2)
    ):
        data = bpy.data.lights.new(name, 'AREA')
        data.energy = watts * length * length
        data.shape = 'DISK'
        data.size = size * length
        obj = bpy.data.objects.new(name, data)
        rig.objects.link(obj)
        obj.location = center + Vector(offset) * length
        obj.rotation_euler = (center - obj.location).to_track_quat('-Z', 'Y').to_euler()
    scene.render.resolution_x = scene.render.resolution_y = RESOLUTION
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = 'PNG'
    scene.render.image_settings.color_mode = 'RGBA'
    scene.render.film_transparent = True
    scene.render.use_file_extension = True
    scene.render.pixel_aspect_x = scene.render.pixel_aspect_y = 1
    scene.unit_settings.system = 'METRIC'
    scene.unit_settings.length_unit = 'CENTIMETERS'


def apply_surface_finish():
    """Subtle material-scale colour variation, shared by every viewing direction."""
    for mat in bpy.data.materials:
        if not mat.use_nodes or not mat.users:
            continue
        nodes, links = mat.node_tree.nodes, mat.node_tree.links
        bs = next((n for n in nodes if n.type == 'BSDF_PRINCIPLED'), None)
        if not bs or bs.inputs['Base Color'].is_linked:
            continue
        rough = bs.inputs['Roughness'].default_value
        base = tuple(bs.inputs['Base Color'].default_value)
        grain = nodes.new('ShaderNodeTexNoise')
        grain.label = 'Broad mineral and wear variation'
        grain.inputs['Scale'].default_value = 7.5
        grain.inputs['Detail'].default_value = 3.8
        noise = nodes.new('ShaderNodeValToRGB')
        noise.label = 'Pigment in the surface'
        low, high = noise.color_ramp.elements
        low.position, high.position = .21, .79
        low.color = (*[v*(.67 if rough >= .5 else .80) for v in base[:3]],1)
        high.color = (*[min(1,v*1.06) for v in base[:3]],1)
        links.new(grain.outputs['Fac'],noise.inputs['Fac'])
        links.new(noise.outputs['Color'],bs.inputs['Base Color'])
        if rough >= .48 and not bs.inputs['Normal'].is_linked:
            fine = nodes.new('ShaderNodeTexNoise')
            fine.label = 'Fine surface grain'
            fine.inputs['Scale'].default_value = 62
            fine.inputs['Detail'].default_value = 2.0
            bump = nodes.new('ShaderNodeBump')
            bump.inputs['Strength'].default_value = .16
            bump.inputs['Distance'].default_value = .00027
            links.new(fine.outputs['Fac'],bump.inputs['Height'])
            links.new(bump.outputs['Normal'],bs.inputs['Normal'])


def produce(module, item):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.name = item
    scene.render.fps = 30
    module.build(item)
    apply_surface_finish()
    points, low, high, tris = mesh_info()
    dims = high - low
    center = (low + high) * .5
    offset = Vector((-center.x, -center.y, -low.z))
    for obj in list(scene.objects):
        if obj.parent is None:
            obj.location += offset
    center += offset
    points = [p + offset for p in points]
    length = max(dims)
    span = length * 1.16
    assert min(dims) > 0.0001 and length < 5, (item, dims)
    rig = bpy.data.collections.new('Ortho cameras and studio')
    scene.collection.children.link(rig)
    setup_studio(scene, rig, center, length)
    dest = HERE / 'Items' / item
    dest.mkdir(exist_ok=True, parents=True)
    record = {'id': item, 'name': module.ITEMS[item], 'group': module.__name__,
              'triangles': tris, 'size_cm': [round(x * 100, 3) for x in dims],
              'frame_cm': round(span * 100, 5), 'resolution': RESOLUTION,
              'surface_pass': 2, 'views': {}}
    cams = {}
    for label, (axis, angles, plane) in VIEWS.items():
        cam = camera(scene, rig, label, Vector(axis), center, length, span, angles)
        cams[label] = cam
        # Check axis extent and pixel pitch using the actual evaluated camera.
        for idx, dim_axis in enumerate(plane):
            a = world_to_camera_view(scene, cam, center)
            b = world_to_camera_view(scene, cam, center + Vector(tuple(
                dims[dim_axis] if i == dim_axis else 0 for i in range(3))))
            assert abs((b[idx]-a[idx]) * span - dims[dim_axis]) < max(1e-6,length*1e-5)
        record['views'][label] = {'axis_from': axis, 'width_cm': round(dims[plane[0]]*100,3),
                                  'height_cm': round(dims[plane[1]]*100,3)}
    oblique = camera(scene, rig, 'Preview', Vector((1.25,-2.45,1.15)), center,
                     length, length*1.8)
    local = oblique.matrix_world.to_quaternion().inverted()
    margin = max(max(abs((local @ (p - center))[i]) for i in (0,1)) for p in points)
    oblique.data.ortho_scale = margin*2.24
    cams['Preview'] = oblique
    for label, cam in cams.items():
        scene.camera = cam
        scene.render.filepath = str(dest / (label+'.png'))
        bpy.ops.render.render(write_still=True)
    scene.camera = cams['Front']
    scene.render.filepath = '//Front.png'
    for obj in rig.objects:
        obj.hide_set(True)
    bpy.ops.object.select_all(action='DESELECT')
    for area in bpy.context.screen.areas:
        if area.type == 'VIEW_3D':
            view = area.spaces.active
            view.region_3d.view_perspective = 'ORTHO'
            view.region_3d.view_rotation = oblique.matrix_world.to_quaternion()
            view.region_3d.view_location = center
            view.region_3d.view_distance = length*1.9
            view.clip_start = .001
            view.overlay.show_floor = False
            view.overlay.show_axis_x = view.overlay.show_axis_y = False
            view.shading.color_type = 'MATERIAL'
    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.wm.save_as_mainfile(filepath=str(dest/(item+'.blend')), compress=True)
    (dest/'dimensions.json').write_text(json.dumps(record, ensure_ascii=False, indent=2), 'utf8')
    print('DELIVERED', item, tris, flush=True)


args = sys.argv[sys.argv.index('--')+1:]
module = importlib.import_module(args[0])
for item_id in args[1:] or module.ITEMS:
    produce(module, item_id)
