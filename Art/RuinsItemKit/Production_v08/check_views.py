"""Audit physical silhouette sizes in exported PNGs. Run with the system Python + Pillow."""
import argparse
import ast
import json
import math
from pathlib import Path

from PIL import Image


HERE = Path(__file__).resolve().parent
PLANES = {
    "Front": ((0, -1, 0), (0, 2)),
    "Right": ((1, 0, 0), (1, 2)),
    "Top": ((0, 0, 1), (0, 1)),
}
# A one-eighth-covered pixel still records the physical tip of chipped edges
# seen edge-on. A half-coverage test alone can erase several pixels of an
# acute bevel; all three views therefore use this same fixed coverage cutoff.
COVERAGE = 32
TOLERANCE_PX = 3.0


def catalogue():
    ids = {}
    for path in sorted(HERE.glob("*_shapes.py")):
        tree = ast.parse(path.read_text("utf8"))
        for node in tree.body:
            if isinstance(node, ast.Assign) and any(isinstance(t, ast.Name) and t.id == "ITEMS" for t in node.targets):
                for item in ast.literal_eval(node.value):
                    if item in ids:
                        raise ValueError(f"Duplicate catalogue ID {item}")
                    ids[item] = path.stem
                break
    return ids


def read_bounds(path, size):
    with Image.open(path) as image:
        if image.format != "PNG" or image.mode != "RGBA" or image.size != (size, size):
            raise ValueError(f"{path.name}: expected {size}x{size} RGBA PNG")
        alpha = image.getchannel("A")
        if alpha.getextrema() != (0, 255):
            raise ValueError(f"{path.name}: missing transparent background or opaque material")
        all_pixels = alpha.getbbox()
        if min(all_pixels[:2]) == 0 or max(all_pixels[2:]) == size:
            raise ValueError(f"{path.name}: silhouette reaches image edge")
        box = alpha.point([0] * COVERAGE + [255] * (256 - COVERAGE)).getbbox()
        if not box:
            raise ValueError(f"{path.name}: empty dominant silhouette")
        return box


def audit(path, expected_group):
    meta = json.loads((path / "dimensions.json").read_text("utf8"))
    if meta["id"] != path.name or meta["group"] != expected_group:
        raise ValueError("Item identity or group differs from catalogue")
    size, frame, dimensions = meta["resolution"], meta["frame_cm"], meta["size_cm"]
    if (not isinstance(size, int) or size <= 0 or len(dimensions) != 3
            or not all(math.isfinite(v) and v > 0 for v in (*dimensions, frame))
            or max(dimensions) >= frame or meta["triangles"] < 12):
        raise ValueError("Invalid scale, dimensions or geometry statistics")
    blend = path / f"{path.name}.blend"
    with blend.open("rb") as file:
        magic = file.read(16)
    if blend.stat().st_size < 4096 or not magic.startswith((b"BLENDER", b"\x28\xb5\x2f\xfd", b"\x1f\x8b")):
        raise ValueError("Missing or invalid Blender container")
    if set(meta["views"]) != set(PLANES):
        raise ValueError("Camera labels differ from front/right/top")
    bounds = {}
    physical_error = 0
    for view, (axis, (w, h)) in PLANES.items():
        record = meta["views"][view]
        if (tuple(record["axis_from"]) != axis
                or (record["width_cm"], record["height_cm"]) != (dimensions[w], dimensions[h])):
            raise ValueError(f"{view}: direction or plane differs from orthographic convention")
        x0,y0,x1,y1 = read_bounds(path / (view + ".png"), size)
        bounds[view] = (x0,y0,x1,y1)
        physical_error = max(physical_error,abs(x1-x0-size*dimensions[w]/frame),abs(y1-y0-size*dimensions[h]/frame))
    read_bounds(path / "Preview.png", size)
    # Compare the low+high limits as well as the span. Top image rows run from
    # +Y to -Y, exactly opposite to pixels along the Right view's horizontal axis.
    f,r,t = (bounds[name] for name in ("Front", "Right", "Top"))
    shared_planes = [((f[0],f[2]),(t[0],t[2])), ((f[1],f[3]),(r[1],r[3])),
                     ((r[0],r[2]),(size-t[3],size-t[1]))]
    axis_error = max(max(abs(a-c),abs(b-d),abs((b-a)-(d-c))) for (a,b),(c,d) in shared_planes)
    return {"axis_error_px": axis_error, "physical_error_px": round(physical_error,3),
            "ok": axis_error <= TOLERANCE_PX and physical_error <= TOLERANCE_PX}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--ready-only", action="store_true", help="Audit finished items while rendering is in progress")
    parser.add_argument("--report", type=Path, default=HERE / "QA.json")
    args = parser.parse_args()
    pending, errors, results = [], {}, {}
    expected = catalogue()
    for item,group in expected.items():
        path = HERE / "Items" / item
        if not (path / "dimensions.json").is_file():
            pending.append(item)
            continue
        try:
            result = audit(path, group)
            results[item] = result
            if not result["ok"]:
                errors[item] = f"Silhouette exceeded {TOLERANCE_PX:g}px tolerance"
        except (OSError, ValueError, KeyError, TypeError) as exc:
            errors[item] = str(exc)
    report = {"expected": len(expected), "checked": len(expected)-len(pending),
              "passed": len(expected)-len(pending)-len(errors),
              "alpha_coverage": COVERAGE, "tolerance_px": TOLERANCE_PX,
              "pending": pending, "errors": errors, "measurements": results}
    args.report.write_text(json.dumps(report, indent=2, ensure_ascii=False)+"\n", "utf8")
    print(f"{report['passed']}/{report['checked']} measured items passed. Pending: {len(pending)}.")
    for item, error in errors.items():
        print(item, error, results.get(item, ""))
    return 1 if errors or pending and not args.ready_only else 0


if __name__ == "__main__":
    raise SystemExit(main())
