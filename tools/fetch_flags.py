#!/usr/bin/env python3
"""Download the flag of every language of Configuration Mode from Wikimedia Commons and rasterise it; never needed by the game.

Usage: python3 -I tools/fetch_flags.py OUTDIR [CACHEDIR]
For each language code writes OUTDIR/CODE.png (fitted into 160 x 96, transparent margins) and OUTDIR/CREDITS.md (source page, author,
licence as reported by Commons). A file that cannot be fetched falls back to the flag of India and says so in the credits.
Needs network access and inkscape. SVGs are cached in CACHEDIR (default /tmp/flag-cache).
"""
import json, subprocess, sys, urllib.parse, urllib.request
from pathlib import Path

W, H = 160, 96
# language code -> Commons file title (without "File:")
FLAGS = {
    "en-US": "Flag_of_the_United_States.svg", "en-GB": "Flag_of_the_United_Kingdom_(1-2).svg", "de": "Flag_of_Germany.svg",
    "fr": "Flag_of_France.svg", "it": "Flag_of_Italy.svg", "es": "Flag_of_Spain.svg", "es-MX": "Flag_of_Mexico.svg",
    "pt": "Flag_of_Portugal.svg", "pt-BR": "Flag_of_Brazil.svg", "ro": "Flag_of_Romania.svg", "tr": "Flag_of_Turkey.svg",
    "ru": "Flag_of_Russia.svg", "ka": "Flag_of_Georgia.svg", "ja": "Flag_of_Japan.svg", "ko": "Flag_of_South_Korea.svg",
    "zh": "Flag_of_the_People's_Republic_of_China.svg", "yue": "Flag_of_Hong_Kong.svg", "wuu": "Flag_of_the_People's_Republic_of_China.svg",
    "vi": "Flag_of_Vietnam.svg", "hi": "Flag_of_India.svg", "bn": "Flag_of_Bangladesh.svg", "mr": "Flag_of_Maharashtra.svg",
    "ta": "Seal_of_Tamil_Nadu.svg", "te": "Government_Banner_of_Andhra_Pradesh.svg", "pa": "Flag_of_Punjab.svg",
    "ur": "Flag_of_Pakistan.svg", "fa": "Flag_of_Iran.svg", "ar": "Flag_of_Saudi_Arabia.svg", "arz": "Flag_of_Egypt.svg",
    "apc": "Flag_of_Syria_(2025-).svg", "ha": "Flag_of_Niger.svg", "yo": "Flag_of_Nigeria.svg", "jv": "Flag_of_Indonesia.svg",
}
FALLBACK = "Flag_of_India.svg"
API = "https://commons.wikimedia.org/w/api.php"


def api(**params):
    url = API + "?" + urllib.parse.urlencode({**params, "format": "json"})
    req = urllib.request.Request(url, headers={"User-Agent": "todi18n-flag-tool/1.0 (https://github.com/todi18n/TODi18n)"})
    return json.load(urllib.request.urlopen(req, timeout=30))


def info(title):
    data = api(action="query", titles="File:" + title, prop="imageinfo", iiprop="url|extmetadata")
    page = next(iter(data["query"]["pages"].values()))
    if "imageinfo" not in page:
        return None
    ii = page["imageinfo"][0]
    meta = ii.get("extmetadata", {})
    strip = lambda k: __import__("re").sub(r"<[^>]+>", "", meta.get(k, {}).get("value", "")).strip()
    return {"url": ii["url"], "page": ii["descriptionurl"], "license": strip("LicenseShortName"), "artist": strip("Artist"), "restrictions": strip("Restrictions")}


def search(query):
    data = api(action="query", list="search", srsearch=query, srnamespace=6, srlimit=5)
    for hit in data["query"]["search"]:
        if hit["title"].lower().endswith(".svg"):
            return hit["title"][5:].replace(" ", "_")
    return None


def fetch(title, cache):
    path = cache / (title.replace("/", "_"))
    meta = info(title)
    if meta is None:
        return None, None
    if not path.exists():
        req = urllib.request.Request(meta["url"], headers={"User-Agent": "todi18n-flag-tool/1.0 (https://github.com/todi18n/TODi18n)"})
        path.write_bytes(urllib.request.urlopen(req, timeout=60).read())
    return path, meta


def rasterise(svg, png):
    subprocess.run(["inkscape", str(svg), "--export-type=png", f"--export-filename={png}", f"--export-width={W}"], check=True,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    from PIL import Image
    img = Image.open(png).convert("RGBA")
    img.thumbnail((W, H), Image.LANCZOS)
    canvas = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    canvas.paste(img, ((W - img.width) // 2, (H - img.height) // 2), img)
    canvas.save(png)


def main():
    out = Path(sys.argv[1])
    cache = Path(sys.argv[2]) if len(sys.argv) > 2 else Path("/tmp/flag-cache")
    out.mkdir(parents=True, exist_ok=True)
    cache.mkdir(parents=True, exist_ok=True)
    credits = ["# Flag credits", "", "Flags and seals shown on the Configuration Mode film strip, rasterised by `tools/fetch_flags.py` from Wikimedia Commons.",
               "Licence and author as reported by Commons at download time.", "", "| Language | Source page | Licence | Author / note |", "|---|---|---|---|"]
    for code, title in FLAGS.items():
        note = ""
        if title.startswith("SEARCH:"):
            found = search(title[7:])
            title = found or FALLBACK
            if not found:
                note = "no file found, fell back to the flag of India"
        svg, meta = fetch(title, cache)
        if svg is None:
            svg, meta = fetch(FALLBACK, cache)
            note = f"{title} not found on Commons, fell back to the flag of India"
        try:
            rasterise(svg, out / f"{code}.png")
        except Exception as e:
            credits.append(f"| {code} | {meta['page']} | {meta['license']} | RASTERISING FAILED: {e} |")
            continue
        artist = meta["artist"].replace("|", "/")[:120]
        credits.append(f"| {code} | {meta['page']} | {meta['license'] or 'see page'} | {note or artist} {('(' + meta['restrictions'] + ')') if meta['restrictions'] else ''} |")
        print(code, meta["license"], note)
    (out / "CREDITS.md").write_text("\n".join(credits) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
