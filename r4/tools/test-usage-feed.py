"""Give made-up Token Monitor answers to usage-feed.py and pass the result to the firmware's own reader."""
import importlib.util
import json
import os
import subprocess
import sys
import tempfile
import time
from datetime import date, datetime, timezone
from pathlib import Path
from types import SimpleNamespace

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
spec = importlib.util.spec_from_file_location("usage_feed", HERE / "usage-feed.py")
feed = importlib.util.module_from_spec(spec)
spec.loader.exec_module(feed)


def windows(now, *items):
    return [{"id": i, "label": i, "used_percent": used, "resets_at": left and now + left} for i, used, left in items]


now = int(time.time())
usage = {"claude": {"ok": True, "plan": "claude_max_20x", "windows": windows(now, ("5h", 54.5, 4560), ("weekly", 99.6, 600000), ("weekly_opus", 3, None))},
         "claude_b": {"ok": True, "plan": "max", "windows": windows(now, ("5h", 100, 18000), ("weekly", 100, 604800))},
         "codex": {"ok": True, "plan": "plus", "windows": windows(now, ("5h", 0, None), ("weekly", 100, 604800))},
         "accounts": [{"key": "claude", "provider": "claude", "label": "主帳號"}, {"key": "claude_b", "provider": "claude", "label": "B"},
                      {"key": "codex", "provider": "codex", "label": "Codex long name"}], "updated_at": now}
body = feed.page(usage, now)
assert [c["name"] for c in body["cards"]] == ["Claude", "B", "Codex long n"], body["cards"]
assert [(w["kind"], w["used"], w["left"]) for w in body["cards"][0]["windows"]] == [(0, 55, 4560), (1, 100, 600000)]
assert body["cards"][2]["windows"][0]["left"] is None
failed = feed.page({"claude": {"ok": False, "error": "offline"}, "codex": None, "updated_at": now}, now)
assert failed["cards"] == [{"name": "Claude", "ok": False, "windows": []}]
assert [feed.short(n) for n in (0, 999, 1000, 9960, 267518492, 999499999, 999600000, 37070192048, 5e15)] == \
    ["0", "999", "1.0K", "10K", "268M", "999M", "1.0B", "37B", "999.0T"]
noon = datetime(2026, 12, 30, 12).timestamp()  # A Wednesday.
buckets = [{"startDate": f"2026-12-{d}", "tokens": d * 1000000} for d in range(10, 30)]
limits = {"primary": {"usedPercent": 2, "windowDurationMins": 10080, "resetsAt": noon + 600}, "secondary": None}
late = feed.codex_card({"dailyUsageBuckets": buckets}, limits, noon)
assert (late["name"], late["ok"], late["windows"]) == ("Codex", True, [{"kind": 1, "used": 2, "left": 600}])
assert late["activity"]["yesterday"] and late["activity"]["totals"] == ["29M", "182M", "390M"], late["activity"]
assert len(late["activity"]["days"]) == 25 * 7 + 3 and late["activity"]["days"].endswith("0111112222233333444440"), late["activity"]
known = feed.codex_card({"dailyUsageBuckets": buckets + [{"startDate": "2026-12-30", "tokens": 5}]}, limits, noon)["activity"]
assert not known["yesterday"] and known["totals"][0] == "5" and known["days"][-1] == "1"
empty = feed.codex_card({"dailyUsageBuckets": None}, {"primary": None, "secondary": None}, noon)
assert set(empty["activity"]["days"]) == {"0"} and empty["activity"]["totals"] == ["0"] * 3
# Claude Code: the text of "/usage" and the transcripts.
answer = """You are currently using your subscription to power your Claude Code usage

Current session: 1% used \u00b7 26m of 5h \u00b7 resets Dec 30, 7:10pm (Asia/Taipei)
Current week (all models): 63% used \u00b7 day 1 of 7 \u00b7 resets Jan 4, 2027, 1am (Asia/Taipei)
Current week (Fable): 99% used \u00b7 resets Jan 4, 2027, 1am (Asia/Taipei)
"""
claude = feed.claude_card(answer, {date(2026, 12, 29): 5000000}, noon)
assert (claude["name"], claude["windows"]) == ("Claude", [{"kind": 0, "used": 1, "left": 25800}, {"kind": 1, "used": 63, "left": 392400}]), claude
assert not claude["activity"]["yesterday"] and claude["activity"]["totals"] == ["0", "5.0M", "5.0M"] and claude["activity"]["days"].endswith("40")
for text, left in (("resets Jan 2, 1:30am", 221400), ("resets 12am", 43200), ("resets 11am", 82800), ("resets Foo 2, 1am", None), ("", None)):
    at = feed.claude_reset(text, noon)
    assert (at and at - noon) == left, (text, at and at - noon)
try:
    feed.claude_card("You are using an API key", {}, noon)
    raise SystemExit("an answer without limits was accepted")
except ValueError:
    pass
with tempfile.TemporaryDirectory(prefix="kn-claude-") as folder:
    folder = Path(folder)
    def line(key, day, out, kind="assistant"):
        at = datetime(2026, 12, day, 12).astimezone(timezone.utc).strftime("%Y-%m-%dT%H:%M:%S.123Z")
        return json.dumps({"type": kind, "timestamp": at, "message": {"id": key, "usage": {"input_tokens": 1, "output_tokens": out, "cache_read_input_tokens": 100}}}) + "\n"
    (folder / "projects/a/b").mkdir(parents=True)
    old, new, store = folder / "projects/a/old.jsonl", folder / "projects/a/b/new.jsonl", folder / "days.json"
    old.write_text(line("m1", 10, 5) + line("m1", 10, 9) + "broken \"usage\" \"assistant\"\n" + line("m2", 10, 1))
    new.write_text(line("m1", 10, 9) + line("m3", 29, 4))
    store.write_text('{"2026-07-01": 7}')
    want = {date(2026, 7, 1): 7, date(2026, 12, 10): 110 + 102, date(2026, 12, 29): 105}
    assert feed.claude_days(folder / "projects", now, store) == want
    old.unlink()  # As Claude Code does after 30 days.
    new.write_text(line("m3", 29, 4) + line("m4", 29, 6))
    want[date(2026, 12, 29)] = 105 + 107
    assert feed.claude_days(folder / "projects", now, store) == want
    feed.DAYS.clear()
    assert feed.claude_days(folder / "projects", now, store) == want
# Both together. A failure is told during the setup and shown on the keyboard later.
feed.codex_read, codex_read = lambda program: ({"dailyUsageBuckets": buckets}, limits), feed.codex_read
feed.claude_read, claude_read = lambda program: answer, feed.claude_read
def ask(background, codex="codex", claude="claude"):
    args = SimpleNamespace(url=None, background=background, codex_program=codex, claude_program=claude)
    return feed.read(args), args.problems
feed.home = lambda: Path(tempfile.gettempdir()) / "kn-no-such-folder"
feed.claude_days = lambda root, now, store: {}
both, problems = ask(True)
assert [c["name"] for c in both["cards"]] == ["Claude", "Codex"] and all("activity" in c for c in both["cards"]) and not problems
assert len(json.dumps(both, separators=(",", ":"))) < 1500  # The keyboard takes 1700 bytes with the envelope.
assert [c["name"] for c in ask(True, claude=None)[0]["cards"]] == ["Codex"]
feed.claude_read = lambda program: ""
partly, problems = ask(True)
assert [c["ok"] for c in partly["cards"]] == [False, True] and "Claude" in problems[0]
setup, problems = ask(False)
assert [c["name"] for c in setup["cards"]] == ["Codex"] and "Claude" in problems[0]
try:
    ask(True, codex=None)
    raise SystemExit("an update without numbers was accepted")
except ValueError:
    pass
feed.codex_read, feed.claude_read = codex_read, claude_read
# A Codex that hangs is ended with everything it has started, and no kind of error leaves update().
if os.name == "nt":
    with tempfile.TemporaryDirectory(prefix="kn-codex-") as folder:
        fake = Path(folder) / "codex.cmd"
        fake.write_text(f'@"{sys.executable}" -c "import time; time.sleep(30)"\n')
        began = time.monotonic()
        try:
            feed.codex_read(str(fake), 2)
            raise SystemExit("a silent Codex was accepted")
        except (OSError, ValueError):
            assert time.monotonic() - began < 15
        began = time.monotonic()
        try:
            feed.claude_read(str(fake), 2)
            raise SystemExit("a silent Claude Code was accepted")
        except (OSError, ValueError):
            assert time.monotonic() - began < 15
feed.check = lambda port: None
feed.fetch = lambda url, path: {**usage, "claude": {"ok": True, "windows": [{"id": "5h", "used_percent": None}]}}
assert feed.update(SimpleNamespace(print=False, usb_port=None, url="http://x"))[0] is False
# Updates come at once after plugging in, then every 5 minutes, and after a minute when one has failed.
clock, sent, notes = [0], [], []
feed.time = SimpleNamespace(monotonic=lambda: clock[0], sleep=lambda s: clock.__setitem__(0, clock[0] + s))
def plugged():
    if clock[0] == 50:
        raise OSError("listing the ports has failed")
    return not 100 <= clock[0] < 200


feed.plugged = plugged
feed.update = lambda args: (sent.append(clock[0]), (clock[0] < 1000, "ok"))[1]
feed.run(SimpleNamespace(every=None, url=None, print=False, usb_port=None), notes.append, lambda: clock[0] > 1150)
assert sent == [0, 203, 503, 803, 1103], sent
assert notes.count("ok") == 5 and "等待鍵盤接上" in notes
if len(sys.argv) > 1:
    with tempfile.TemporaryDirectory(prefix="kn-usage-") as folder:
        path = Path(folder) / "body.json"
        for body in (body, failed, *({"at": "12:00", "cards": [card]} for card in (late, empty, claude)), both, partly):
            path.write_text(json.dumps(body, separators=(",", ":")), encoding="utf-8")
            subprocess.run([sys.argv[1], "--check", str(path)], check=True)
print("PASS: Token Monitor, Codex and Claude Code answers become pages that the firmware accepts")
