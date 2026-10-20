"""Build the hosted USB console from the maintained firmware UI; no firmware changes."""
import argparse
import hashlib
import json
import re
from html.parser import HTMLParser
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PUBLIC_FILES = {"index.html", "app.js", "style.css", "usb-serial.js", "usb-connect.js", "usb-connect.css", "studio.js", "studio.css", "actions.js", "build-info.json", "gsap.min.js",
                "firmware-core.js", "firmware-update.js", "firmware-update.css", "firmware-release.json", "firmware.bin", "esptool-js-0.7.0.js", "esptool-js.LICENSE.txt"}


def clear_generated_entry(output, name):
    """Remove only known build files directly inside the expected output folder."""
    output = output.resolve()
    entry = output / name
    if entry.is_symlink() or entry.resolve() != output / name:
        raise ValueError("Generated entry must not be a linked directory")
    if not entry.exists(): return
    if not entry.is_dir():
        raise ValueError("Generated entry escapes the output directory")
    files = list(entry.iterdir())
    if any(not path.is_file() or path.is_symlink() or path.name not in PUBLIC_FILES | {"companion.js"} for path in files):
        raise ValueError("Unexpected files in generated entry; preserve them before rebuilding")
    for path in files: path.unlink()
    entry.rmdir()


def build_pages_redirect(output):
    if output.resolve() == (ROOT / "dist-web").resolve():
        raise ValueError("Pages redirect needs a separate output directory")
    clear_generated_entry(output, "keynest")
    destination = output / "keynest"
    destination.mkdir(parents=True, exist_ok=True)
    source = (ROOT / "web-console/pages-redirect.html").read_text(encoding="utf-8")
    (destination / "index.html").write_text(source, encoding="utf-8", newline="\n")
    return destination

class Panels(HTMLParser):
    """Retain maintained feature sections, replacing only hosted navigation."""
    def __init__(self, source):
        super().__init__(convert_charrefs=False)
        self.source, self.depth, self.sections = source, 0, []
        self.lines = [0] + [match.end() for match in re.finditer("\n", source)]
        self.feed(source)
    def position(self):
        line, column = self.getpos()
        return self.lines[line - 1] + column
    def handle_starttag(self, tag, attrs):
        if tag == "section":
            if not self.depth: self.start = self.position()
            self.depth += 1
    def handle_endtag(self, tag):
        if tag == "section":
            self.depth -= 1
            if not self.depth: self.sections.append(self.source[self.start:self.position() + len("</section>")])

def studio_html(ui, extra):
    sections = Panels((ui / "index.html").read_text(encoding="utf-8")).sections
    if len(sections) != 6: raise ValueError("Review changed firmware panels before building")
    board, mic, light, sound, mapping, recording = sections
    board = board.replace('data-trigger=', 'data-edit-key=')
    for key in range(4): board = board.replace(f'aria-label="測試 KEY{key+1} 的 LED 與音效"', f'aria-label="設定第 {key+1} 顆鍵"')
    board = board.replace("PCB2 / S3", "KEYNEST / S3")
    board = board.replace("鍵盤預覽", "選擇要設定的按鍵")
    board = re.sub(r'<p class="caption">.*?</p>', '', board, count=1)
    mapping = mapping[mapping.index('<div class="mapping-header">'):mapping.index('<div class="apply-row">')]
    start = mic.index('<div class="mic-diagnostics">'); end = mic.index('</div>', start) + len('</div>')
    diagnostic = mic[start:end]; mic = mic[:start] + mic[end:]
    channel = mic.index('<label class="field-label" for="mic-channel">')
    mic = mic[:channel] + '<details class="advanced-mic"><summary>進階收音診斷</summary>' + diagnostic + mic[channel:].replace('</section>', '</details></section>')
    sound = sound.replace('<div class="custom-sound">', '<details class="custom-sound"><summary>替每顆鍵上傳音效</summary><div>')
    sound = sound.replace('\n      </div>\n    </section>', '\n      </div></details>\n    </section>')
    recording = recording.replace('<div class="sd-audio-files">', '<details class="sd-audio-files"><summary>SD 卡檔案與儲存狀態</summary><div>')
    recording = recording.replace('\n    </section>', '</details>\n    </section>')
    replacements = {"USB":(extra / "usb-connect.html").read_text(encoding="utf-8"), "FIRMWARE":(extra / "firmware-panel.html").read_text(encoding="utf-8"), "BOARD":board, "MIC":mic, "LIGHT":light, "SOUND":sound, "MAPPINGS":mapping, "RECORDING":recording,
        "TEST_KEYS":''.join(f'<button class="button secondary" data-trigger="{i}" data-test-key="{i}" {"hidden" if i else ""}>試第 {i+1} 顆鍵的燈光與聲音</button>' for i in range(4))}
    html = (extra / "studio.html").read_text(encoding="utf-8")
    for name, fragment in replacements.items(): html = html.replace("{{" + name + "}}", fragment)
    if re.search(r"{{[A-Z_]+}}", html): raise ValueError("Unresolved studio slot")
    return html


def firmware_release():
    artifacts = ROOT / "firmware/artifacts/keyboard"
    manifest = json.loads((artifacts / "manifest.json").read_text(encoding="utf-8"))
    records = {item["path"]:item for item in manifest["files"]}
    firmware = (artifacts / "firmware.bin").read_bytes()
    partition = (artifacts / "partitions.bin").read_bytes()
    for name, data in (("firmware.bin",firmware),("partitions.bin",partition)):
        if len(data) != records[name]["bytes"] or hashlib.sha256(data).hexdigest() != records[name]["sha256"]:
            raise ValueError("Build manifest differs from " + name)
    version = firmware[48:80].split(b"\0")[0].decode("ascii")
    project = firmware[80:112].split(b"\0")[0].decode("ascii")
    if version != manifest["version"] or not re.fullmatch(r"keynest-v[1-9][0-9]*",version) or project != "pcb2_keypad" or len(firmware) > 0x200000:
        raise ValueError("Firmware identity differs from the published KeyNest release")
    release = {"schema":1,"board":"keynest-pcb2-s3","name":"KeyNest","project":project,"target":"esp32s3","version":version,
               "built_at":manifest["built_at"],"flash_size":"4MB",
               "image":{"path":"firmware.bin","offset":0x10000,"bytes":len(firmware),"sha256":hashlib.sha256(firmware).hexdigest(),"md5":hashlib.md5(firmware).hexdigest()},
               "partition":{"bytes":len(partition),"sha256":hashlib.sha256(partition).hexdigest()},
               "notes":["USB 裝置名稱顯示為 KeyNest。","連線後回報版本，有更新時網站會提示。","透過網頁更新，只寫入應用程式，保留設定與音檔。"]}
    return release,firmware


def build(output, base_path="keynest"):
    if not base_path or any(part in ("", ".", "..") for part in base_path.split("/")) or any(c not in "abcdefghijklmnopqrstuvwxyz0123456789-/" for c in base_path):
        raise ValueError("Use a relative lowercase base path")
    release,firmware = firmware_release()  # Refuse stale artifacts before changing deployment output.
    if base_path == "keynest": clear_generated_entry(output, "pcb2")
    output.mkdir(parents=True, exist_ok=True)
    (output / ".assetsignore").write_text("/pcb2/\n", encoding="utf-8", newline="\n")
    if base_path == "keynest":
        redirects = (ROOT / "web-console/_redirects").read_text(encoding="utf-8")
        (output / "_redirects").write_text(redirects, encoding="utf-8", newline="\n")
    destination = output / base_path
    destination.mkdir(parents=True, exist_ok=True)
    ui = ROOT / "firmware/keyboard/main/web"
    extra = ROOT / "web-console"
    html = studio_html(ui, extra)
    (destination / "index.html").write_text(html, encoding="utf-8", newline="\n")
    # Supply the USB fetch implementation lexically; retain the entire maintained UI.
    app = (ui / "app.js").read_text(encoding="utf-8")
    (destination / "app.js").write_text('(function(fetch) {\n' + app + '\n})((...args) => window.PCB2Transport.fetch(...args));\n', encoding="utf-8", newline="\n")
    files = {"style.css":ui / "style.css", "gsap.min.js":extra / "vendor/gsap.min.js",
             "esptool-js-0.7.0.js":extra / "vendor/esptool-js-0.7.0.js", "esptool-js.LICENSE.txt":extra / "vendor/esptool-js.LICENSE.txt",
             **{name:extra / name for name in ("usb-serial.js", "usb-connect.js", "usb-connect.css", "studio.js", "studio.css", "actions.js", "firmware-core.js", "firmware-update.js", "firmware-update.css")}}
    # Remove the retired helper asset from an existing output directory.
    (destination / "companion.js").unlink(missing_ok=True)
    for name, source in files.items():
        (destination / name).write_bytes(source.read_bytes())
    (destination / "firmware.bin").write_bytes(firmware)
    (destination / "firmware-release.json").write_text(json.dumps(release,ensure_ascii=False,indent=2)+"\n",encoding="utf-8",newline="\n")
    headers = output / "_headers"
    prefix = '/' + base_path + '/*'
    blocks = headers.read_text(encoding="utf-8").strip().split('\n\n') if headers.exists() else []
    blocks = [block for block in blocks if block and block.splitlines()[0] not in {prefix, "/pcb2/*"}]
    blocks.append(prefix + '\n  Permissions-Policy: serial=(self)\n  X-Content-Type-Options: nosniff\n  Referrer-Policy: no-referrer\n  X-Frame-Options: DENY\n  Content-Security-Policy: default-src \'self\'; script-src \'self\' https://static.cloudflareinsights.com; style-src \'self\' \'unsafe-inline\'; media-src \'self\' blob:; img-src \'self\' data:; connect-src \'self\' https://cloudflareinsights.com; object-src \'none\'; base-uri \'self\'; frame-ancestors \'none\'')
    release_prefix = '/' + base_path + '/firmware-release.json'
    blocks = [block for block in blocks if block.splitlines()[0] != release_prefix]
    blocks.append(release_prefix + '\n  Cache-Control: no-store')
    headers.write_text('\n\n'.join(blocks) + '\n', encoding="utf-8", newline="\n")
    metadata = {"source":"firmware/keyboard/main/web", "base_path":"/" + base_path + "/",
                "studio_version":10, "firmware_version":release["version"],
                "ui_sha256":{name:hashlib.sha256((ui / name).read_bytes()).hexdigest() for name in ("index.html", "app.js", "style.css")}}
    (destination / "build-info.json").write_text(json.dumps(metadata, indent=2) + "\n", encoding="utf-8", newline="\n")
    return destination


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, default=ROOT / "dist-web")
    parser.add_argument("--base-path", default="keynest", help="Build a relative path; production uses keynest")
    parser.add_argument("--pages-redirect", action="store_true", help="Build the GitHub Pages redirect to the Cloudflare console")
    args = parser.parse_args()
    if args.pages_redirect:
        print("Pages redirect: " + str(build_pages_redirect(args.out.resolve())))
    else:
        print("Hosted USB console: " + str(build(args.out.resolve(), args.base_path)))
