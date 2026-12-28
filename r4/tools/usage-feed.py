# /// script
# requires-python = ">=3.10"
# dependencies = ["pyserial>=3.5"]
# ///
"""Send the Codex and Claude usage of this computer to the "AI usage" page of a KeyNest R4 screen.

    uv run r4/tools/usage-feed.py

The website offers the same program as one file, usage-feed.pyz, for any Python 3.10 without other packages.

Codex answers through "codex app-server" and Claude Code answers "/usage", which costs no tokens. Both do the
login themselves; this program never sees a login token. The tokens of each day of Claude are added up from its
transcripts, and only their dates and counts are used. The keyboard gets both accounts, and its settings choose
the page. Its port is open for a moment every 5 minutes, so the KeyNest website can connect in between.

--install keeps it running in the background after each Windows login, --status shows how it is doing and
--uninstall removes it again.

With --url the numbers come from Token Monitor (https://github.com/gene891212/token-monitor) instead, for more
than one account of a kind. It has no daily numbers.
"""
import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import urllib.request
import zipfile
from datetime import date, datetime, timedelta
from pathlib import Path
from keypad_usb import DeviceError, UsbDevice

KINDS = {"5h": 0, "weekly": 1}
MINUTES = {300: 0, 10080: 1}
WEEKS = 26


def ascii_text(text, size, fallback=""):
    """The screen has no letters for other names."""
    text = str(text or "")
    good = text and all(32 <= ord(c) < 127 and c not in '"\\' for c in text)
    return (text if good else fallback)[:size]


def percent(value):
    return max(0, min(100, int(float(value) + .5)))


def page(usage, now):
    accounts = usage.get("accounts") or [{"key": k, "provider": k, "label": k.capitalize()} for k in ("claude", "codex")]
    cards = []
    for account in accounts:
        state = usage.get(account["key"])
        if not state or len(cards) == 3:  # Three rows fit.
            continue
        windows = {}
        for w in state.get("windows") or []:
            if w["id"] in KINDS:
                reset = w.get("resets_at")
                windows[w["id"]] = {"kind": KINDS[w["id"]], "used": percent(w["used_percent"]),
                                    "left": seconds(reset, now)}
        cards.append({"name": ascii_text(account.get("label"), 12, account["provider"].capitalize()),
                      "ok": bool(state.get("ok")), "windows": list(windows.values())})
    if not cards:
        raise ValueError("Token Monitor 還沒有資料")
    return {"at": f"{datetime.fromtimestamp(usage.get('updated_at') or now):%H:%M}", "cards": cards}


def seconds(reset, now):
    return max(0, min(31 * 86400, int(reset - now))) if reset else None


def short(tokens):
    for unit in ("", "K", "M", "B"):
        if tokens < 999.5:
            return f"{tokens:.1f}{unit}" if unit and tokens < 9.95 else f"{tokens:.0f}{unit}"
        tokens /= 1000
    return f"{min(tokens, 999):.1f}T"


def account(name, windows, tokens, now):
    """One account for the keyboard; tokens has a number for each day."""
    today = date.fromtimestamp(now)
    last = today if today in tokens else today - timedelta(1)  # The numbers of today can come late.
    total = lambda count: short(sum(tokens.get(last - timedelta(i), 0) for i in range(count)))
    first = today - timedelta(today.weekday() + 7 * (WEEKS - 1))
    days = [tokens.get(first + timedelta(i), 0) for i in range((today - first).days + 1)]
    busy = sorted(n for n in days if n)
    steps = [busy[len(busy) * i // 4] for i in (1, 2, 3)] if busy else []  # Each colour gets a quarter of the active days.
    return {"name": name, "ok": True, "windows": windows,
            "activity": {"yesterday": last != today, "totals": [total(1), total(7), total(30)],
                         "days": "".join(str(1 + sum(n >= s for s in steps)) if n else "0" for n in days)}}


def codex_card(usage, limits, now):
    tokens = {date.fromisoformat(b["startDate"]): max(0, b["tokens"]) for b in usage.get("dailyUsageBuckets") or []}
    windows = {}
    for w in (limits.get("primary"), limits.get("secondary")):
        if w and w.get("windowDurationMins") in MINUTES:
            kind = MINUTES[w["windowDurationMins"]]
            windows[kind] = {"kind": kind, "used": percent(w["usedPercent"]), "left": seconds(w.get("resetsAt"), now)}
    return account("Codex", list(windows.values()), tokens, now)


LIMIT = re.compile(r"^Current (session|week \(all models\)): (\d+(?:\.\d+)?)% used(.*)$", re.M)
RESET = re.compile(r"resets (?:([A-Z][a-z]{2}) (\d+)(?:, (\d{4}))?,? )?(?:at )?(\d+)(?::(\d\d))? ?([ap])m")
MONTHS = "Jan Feb Mar Apr May Jun Jul Aug Sep Oct Nov Dec".split()


def claude_reset(text, now):
    """Such as "resets Jan 4, 2027, 1am", in the time of this computer; the year or the whole date can be missing."""
    found, here = RESET.search(text), datetime.fromtimestamp(now)
    if not found:
        return None
    month, day, year, hour, minute, half = found.groups()
    try:
        at = here.replace(hour=int(hour) % 12 + 12 * (half == "p"), minute=int(minute or 0), second=0, microsecond=0)
        if month:
            at = at.replace(int(year or here.year), MONTHS.index(month) + 1, int(day))
            if not year and at < here - timedelta(1):
                at = at.replace(at.year + 1)
        elif at < here:
            at += timedelta(1)
    except ValueError:
        return None
    return at.timestamp()


def claude_card(text, tokens, now):
    windows = [{"kind": int(name != "session"), "used": percent(used), "left": seconds(claude_reset(rest, now), now)}
               for name, used, rest in LIMIT.findall(text)]
    if not windows:
        raise ValueError("Claude Code 沒有提供額度。請確認已用 Pro 或 Max 等訂閱帳號登入，並更新到最新版")
    return account("Claude", windows, {date.fromtimestamp(now): 0, **tokens}, now)


def claude_read(program=None, limit=40):
    """The answer of Claude Code to "/usage". It starts without the user's hooks and MCP servers."""
    program = program if program and Path(program).exists() else shutil.which("claude")
    if not program:
        raise ValueError("找不到 claude 指令")
    server = subprocess.Popen([program, "-p", "/usage", "--output-format", "json", "--no-session-persistence",
                               "--strict-mcp-config", "--setting-sources", "local"], cwd=tempfile.gettempdir(),
                              stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True,
                              encoding="utf-8", errors="replace", creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
    try:
        answer = json.loads(server.communicate(timeout=limit)[0])
    except (subprocess.TimeoutExpired, ValueError):
        raise ValueError("Claude Code 沒有回應") from None
    finally:
        if server.poll() is None:
            kill(server)
    return str(answer.get("result") or "")


COUNTS = ("input_tokens", "output_tokens", "cache_creation_input_tokens", "cache_read_input_tokens")
DAYS = {}


def claude_days(root, now, store=None):
    """The tokens of each day. Claude Code deletes old transcripts, so the background program keeps the sums."""
    everything = not DAYS
    if everything and store:
        try:
            DAYS.update({date.fromisoformat(day): int(n) for day, n in json.loads(store.read_text()).items()})
        except (OSError, ValueError, AttributeError, TypeError):
            pass  # The first time, or a damaged file.
    messages = {}
    for path in root.rglob("*.jsonl"):
        try:
            if not everything and path.stat().st_mtime < now - 2 * 86400:
                continue
            with open(path, encoding="utf-8", errors="replace") as file:
                for line in file:
                    if '"usage"' not in line or '"assistant"' not in line:
                        continue
                    try:
                        entry = json.loads(line)
                        message = entry["message"]
                        count = sum(message["usage"].get(name) or 0 for name in COUNTS)
                        day = datetime.fromisoformat(entry["timestamp"].replace("Z", "+00:00")).astimezone().date()
                        key = message["id"]
                    except (ValueError, KeyError, TypeError, AttributeError):
                        continue
                    if count > messages.get(key, (0, 0))[1]:  # One answer is written in several lines.
                        messages[key] = day, count
        except OSError:
            continue
    found = {}
    for day, count in messages.values():
        found[day] = found.get(day, 0) + count
    for day, count in found.items():
        DAYS[day] = max(count, DAYS.get(day, 0))  # A day can be incomplete now, but was not before.
    if store:
        fresh = store.with_suffix(".new")
        fresh.write_text(json.dumps({day.isoformat(): n for day, n in sorted(DAYS.items())}))
        fresh.replace(store)
    return dict(DAYS)


def kill(server):
    if os.name == "nt":  # An npm installation is a chain of three programs, and all of them must end.
        subprocess.run(["taskkill", "/T", "/F", "/PID", str(server.pid)], capture_output=True, creationflags=subprocess.CREATE_NO_WINDOW)
    server.kill()


def codex_read(program=None, limit=40):
    program = program if program and Path(program).exists() else shutil.which("codex")
    if not program:
        raise ValueError("找不到 codex 指令")
    server = subprocess.Popen([program, "app-server"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                              text=True, encoding="utf-8",
                              creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
    timer = threading.Timer(limit, kill, (server,))
    timer.start()

    def ask(number, method, params=None):
        server.stdin.write(json.dumps({"id": number, "method": method, "params": params}) + "\n")
        server.stdin.flush()
        for line in server.stdout:
            answer = json.loads(line)
            if answer.get("id") == number and "method" not in answer:
                if "error" in answer:
                    raise ValueError(f"Codex 沒有提供用量：{answer['error'].get('message')}")
                return answer["result"]
        raise ValueError("Codex 沒有回應")

    try:
        ask(0, "initialize", {"clientInfo": {"name": "keynest-usage", "version": "1"}})
        server.stdin.write('{"method":"initialized"}\n')
        return ask(1, "account/usage/read"), ask(2, "account/rateLimits/read")["rateLimits"]
    finally:
        try:
            server.stdin.close()
            server.wait(5)
        except (OSError, subprocess.TimeoutExpired):
            kill(server)
        timer.cancel()


def fetch(url, path):
    request = urllib.request.Request(url.rstrip("/") + path, headers={"User-Agent": "usage-feed"})
    with urllib.request.urlopen(request, timeout=20) as answer:
        return json.load(answer)


def keyboard(port, call):
    device = UsbDevice(port)
    try:
        return call(device)
    finally:
        device.close()


def check(port):
    """Before the numbers are read: is a keyboard there that can show them?"""
    state = keyboard(port, lambda device: device.rpc("/api/state"))
    if state.get("firmware", {}).get("usage", 0) < 3:
        raise ValueError("這把鍵盤的韌體沒有這個「AI 用量」畫面，請先更新到 v25 以上。")


def plugged():
    from serial.tools import list_ports
    return any(p.vid == 0x303A and p.pid in (0x4005, 0x4015) for p in list_ports.comports())


def local(args, now):
    """Codex and Claude on this computer. Whoever uses only one of them gets that one."""
    if not args.background and not (args.codex_program or args.claude_program):
        args.codex_program, args.claude_program = shutil.which("codex"), shutil.which("claude")
    root = Path(os.environ.get("CLAUDE_CONFIG_DIR") or Path.home() / ".claude") / "projects"
    store = home() / "claude-days.json" if args.background else None
    cards = []
    for name, program, get in (("Claude", args.claude_program, lambda path: claude_card(claude_read(path), claude_days(root, now, store), now)),
                               ("Codex", args.codex_program, lambda path: codex_card(*codex_read(path), now))):
        if not program:
            continue
        try:
            cards.append(get(program))
        except Exception as error:
            args.problems.append(f"讀不到 {name}（{error}）")
            if args.background:  # It worked when it was installed, so the keyboard shows that it does not now.
                cards.append({"name": name, "ok": False, "windows": []})
    if not any(card["ok"] for card in cards):
        raise ValueError("；".join(args.problems) or "找不到 codex 或 claude 指令")
    return {"at": f"{datetime.fromtimestamp(now):%H:%M}", "cards": cards}


def read(args):
    now = int(time.time())
    args.problems = []
    if not args.url:
        return local(args, now)
    usage = fetch(args.url, "/api/usage")
    # Old numbers must look old on the keyboard, so nothing is sent when Token Monitor stands still.
    if not usage.get("updated_at") or now - usage["updated_at"] > 900:
        raise ValueError("Token Monitor 的資料沒有更新")
    return page(usage, now)


def update(args):
    """One update. Returns whether it worked and a note about it."""
    try:
        if args.print:
            print(json.dumps(read(args), ensure_ascii=False))
            return True, "完成"
        check(args.usb_port)
        body = read(args)
        keyboard(args.usb_port, lambda device: device.rpc("/api/usage", body))
        names = "、".join(card["name"] for card in body["cards"] if card["ok"])
        return True, "已傳送：" + "；".join([names, *args.problems])
    except Exception as error:  # Whatever goes wrong once, the next update may work.
        if "占用" in str(error):
            error = "鍵盤正被其他程式使用。請在 KeyNest 網頁中斷連線，或關閉那個分頁，再試一次。"
        return False, f"這次沒有傳送：{error}"


def run(args, report, stopped=lambda: False):
    """Updates now and then, and at once when the keyboard is plugged in."""
    every = max(10, args.every or (60 if args.url else 300))
    due, before = 0, None
    while not stopped():
        try:
            here = bool(args.print or args.usb_port) or plugged()
            if here and (not before or time.monotonic() >= due):
                if before is False:
                    time.sleep(3)  # The keyboard has just been plugged in and is starting.
                good, note = update(args)
                due = time.monotonic() + (every if good else min(every, 60))
                before = here
                report(note)
            elif not here and before is not False:
                before = here
                report("等待鍵盤接上")
        except Exception:
            pass  # Listing the ports or writing the note has failed; go on.
        time.sleep(2)


# The start with Windows. Everything is in one folder of the user and one "Run" entry, which the Task
# Manager lists under startup apps; no administrator is needed.
ENTRY, RUN = "KeyNest AI usage", r"Software\Microsoft\Windows\CurrentVersion\Run"
APPROVED = r"Software\Microsoft\Windows\CurrentVersion\Explorer\StartupApproved\Run"


def home():
    if os.name != "nt":
        raise SystemExit("自動啟動目前只支援 Windows。")
    return Path(os.environ["LOCALAPPDATA"]) / "KeyNest" / "usage"


def hold(folder):
    """The open lock file, or None while the background program has it."""
    import msvcrt
    file = open(folder / "lock", "a+")
    try:
        msvcrt.locking(file.fileno(), msvcrt.LK_NBLCK, 1)
        return file
    except OSError:
        file.close()
        return None


def background(args):
    folder = home()
    for _ in range(4):  # --status holds the lock for a moment.
        lock = hold(folder)
        if lock:
            break
        time.sleep(1)
    else:
        return 0  # It is running already.

    def report(note):
        (folder / "status.txt").write_text(f"{datetime.now():%Y-%m-%d %H:%M:%S} {note}\n", encoding="utf-8")

    run(args, report, (folder / "stop").exists)
    lock.close()
    return 0


def forget():
    """Removes the startup entry and the mark that the Task Manager leaves for a disabled one."""
    import winreg
    for path in (RUN, APPROVED):
        try:
            with winreg.OpenKey(winreg.HKEY_CURRENT_USER, path, 0, winreg.KEY_SET_VALUE) as key:
                winreg.DeleteValue(key, ENTRY)
        except FileNotFoundError:
            pass


def uninstall():
    folder = home()
    if folder.exists():
        (folder / "stop").touch()  # The background program looks for it every 2 seconds.
        for _ in range(70):
            lock = hold(folder)
            if lock:
                lock.close()
                break
            time.sleep(1)
        else:
            (folder / "stop").unlink()  # Nothing has changed: it goes on as before.
            raise SystemExit("背景程式現在停不下來，什麼都沒有改變。請稍後再試一次。")
    forget()
    for left in range(9, -1, -1):
        if not folder.exists():
            break
        try:
            shutil.rmtree(folder)  # Only holds what install() and background() have put there.
        except OSError as error:
            if not left:
                raise SystemExit(f"已停用，但資料夾 {folder} 正在使用中，請關閉後手動刪除：{error}")
            time.sleep(.5)
    try:
        folder.parent.rmdir()
    except OSError:
        pass  # It is gone, or something else is in it.


def pack(target):
    """Everything in one file: a copy of the .pyz, or the same made from the source."""
    here = Path(__file__).resolve().parent
    if here.is_file():
        shutil.copyfile(here, target)
        return
    import serial
    package = Path(serial.__file__).parent
    with zipfile.ZipFile(target, "w", zipfile.ZIP_DEFLATED) as archive:
        archive.write(__file__, "__main__.py")
        archive.write(here / "keypad_usb.py", "keypad_usb.py")
        for path in package.rglob("*.py"):
            archive.write(path, "serial/" + path.relative_to(package).as_posix())


def install(args):
    import winreg
    folder, python = home(), Path(sys.base_prefix) / "pythonw.exe"
    if "windowsapps" in str(python).lower():  # Windows hides its files and startup entries from the rest.
        raise SystemExit("Microsoft Store 版的 Python 不能設定自動啟動，請改用 python.org 或 uv 安裝的 Python。")
    if not python.exists():
        raise SystemExit(f"找不到 {python}")
    try:
        found = [card["name"] for card in read(args)["cards"]]
    except Exception as error:
        raise SystemExit(f"還沒安裝，因為讀不到用量：{error}")
    # The new copy is complete before the old one goes, and may be made from the old one.
    fresh = folder.with_name("usage-new")
    if fresh.exists():
        shutil.rmtree(fresh)
    fresh.mkdir(parents=True)
    pack(fresh / "usage-feed.pyz")
    if (folder / "claude-days.json").exists():
        shutil.copyfile(folder / "claude-days.json", fresh / "claude-days.json")
    uninstall()
    fresh.rename(folder)
    command = [str(python), str(folder / "usage-feed.pyz"), "--background"]
    if args.url:
        command += ["--url", args.url]
    else:  # The full paths, because after a login the PATH can be another one.
        command += ["--codex-program", args.codex_program] if "Codex" in found else []
        command += ["--claude-program", args.claude_program] if "Claude" in found else []
    command += ["--every", str(args.every)] if args.every else []
    command += ["--usb-port", args.usb_port] if args.usb_port else []
    with winreg.CreateKey(winreg.HKEY_CURRENT_USER, RUN) as key:
        winreg.SetValueEx(key, ENTRY, 0, winreg.REG_SZ, subprocess.list2cmdline(command))
    flags = subprocess.DETACHED_PROCESS | subprocess.CREATE_NEW_PROCESS_GROUP
    options = {"cwd": Path.home(), "stdin": subprocess.DEVNULL, "stdout": subprocess.DEVNULL, "stderr": subprocess.DEVNULL}
    try:  # It must outlive the program that has started the installation.
        subprocess.Popen(command, creationflags=flags | subprocess.CREATE_BREAKAWAY_FROM_JOB, **options)
    except OSError:
        subprocess.Popen(command, creationflags=flags, **options)
    for _ in range(50):
        if (folder / "status.txt").exists():
            break
        time.sleep(1)
    print("已安裝，登入 Windows 時會自動在背景執行。會傳送：" + "、".join(found))
    for problem in args.problems:
        print(f"沒有加入：{problem}。之後可以重新執行 --install。")
    print(f'之後要移除，在 PowerShell 執行：& "{python.with_name("python.exe")}" "{folder / "usage-feed.pyz"}" --uninstall')
    return status()


def status():
    import winreg
    folder = home()

    def value(path):
        try:
            with winreg.OpenKey(winreg.HKEY_CURRENT_USER, path) as key:
                return winreg.QueryValueEx(key, ENTRY)[0]
        except FileNotFoundError:
            return None

    command, approved = value(RUN), value(APPROVED)
    lock = hold(folder) if folder.exists() else None
    if lock:
        lock.close()
    active = folder.exists() and not lock
    if not command:
        print("沒有安裝。" + ("但背景程式還在執行，請再執行一次 --uninstall。" if active else ""))
        return 1
    disabled = bool(approved and approved[0] & 1)
    print("登入時自動執行：" + ("已在工作管理員停用" if disabled else "開啟"))
    if not Path(command.lstrip('"').split("pythonw.exe")[0] + "pythonw.exe").exists():
        print("原本使用的 Python 已經移除，請重新執行 --install。")
    print("背景程式：" + ("執行中" if active else "沒有執行"))
    print(f"安裝資料夾：{folder}")
    note = folder / "status.txt"
    print("最近狀態：" + (note.read_text(encoding="utf-8").strip() if note.exists() else "還沒有"))
    return 0 if active else 1


def main():
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--url", help="Read Token Monitor at this address, such as http://127.0.0.1:8787")
    parser.add_argument("--every", type=int, help="Seconds between updates: 300, or 60 with --url")
    parser.add_argument("--usb-port", help="For example COM15; found automatically with one keyboard")
    parser.add_argument("--print", action="store_true", help="Show the data instead of sending it")
    action = parser.add_mutually_exclusive_group()
    action.add_argument("--once", action="store_true", help="Update once and end")
    action.add_argument("--install", action="store_true", help="Run in the background from now on, also after each Windows login")
    action.add_argument("--uninstall", action="store_true", help="Stop the background program and remove it")
    action.add_argument("--status", action="store_true", help="Show whether the background program works")
    parser.add_argument("--codex-program", help=argparse.SUPPRESS)
    parser.add_argument("--claude-program", help=argparse.SUPPRESS)
    action.add_argument("--background", action="store_true", help=argparse.SUPPRESS)
    args = parser.parse_args()
    if args.background:
        return background(args)
    if args.install:
        return install(args)
    if args.status:
        return status()
    if args.uninstall:
        uninstall()
        print("已移除，不會再自動執行。")
        return 0
    last = None

    def report(note):
        nonlocal last
        if note != last:
            print(f"{datetime.now():%H:%M:%S} {note}", file=sys.stderr, flush=True)
            last = note

    if args.once:
        good, note = update(args)
        report(note)
        return 0 if good else 1
    run(args, report)


if __name__ == "__main__":
    if sys.version_info < (3, 10):
        sys.exit("Python 3.10 or later is needed.")
    for stream in (sys.stdout, sys.stderr):  # Both are None in the background.
        try:
            "已傳送".encode(getattr(stream, "encoding", None) or "utf-8")
        except UnicodeEncodeError:  # A pipe on a Windows in another language.
            stream.reconfigure(encoding="utf-8")
    try:
        sys.exit(main())
    except KeyboardInterrupt:
        pass
