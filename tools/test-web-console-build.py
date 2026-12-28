import importlib.util
import tempfile
from pathlib import Path

root = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("build_console", root / "tools/build-web-console.py")
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)
cache = root / ".tools"
cache.mkdir(exist_ok=True)
with tempfile.TemporaryDirectory(prefix="pcb2-web-build-", dir=cache) as temporary:
    assert Path(temporary).resolve().is_relative_to(cache.resolve())
    output = Path(temporary)
    retired = module.build(output, "pcb2")
    assert retired.is_dir(), "Seed the previous deployment output"
    destination = module.build(output)
    assert destination.name == "keynest" and not retired.exists(), "Production must remove the retired entry"
    assert "/pcb2/" in (output / ".assetsignore").read_text()
    html = (destination / "index.html").read_text(encoding="utf-8")
    app = (destination / "app.js").read_text(encoding="utf-8")
    original = (root / "firmware/keyboard/main/web/app.js").read_text(encoding="utf-8")
    assert original in app, "Hosted app must retain the maintained UI without rewriting its behavior"
    assert 'href="./style.css"' in html and 'src="./app.js"' in html
    assert 'src="/app.js"' not in html and 'href="/style.css"' not in html
    assert html.index('src="./usb-serial.js"') < html.index('src="./usb-connect.js"') < html.index('src="./app.js"')
    assert 'id="mic-waveform"' in html and 'id="sound-upload"' in html and 'id="serial-choose"' in html
    files = {p.name for p in destination.iterdir()}
    assert files == module.PUBLIC_FILES
    # The sender for the AI usage page runs without anything installed (-S hides installed packages).
    import subprocess, sys
    feed = str(destination / "usage-feed.pyz")
    assert "--install" in subprocess.run([sys.executable, "-I", "-S", feed, "--help"], check=True, capture_output=True, encoding="utf-8", env={**__import__("os").environ, "PYTHONUTF8":"1"}).stdout
    english = {**__import__("os").environ, "PYTHONIOENCODING":"cp1252"}  # A Windows without Chinese must not fail.
    assert "這次沒有傳送" in subprocess.run([sys.executable, "-S", feed, "--once", "--codex-program", feed, "--print"], capture_output=True, encoding="utf-8", env=english).stderr
    subprocess.run([sys.executable, "-I", "-S", "-c", "import sys; sys.path.insert(0, sys.argv[1]); import serial.tools.list_ports as p; assert '.pyz' in p.__file__; p.comports()", feed], check=True)
    first = (destination / "usage-feed.pyz").read_bytes(); module.usage_feed(destination / "usage-feed.pyz")
    assert first == (destination / "usage-feed.pyz").read_bytes(), "The same source must give the same file"
    assert html.index('src="./rom-connect.js"') < html.index('src="./firmware-core.js"')
    r4_html=(destination/"r4.html").read_text(encoding="utf-8")
    for page, controller in [(html,"firmware-update.js"),(r4_html,"r4.js")]:
        assert page.count('id="quick-flash"') == 1 and 'href="./quick-flash.css"' in page
        for dependency in ("rom-connect.js","usb-serial.js","r4-core.js","firmware-core.js"):
            assert page.index('./'+dependency) < page.index('./quick-flash.js') < page.index('./'+controller)
    from hashlib import sha256
    for name, expected in [('bootloader','c24e2ec8003500bdc7533dca573a872398090552bb81d7de97d19957ac0ca8ce'),
                           ('partitions','04892c488e68ae0bf14c6139b74cf2e687949960fb9b7d46c0bf70916f2bb3a6')]:
        assert sha256((destination / f"pcb2-v18-{name}.bin").read_bytes()).hexdigest()==expected
    assert r4_html.index('src="./rom-connect.js"') < r4_html.index('src="./r4-core.js"')
    assert 'id="firmware-dialog"' in html and 'id="firmware-open"' in html
    import hashlib, zipfile
    assert f'href="./{module.R4_PACKAGE}" download' in html
    assert all(html.count('id="'+name+'"')==1 for name in ['kn-mixer','mx-all','mx-source','mx-level','mx-pitch','mx-reverb','mx-sustain'])
    assert '原聲鋼琴 · Piano' in html and 'Salamander Grand Piano' in html
    assert (destination / "piano-v17.wav").read_bytes()[:4] == b'RIFF'
    assert html.count('id="firmware-open"')==1 and 'r4-entry' not in html
    assert 'href="./?update=pcb2"' not in html
    assert html.index('<details id="firmware-rescue">') < html.index('href="./r4.html?recovery=1"')
    assert '<details id="r4-rescue">' in r4_html
    with zipfile.ZipFile(destination / module.R4_PACKAGE) as archive:
        assert not archive.testzip()
        r4 = __import__("json").loads(archive.read("manifest.json"))
        assert r4["version"] == "keynest-v24"
        assert r4["board"] == "keynest-r4-v8-n8r2" and r4["flash_size"] == "8MB"
        assert set(archive.namelist()) == {"bootloader.bin","partitions.bin","firmware.bin","manifest.json","first_flash.py","check_board.py","keypad_usb.py","test_flash.py","README.md"}
        for name, info in r4["files"].items():
            assert hashlib.sha256(archive.read(name)).hexdigest() == info["sha256"]
            assert (destination / module.R4_IMAGES[name]).read_bytes() == archive.read(name)
        assert archive.read("firmware.bin") != (destination / "firmware.bin").read_bytes()
    release = __import__("json").loads((destination / "firmware-release.json").read_text(encoding="utf-8"))
    assert hashlib.sha256((destination / "firmware.bin").read_bytes()).hexdigest() == release["image"]["sha256"]
    assert release["version"] == "keynest-v18" and r4["version"] == "keynest-v24"
    # Boards are released separately: every page must name the image it really installs.
    quick = (destination / "quick-flash.js").read_text(encoding="utf-8")
    assert f'const latest={{4:{release["version"][9:]},8:{r4["version"][9:]}}};' in quick
    r4_core = (destination / "r4-core.js").read_text(encoding="utf-8")
    assert all(info["sha256"] in r4_core for info in r4["files"].values()) and f'"./r4-{r4["version"][8:]}-"' in r4_core
    for page in (r4_html, (destination / "r4.js").read_text(encoding="utf-8")):
        assert set(__import__("re").findall(r"\bv[12]\d\b", page)) == {r4["version"][8:]}, "Old version left on the R4 page"
    for old in ("v18", "v19", "v20", "v21"):
        assert (destination / f"keynest-r4-v8-{old}.zip").is_file() and (destination / f"r4-{old}-firmware.bin").is_file(), "Cached pages still need their files"
    assert release["flash_size"] == "4MB" and (destination / "firmware.bin").read_bytes()[3]>>4 == 2
    assert release["project"] == "pcb2_keypad" and r4["project"] == "keynest_r4_v8"
    assert release["image"]["offset"] == 0x10000 and release["board"] == "keynest-pcb2-s3"
    assert 'Cache-Control: no-store' in (output / "_headers").read_text()
    assert "127.0.0.1" not in html and "companion.js" not in html, "Production must use one cloud console"
    import re
    ids=re.findall(r'\bid="([^"]+)"',html)
    assert len(ids)==len(set(ids)), "Duplicate controls break the maintained app"
    original_html=(root/"firmware/keyboard/main/web/index.html").read_text(encoding="utf-8")
    assert set(re.findall(r'\bid="([^"]+)"',original_html)).issubset(ids)
    assert 'id="page-keys"' in html and 'id="page-effects"' in html and 'id="page-audio"' in html
    assert html.count('data-edit-key=')==4 and html.count('data-trigger=')==4
    assert "serial=(self)" in (Path(temporary) / "_headers").read_text(encoding="utf-8")
    # GitHub Pages publishes only a fixed redirect; USB stays on the Cloudflare origin.
    import json
    from urllib.parse import urljoin
    pages_output = output / "github-pages"
    module.build(pages_output)  # Simulate upgrading an existing Pages console artifact.
    pages = module.build_pages_redirect(pages_output)
    assert {p.name for p in pages.iterdir()} == {"index.html"}
    redirect_html = (pages / "index.html").read_text(encoding="utf-8")
    target = "https://demo.terry878.org/keynest/"
    assert f'content="0;url={target}"' in redirect_html
    assert f'rel="canonical" href="{target}"' in redirect_html
    assert f'<a href="{target}">' in redirect_html
    assert "usb-serial.js" not in redirect_html and "<script" not in redirect_html
    headers = (output / "_headers").read_text()
    assert '/pcb2/*' not in headers and '/keynest/*' in headers
    assert json.loads((destination / "build-info.json").read_text())["base_path"] == "/keynest/"
    page_url = target
    for asset in re.findall(r'(?:src|href)="(\./[^"?]+)"', html):
        assert (destination / asset[2:]).is_file(), asset
        assert urljoin(page_url, asset).startswith(page_url)
    routes = json.loads((root / "wrangler.jsonc").read_text())["routes"]
    assert {r["pattern"] for r in routes} == {
        "demo.terry878.org/keynest*", "demo.terry878.org/KeyNest*"}
    redirects = (output / "_redirects").read_text().splitlines()
    assert redirects == ["/keynest /keynest/ 308", "/KeyNest /keynest/ 308", "/KeyNest/* /keynest/:splat 308"]
    # Never remove user files when cleaning an older generated entry.
    retired.mkdir()
    unknown = retired / "keep.txt"
    unknown.write_text("preserve")
    try:
        module.build(output)
        raise AssertionError("Unexpected files in a retired entry were deleted")
    except ValueError:
        assert unknown.read_text() == "preserve"
    unknown.unlink(); retired.rmdir()
    try:
        module.build_pages_redirect(root / "dist-web")
        raise AssertionError("Redirect overwrote the Cloudflare output")
    except ValueError:
        pass
    # The production build must retain the live R4 v21 updater and PCB2 v18.
    stable = module.build_stable(output / "stable")
    assert {p.name for p in stable.iterdir()} == module.PUBLIC_FILES - {module.R4_PACKAGE, *module.R4_IMAGES.values()}
    quick_stable = (stable / "quick-flash.js").read_text(encoding="utf-8")
    assert "const latest={4:18,8:21};" in quick_stable
    assert "Number(current[1])<=latest[size]" in quick_stable
    with zipfile.ZipFile(stable / "keynest-r4-v8-v21.zip") as archive:
        manifest = json.loads(archive.read("manifest.json"))
        assert manifest["version"] == "keynest-v21"
        core = (stable / "r4-core.js").read_text(encoding="utf-8")
        assert '"./r4-v21-"' in core and '"keynest-v21"' in core
        for name, info in manifest["files"].items():
            assert hashlib.sha256(archive.read(name)).hexdigest() == info["sha256"]
            assert info["sha256"] in core
            assert (stable / ("r4-v21-" + name)).read_bytes() == archive.read(name)
    assert 'href="./keynest-r4-v8-v21.zip"' in (stable / "index.html").read_text(encoding="utf-8")
    assert 'href="./keynest-r4-v8-v21.zip"' in (stable / "r4.html").read_text(encoding="utf-8")
    assert not any("v24" in p.name for p in stable.iterdir())
    assert json.loads((stable / "firmware-release.json").read_text(encoding="utf-8"))["version"] == "keynest-v18"
    assert json.loads((stable / "build-info.json").read_text())["r4_firmware_version"] == "keynest-v21"
    for invalid in ("../outside", "/", "", "pcb2/../outside"):
        try:
            module.build(Path(temporary), invalid)
            raise AssertionError("Unsafe base path accepted")
        except ValueError:
            pass
print("PASS: maintained controls, fixed Pages redirect, KeyNest case redirects/routes, safe legacy cleanup and relative links")
