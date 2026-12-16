"""Generate/resume the curated Frontage pack with a local ComfyUI server."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from comfy_client import generate

ROOT = Path(__file__).resolve().parents[2]
TOOLS = Path(__file__).resolve().parent
PACKS = {"sample": "pack.json", "main-game": "main-game-pack.json"}


def load_pack(name):
    return json.loads((TOOLS / PACKS[name]).read_text(encoding="utf-8"))


def specifications(pack):
    for category, kind in (("portraits", "portrait"), ("icons", "icon"), ("lands", "land"), ("other", None)):
        for asset in pack.get(category, []):
            item = dict(asset)
            item["kind"] = kind or item["kind"]
            item.setdefault("width", pack.get("width", 1024))
            item.setdefault("height", pack.get("height", 1024))
            if category != "other":
                item["file"] = item["key"]
                item["key"] = "card." + item["key"]
            if "prompt_file" in item:
                item["prompt"] = (TOOLS / item["prompt_file"]).read_text(encoding="utf-8").strip()
            else:
                layout = {
                    "portrait": "Square tight head-and-shoulders portrait for a 64-pixel board tile. Crop just below the collarbones. Face occupies about half the image height, entire head visible with a little headroom, shoulders fill bottom corners. No hands, belt or lower body in frame. Face unobstructed. Dark quiet teal backdrop, no scenery or other characters.",
                    "icon": "Square game icon. One centered readable emblem with a strong large silhouette, comfortable padding on all sides. Quiet dark teal backdrop, no scenery or decorative frame. Readable at 64 pixels.",
                    "land": "A single compact landscape viewed from above at a three-quarter angle, like a miniature terrain piece on a dark teal field. Keep one dominant landmark and a clear land silhouette, with space around all edges. It should read at 64 pixels.",
                    "tile": "Square game ground tile viewed directly from above. Seamless repeating texture with evenly distributed details, no focal object.",
                    "scene": "Wide game title background with the composition described below.",
                }[item["kind"]]
                layout = pack.get("layouts", {}).get(item["kind"], layout)
                prefix = "Asset for Frontage, a tactical fantasy board game."
                style = pack["style"]
                if item.get("plain_canvas"):
                    prefix = "An original fantasy illustration."
                    layout = {
                        "icon": "One large isolated spell motif drawn directly on a flat uninterrupted dark teal background. The background extends all the way to every edge. Just the motif and empty background, no enclosing decoration or container.",
                        "tile": "An uninterrupted flat material texture sample, viewed directly from above at very close range. Uniform material fills every edge of the square. No scene, objects, miniature landscape, border or enclosing shape.",
                        "scene": "One continuous full-bleed landscape painting. Scenic artwork fills the entire canvas from edge to edge. This is an illustration, with no screens, application windows, panels, icons or interface elements.",
                    }[item["kind"]]
                    if item["kind"] != "icon":
                        style = "Handcrafted pixel-art illustration with crisp square pixel clusters, a restrained palette of deep teal shadows, muted olive and amber light. Original fantasy scenery. No text, lettering, numbers, logos, watermarks, frames, borders or interface."
                style = item.get("style", style)
                item["prompt"] = f"{prefix} {layout}\n{item['subject']}\n{style}"
            yield item


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--pack", choices=PACKS, default="sample")
    parser.add_argument("--server", default="http://127.0.0.1:8188")
    parser.add_argument("--revision")
    parser.add_argument("--only", nargs="*")
    parser.add_argument("--list", action="store_true")
    args = parser.parse_args()
    pack = load_pack(args.pack)
    revision = args.revision or pack.get("revision", "v1")
    if not re.fullmatch(r"[A-Za-z0-9_-]+", revision):
        parser.error("Revision must be a simple folder name")
    catalogue_path = ROOT / "resource/image/generated/catalogue.json"
    catalogue = json.loads(catalogue_path.read_text(encoding="utf-8")) if catalogue_path.exists() else {"version": 1, "assets": {}}
    selected = set(args.only or [])
    known = set()
    for item in specifications(pack):
        known.update((item["key"], item["file"]))
        if selected and item["key"] not in selected and item["file"] not in selected:
            continue
        if args.list:
            print(f"{item['key']}: seed {item['seed']}, {item['kind']}")
            continue
        asset_revision = args.revision or item.get("revision", revision)
        if not re.fullmatch(r"[A-Za-z0-9_-]+", asset_revision):
            raise ValueError("Asset revision must be a simple folder name")
        relative = f"image/generated/{asset_revision}/{item['file']}.png"
        output = ROOT / "resource" / relative
        metadata_path = output.with_suffix(".json")
        if output.exists() and metadata_path.exists():
            metadata = json.loads(metadata_path.read_text(encoding="utf-8"))
            if metadata["prompt"] != item["prompt"] or metadata["seed"] != item["seed"]:
                raise ValueError(f"Existing artwork has a different prompt/seed: {output}; use a new revision")
            if metadata.get("sha256") and hashlib.sha256(output.read_bytes()).hexdigest() != metadata["sha256"]:
                raise ValueError(f"Artwork has changed since generation: {output}")
            print(f"Keeping verified artwork: {item['key']}", flush=True)
        else:
            metadata = generate(args.server, item["prompt"], item["seed"], item["width"], item["height"],
                output, item["file"])
            metadata["sha256"] = hashlib.sha256(output.read_bytes()).hexdigest()
            metadata["model_license"] = "Apache-2.0"
            metadata_path.write_text(json.dumps(metadata, ensure_ascii=False, indent=2), encoding="utf-8")
        catalogue["assets"][item["key"]] = relative
        catalogue_path.parent.mkdir(parents=True, exist_ok=True)
        temporary = catalogue_path.with_suffix(".json.tmp")
        temporary.write_text(json.dumps(catalogue, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
        temporary.replace(catalogue_path)
    if selected - known:
        parser.error("Unknown assets: " + ", ".join(sorted(selected - known)))


if __name__ == "__main__":
    main()
