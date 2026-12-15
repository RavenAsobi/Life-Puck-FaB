"""Fetch the existing catalog's official card scans; crop recipes are explicit.

Source scans are cached under .pio/fab-art/source. Only artwork JPEGs and their
provenance manifest belong in data/. No card rules or frames are embedded.
"""
import argparse
import concurrent.futures
import hashlib
import json
from pathlib import Path
import re
import time
from urllib.request import Request, urlopen

ROOT = Path(__file__).resolve().parents[1]
CACHE = ROOT / ".pio/fab-art/source"
ASSETS = ROOT / "data/tokens"
CARD_INDEX = {}


def get(url):
    for attempt in range(3):
        try:
            with urlopen(Request(url, headers={"User-Agent": "LifePuck-artwork-preparation/1.0"}), timeout=40) as response:
                return response.read()
        except Exception:
            if attempt == 2:
                raise
            time.sleep(1 + attempt)


def fetch(entry):
    key, name = entry
    slug = re.sub(r"[^a-z0-9 -]", "", name.lower()).replace(" ", "-")
    page = f"https://cards.fabtcg.com/card/{slug}/"
    metadata = CACHE / (key + ".json")
    if metadata.exists():
        record = json.loads(metadata.read_text())
        if (CACHE / record["source_file"]).exists():
            for printing in CARD_INDEX[name]["printings"]:
                if printing.get("image_url") == record["image"]:
                    record["artists"] = printing.get("artists", [])
                    record["printing"] = printing["id"]
                    break
            return record
    card = CARD_INDEX[name]
    printings = sorted((p for p in card["printings"] if p.get("image_url")),
                       key=lambda p: (p.get("foiling") != "S", bool(p.get("art_variations"))))
    if not printings:
        raise RuntimeError(f"No publisher image for {name}")
    last_error = None
    for printing in printings:
        url = printing["image_url"]
        if not url.startswith("https://legendstory-production-s3-public.s3.amazonaws.com/media/cards/"):
            continue
        try:
            original = get(url)
            break
        except Exception as error:
            last_error = error
    else:
        raise RuntimeError(f"No reachable official scan for {name}: {last_error}")
    filename = key + ".webp"
    (CACHE / filename).write_bytes(original)
    record = {"id": key, "name": name, "page": page, "image": url,
              "source_file": filename, "source_sha256": hashlib.sha256(original).hexdigest(),
              "artists": printing.get("artists", []), "printing": printing["id"]}
    metadata.write_text(json.dumps(record, indent=2) + "\n")
    return record


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--fetch-only", action="store_true")
    args = parser.parse_args()
    CACHE.mkdir(parents=True, exist_ok=True)
    index = CACHE.parent / "card.json"
    if not index.exists():
        index.write_bytes(get("https://raw.githubusercontent.com/the-fab-cube/flesh-and-blood-cards/b12186694cf58738f03c525fa3f1f814df61d21e/json/english/card.json"))
    CARD_INDEX.update({c["name"]: c for c in json.loads(index.read_text(encoding="utf-8")) if "Token" in c["types"]})
    manifest = ROOT / "data/token-art-manifest.json"
    existing = json.loads(manifest.read_text(encoding="utf-8")) if manifest.exists() else []
    imported = [record for record in existing if record.get("origin")]
    protected = {record["id"] for record in imported if not record.get("variant")}
    entries = re.findall(r'\{0x([0-9A-F]{8})u, "([^"]+)"', (ROOT / "src/fab/fab_catalog.cpp").read_text())
    entries = [(key, name) for key, name in entries if name in CARD_INDEX and key not in protected]
    with concurrent.futures.ThreadPoolExecutor(max_workers=5) as pool:
        records = list(pool.map(fetch, entries))
    (CACHE.parent / "sources.json").write_text(json.dumps(records, indent=2) + "\n")
    print(f"Fetched {len(records)} official card scans", flush=True)
    if args.fetch_only:
        return
    from PIL import Image, ImageOps, ImageDraw
    recipes = json.loads((ROOT / "tools/token_art_crops.json").read_text())
    ASSETS.mkdir(parents=True, exist_ok=True)
    sheet = Image.new("RGB", (7 * 180, ((len(records) + 6) // 7) * 210), "#111214")
    draw = ImageDraw.Draw(sheet)
    for i, record in enumerate(records):
        with Image.open(CACHE / record["source_file"]) as scan:
            normalized = recipes.get(record["id"], recipes["default"])
            box = tuple(round(value * (scan.width if j % 2 == 0 else scan.height)) for j, value in enumerate(normalized))
            art = ImageOps.fit(scan.convert("RGB").crop(box), (360, 360), method=Image.Resampling.LANCZOS)
        target = ASSETS / (record["id"] + ".jpg")
        art.save(target, "JPEG", quality=88, optimize=True, progressive=False, subsampling=0)
        record.update(crop_box=box, size=target.stat().st_size,
                      artwork_sha256=hashlib.sha256(target.read_bytes()).hexdigest())
        x, y = i % 7 * 180, i // 7 * 210
        sheet.paste(art.resize((176, 176)), (x + 2, y))
        draw.text((x + 3, y + 178), record["name"][:25], fill="white")
        draw.text((x + 3, y + 193), record["id"], fill="#C9A66C")
    all_records = sorted(records + imported, key=lambda r: (r["name"].casefold(), r.get("variant", 0)))
    manifest.write_text(json.dumps(all_records, indent=2) + "\n", encoding="utf-8")
    sheet.save(ROOT / ".pio/fab-art/contact-sheet.jpg", quality=95)
    print(f"Prepared {len(records)} artwork-only JPEGs; {sum(r['size'] for r in records):,} bytes")


if __name__ == "__main__":
    main()
