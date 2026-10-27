import unreal


def log(message):
    unreal.log(f"[RoleBInspect] {message}")


world = unreal.EditorLevelLibrary.get_editor_world()
log(f"World={world.get_path_name()}")

for actor in unreal.EditorLevelLibrary.get_all_level_actors():
    location = actor.get_actor_location()
    log(
        f"Actor={actor.get_actor_label()} Class={actor.get_class().get_name()} "
        f"Location=({location.x:.1f},{location.y:.1f},{location.z:.1f})"
    )
    for component in actor.get_components_by_class(unreal.StaticMeshComponent):
        mesh = component.get_editor_property("static_mesh")
        log(
            f"  StaticMeshComponent={component.get_name()} "
            f"Mesh={mesh.get_path_name() if mesh else 'None'}"
        )

for actor in unreal.EditorLevelLibrary.get_all_level_actors():
    if isinstance(actor, unreal.DirectionalLight):
        log(
            "DirectionalLight "
            f"rotation={actor.get_actor_rotation()} "
            f"intensity={actor.light_component.get_editor_property('intensity')}"
        )
    elif isinstance(actor, unreal.SkyLight):
        log(
            "SkyLight "
            f"intensity={actor.light_component.get_editor_property('intensity')} "
            f"realtime={actor.get_editor_property('real_time_capture')}"
        )
