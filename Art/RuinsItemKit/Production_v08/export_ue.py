import bpy
from pathlib import Path
root=Path(__file__).resolve().parent
dest=root.parents[2]/'Saved/ItemArtFBX'
dest.mkdir(exist_ok=True)
for file in sorted((root/'Items').glob('*/*.blend')):
    bpy.ops.wm.open_mainfile(filepath=str(file),load_ui=False)
    bpy.ops.object.select_all(action='DESELECT')
    objects=[o for o in bpy.context.scene.objects if o.type in ('MESH','CURVE') and not o.hide_render]
    for o in objects:
        o.select_set(True)
    bpy.context.view_layer.objects.active=objects[0]
    bpy.ops.object.convert(target='MESH')
    bpy.ops.object.join()
    bpy.ops.object.transform_apply(location=True,rotation=True,scale=True)
    for m in bpy.data.materials:
        if m.use_nodes:
            bs=m.node_tree.nodes.get('Principled BSDF')
            if bs:
                for link in list(bs.inputs['Base Color'].links):
                    m.node_tree.links.remove(link)
                bs.inputs['Base Color'].default_value=m.diffuse_color
    name='SM_'+file.stem
    bpy.context.object.name=name
    bpy.ops.export_scene.fbx(filepath=str(dest/(name+'.fbx')),use_selection=True,add_leaf_bones=False)
