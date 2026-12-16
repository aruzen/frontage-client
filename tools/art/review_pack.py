"""Validate the selected artwork and build a contact sheet for visual inspection."""
import argparse
import hashlib
import json
from pathlib import Path
import sys

from PIL import Image, ImageDraw, ImageFont, ImageOps, ImageStat
sys.path.insert(0, str(Path(__file__).resolve().parent))
from generate_pack import PACKS, ROOT, load_pack, specifications


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--pack", choices=PACKS, default="sample")
    parser.add_argument("--out", type=Path)
    args = parser.parse_args()
    if args.out is None:
        filename = "contact-sheet.png" if args.pack == "sample" else "main-game-contact-sheet.png"
        args.out = ROOT / "build/art" / filename
    catalogue = json.loads((ROOT / "resource/image/generated/catalogue.json").read_text(encoding="utf-8"))["assets"]
    expected = list(specifications(load_pack(args.pack)))
    missing = {item["key"] for item in expected} - catalogue.keys()
    if missing:
        raise ValueError("Missing selected artwork: " + ", ".join(sorted(missing)))
    font = ImageFont.truetype("C:/Windows/Fonts/segoeui.ttf", 15)
    sheet = Image.new("RGB", (1140, ((len(expected) + 5) // 6) * 224), (23, 36, 40))
    draw = ImageDraw.Draw(sheet)
    hashes, entries = set(), []
    for index, item in enumerate(expected):
        path = ROOT / "resource" / catalogue[item["key"]]
        metadata = json.loads(path.with_suffix(".json").read_text(encoding="utf-8"))
        checksum = hashlib.sha256(path.read_bytes()).hexdigest()
        if checksum != metadata["sha256"] or checksum in hashes:
            raise ValueError(f"Changed or duplicate artwork: {path}")
        hashes.add(checksum)
        with Image.open(path) as image:
            if "workflow" not in image.info or "prompt" not in image.info:
                raise ValueError(f"PNG lacks generation workflow metadata: {path}")
            rgb = image.convert("RGB")
            variation = sum(ImageStat.Stat(rgb).stddev) / 3
            if variation < 8:
                raise ValueError(f"Artwork appears blank: {path}")
            thumbnail = ImageOps.contain(rgb, (174, 178), Image.Resampling.LANCZOS)
            left = (index % 6) * 190
            top = (index // 6) * 224
            sheet.paste(thumbnail, (left + (190 - thumbnail.width) // 2, top + 8 + (178 - thumbnail.height) // 2))
            draw.text((left + 8, top + 192), item["key"], font=font, fill=(234, 199, 131))
            entries.append({"key": item["key"], "path": str(path), "size": list(image.size), "sha256": checksum,
                "variation": round(variation, 2), "elapsed_seconds": metadata["elapsed_seconds"]})
    args.out.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(args.out)
    leaders = sum(item["key"].startswith("card.leader_") or item["key"] == "card.boss" for item in entries)
    cards = sum(item["key"].startswith("card.") and item["key"] != "card.core" for item in entries) - leaders
    summary = {"assets": len(entries), "cards": cards, "leaders": leaders,
        "total_generation_seconds": round(sum(item["elapsed_seconds"] for item in entries), 2), "files": entries}
    args.out.with_suffix(".json").write_text(json.dumps(summary, ensure_ascii=False, indent=2), encoding="utf-8")
    print(f"Verified {summary['assets']} unique PNGs, {summary['cards']} card images; contact sheet: {args.out}")


if __name__ == "__main__":
    main()
