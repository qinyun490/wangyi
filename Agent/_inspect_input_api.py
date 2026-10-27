import unreal

for name in [
    "InputAction",
    "InputMappingContext",
    "InputActionValueType",
    "InputCoreTypes",
    "Key",
    "InputActionFactory",
    "InputMappingContextFactory",
]:
    unreal.log(f"[RoleBInputAPI] unreal.{name}={hasattr(unreal, name)}")

for class_name in ["InputAction", "InputMappingContext"]:
    cls = getattr(unreal, class_name, None)
    if cls:
        unreal.log(
            f"[RoleBInputAPI] {class_name} methods="
            f"{sorted(name for name in dir(cls) if not name.startswith('_'))}"
        )
