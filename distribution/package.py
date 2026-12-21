"""Create v5.2.3 release archives using only repository files and a local companion build."""
from pathlib import Path
import hashlib
import json
import zipfile

root = Path(__file__).resolve().parents[1]
dist = root / "distribution"
theme = root / "gemini-chan-theme"
release = root / "releases"
source = root / "Source"
plugin = json.loads((theme / "plugin.json").read_bytes())
version = plugin["version"]
manifest = json.loads((dist / "manifest.json").read_bytes())
files = ("main.cpp", "bubble.h", "character.h", "controller.h", "desktop_quota.h",
         "gallery.h", "hand.h", "overlay.h", "quota.h", "tests.cpp", "quota_tests.h", "build.py")


def encode(data):
    return (json.dumps(data, ensure_ascii=False, indent=2) + "\n").encode("utf8")


def digest(data):
    return hashlib.sha256(data).hexdigest()


def hashes(data):
    return "".join(digest(v) + "  " + k + "\n" for k, v in sorted(data.items())).encode("utf8")


def build(full):
    title = "GeminiChan-" + version + ("-Windows-x64" if full else "-Theme")
    package = {}

    def add(name, data):
        package["gemini-chan-theme/" + name] = data

    meta = dict(plugin)
    if full:
        meta.update(displayName="Gemini 娘 · 星愿盲盒",
                    description="五套昼夜动态主题、主页壁纸与配套小基米。搭配 Windows 伴随程序可切换会话换装、点击查看额度。")
    add("plugin.json", encode(meta))
    assets = {"assets/logo.svg"}
    for mode in ("dark", "light"):
        for index, preset in enumerate(("gacha", "maid", "jk", "pajamas", "fireworks"), start=1):
            path = f"themes/{index:02d}-{preset}-{mode}.json"
            data = json.loads((theme / path).read_bytes())
            if full and preset == "gacha":
                data["label"] = meta["displayName"]
            outfit = "original" if preset == "gacha" else preset
            for key, expected in (("home", f"assets/gemini-home-{mode}-animated.webp"),
                                  ("chat", f"assets/gallery/{outfit}-{mode}.webp"),
                                  ("chatColumn", f"assets/chat-column-{outfit}-{mode}.svg")):
                if data["wallpapers"][key]["src"] != expected:
                    raise ValueError(f"Unexpected asset in {path}")
                assets.add(expected)
            add(path, encode(data))
    for path in assets:
        add(path, (theme / path).read_bytes())

    if full:
        add("assets/gallery/manifest.json", encode(manifest))
        add(".state/gallery_state.json", encode(dict(last_id="original",
            last_name=manifest["outfits"][0]["name"], bag=[])))
        package["Windows/GeminiChan.exe"] = (source / "GeminiChan.exe").read_bytes()
        template = (dist / "Install.template.ps1").read_text(encoding="utf8")
        entries = ["    '" + k.replace("/", "\\") + "' = '" + digest(v).upper() + "'"
                   for k, v in sorted(package.items())]
        marker = "    'TEMPLATE' = $(throw 'Use Install.ps1 from the Windows release.')"
        if template.count(marker) != 1:
            raise ValueError("Installer template is missing its file list marker")
        installer = template.replace(marker, "\n".join(entries))
        package["Install.ps1"] = (installer.strip().replace("\n", "\r\n") + "\r\n").encode("utf-8-sig")
        for name in files:
            package["Source/" + name] = (source / name).read_bytes()

    package["Preview.html"] = (root / "Preview.html").read_bytes()
    package["使用说明.txt"] = (dist / ("Windows.txt" if full else "Theme.txt")).read_bytes()
    package["SHA256SUMS.txt"] = hashes(package)
    dest = release / (title + ".zip")
    with zipfile.ZipFile(dest, "w") as z:
        for path, payload in sorted(package.items()):
            entry = zipfile.ZipInfo(title + "/" + path, (2026, 12, 21, 0, 0, 0))
            entry.create_system = 0
            entry.external_attr = 0x20
            method = zipfile.ZIP_STORED if path.endswith(".webp") else zipfile.ZIP_DEFLATED
            z.writestr(entry, payload, compress_type=method)
    print(dest.name, dest.stat().st_size)
    return dest


if __name__ == "__main__":
    release.mkdir(exist_ok=True)
    outputs = [build(False), build(True)]
    (release / "SHA256SUMS.txt").write_bytes(hashes({f.name: f.read_bytes() for f in outputs}).replace(b"\n", b"\r\n"))
