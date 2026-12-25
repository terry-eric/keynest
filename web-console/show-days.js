"use strict";
// Days on which the keyboard plays a program by itself. The same rules as r4/firmware/keyboard/main/show_days.c;
// r4/tools/test-show.py compares both.
const KnShowDays = ((Show, sounds, Scenes)=>{
  const OWN = 4, FILES = 4, DAY = 86400, FIRST = 2026;
  // Name, rule, days, program, melody, value, days to add, background and colours.
  const list = [
    ["跨年倒數", "DATE", 1, "COUNTDOWN", "AULD", 1231, 0, 0, [65256, 65535, 64774, 18079, 64377, 65256]],
    ["元旦", "DATE", 1, "FIREWORKS", "AULD", 101, 0, 0, [65256, 65535, 64774, 18079, 64377, 65256]],
    ["除夕", "LUNAR", 1, "FIREWORKS", "FESTIVE", 0, -1, 0, [63974, 65095, 64453, 65330, 63974, 65095]],
    ["春節", "LUNAR", 3, "FIREWORKS", "FESTIVE", 0, 0, 0, [63974, 65095, 64453, 65330, 63974, 65095]],
    ["元宵節", "LUNAR", 1, "CONFETTI", "FESTIVE", 0, 14, 20546, [64134, 65095, 64517, 65364, 64134, 65095]],
    ["情人節", "DATE", 1, "CONFETTI", "CANON", 214, 0, 16453, [64045, 64694, 65535, 63818, 65018, 64370]],
    ["兒童節", "DATE", 1, "CONFETTI", "CANON", 404, 0, 2540, [64042, 64774, 65256, 18224, 18079, 64377]],
    ["母親節", "SUNDAY", 1, "CONFETTI", "CANON", 5, 0, 20646, [64532, 65018, 65535, 64207, 65268, 64791]],
    ["端午節", "LUNAR", 1, "CONFETTI", "FESTIVE", 1, 0, 2438, [18224, 42895, 65256, 18073, 65535, 64774]],
    ["父親節", "DATE", 1, "CONFETTI", "CANON", 808, 0, 2280, [17599, 38559, 65535, 65256, 18079, 32191]],
    ["七夕", "LUNAR", 1, "CONFETTI", "MOON", 2, 0, 6280, [52511, 65020, 65535, 65263, 42495, 64633]],
    ["中秋節", "LUNAR", 1, "FIREWORKS", "MOON", 3, 0, 0, [65329, 65098, 65535, 64839, 52895, 65329]],
    ["國慶日", "DATE", 1, "FIREWORKS", "FESTIVE", 1010, 0, 0, [63975, 65535, 21535, 65095, 63975, 21535]],
    ["萬聖節", "DATE", 1, "CONFETTI", "SPOOKY", 1031, 0, 6212, [64514, 43676, 32487, 64837, 64288, 52191]],
    ["聖誕節", "DATE", 2, "CONFETTI", "JINGLE", 1224, 0, 388, [65535, 57670, 65535, 15947, 65162, 65535]],
  ];
  // Lunar New Year, Dragon Boat Festival, Qixi and Mid-Autumn from 2026.
  const lunar = [[217, 619, 819, 925], [206, 609, 808, 915], [126, 528, 826, 1003], [213, 616, 816, 922], [203, 605, 805, 912], [123, 624, 824, 1001], [211, 612, 812, 919], [131, 601, 801, 908], [219, 620, 820, 927], [208, 610, 810, 916], [128, 530, 828, 1004], [215, 618, 817, 924], [204, 607, 807, 913], [124, 527, 826, 1002], [212, 614, 814, 920], [201, 603, 803, 910], [122, 622, 822, 928], [210, 611, 811, 917], [130, 531, 731, 1005], [217, 619, 819, 925]];
  const COUNT = OWN + list.length, COUNTDOWN = OWN, SOUND_OFF = 1, SOUND_CLIP = 2, SOUND_TUNE = SOUND_CLIP + FILES, TUNE = sounds.findIndex(s=>s[0] === "BIRTHDAY"), SOUNDS = SOUND_TUNE + sounds.length - TUNE;
  const number = (year, month, date)=>Date.UTC(year, month - 1, date) / 864e5, whole = (v, low, high)=>Number.isInteger(v) && v >= low && v <= high;
  const longest = (year, month)=>new Date(Date.UTC(year, month, 0)).getUTCDate();
  const name = day=>day < OWN ? "自訂日子 " + (day + 1) : list[day - OWN][0];
  function defaults() {
    return {volume:40, hourly:1, from:9, to:22, seconds:20, show:[...Array(OWN).fill(Show.ID.CONFETTI), ...list.map(d=>Show.ID[d[3]])], sound:Array(COUNT).fill(0), month:Array(OWN).fill(0), date:Array(OWN).fill(0), mine:Array(COUNT).fill(0)};
  }
  function issue(p) {
    const bytes = (v, n)=>Array.isArray(v) && v.length === n && v.every(b=>whole(b, 0, 255));
    if (!p || !bytes(p.show, COUNT) || !bytes(p.sound, COUNT) || !bytes(p.month, OWN) || !bytes(p.date, OWN) || p.mine && (!bytes(p.mine, COUNT) || p.mine.some(v=>v > 1))) return "節日設定格式不正確。";
    if (!whole(p.volume, 0, 100)) return "音量請填 0 到 100。";
    if (!whole(p.hourly, 0, 1) || !whole(p.from, 0, 23) || !whole(p.to, 1, 24) || p.from >= p.to) return "結束時間要比開始時間晚。";
    if (!whole(p.seconds, 5, 120)) return "節日節目請填 5 到 120 秒。";
    if (p.show.some(id=>id >= Show.ID.CHOICES || Show.isGame(id) || id === Show.ID.DECIDE) || p.show[COUNTDOWN] && p.show[COUNTDOWN] !== Show.ID.COUNTDOWN) return "節日不能播放遊戲。";
    if (p.sound.some(v=>v >= SOUNDS)) return "節日音效設定不正確。";
    for (let i = 0; i < OWN; i++) if (p.month[i] ? !whole(p.month[i], 1, 12) || !whole(p.date[i], 1, longest(2028, p.month[i])) : p.date[i]) return `「${name(i)}」的日期不存在。`;
    return "";
  }
  // Days since 1970, or -1.
  function first(p, day, year) {
    if (day < OWN) return p.month[day] ? number(year, p.month[day], Math.min(p.date[day], longest(year, p.month[day]))) : -1;
    const [, rule, , , , value, add] = list[day - OWN];
    if (rule === "DATE") return number(year, Math.trunc(value / 100), value % 100);
    if (rule === "SUNDAY") { const start = number(year, value, 1); return start + (7 - (start + 4) % 7) % 7 + 7; }
    const v = lunar[year - FIRST]?.[value];
    return v ? number(year, Math.trunc(v / 100), v % 100) + add : -1;
  }
  const length = day=>day < OWN ? 1 : list[day - OWN][2];
  function today(p, local) {
    const now = Math.floor(local / DAY), year = new Date(now * 864e5).getUTCFullYear();
    for (let i = 0; i < COUNT; i++) {
      if (i === COUNTDOWN || !p.show[i]) continue;
      const start = first(p, i, year);
      if (start >= 0 && now >= start && now < start + length(i)) return i;
    }
    return COUNT;
  }
  // The first day from now on, as days since 1970. A holiday that lasts longer counts until its end.
  function next(p, day, local) {
    const now = Math.floor(local / DAY), year = new Date(now * 864e5).getUTCFullYear();
    for (const y of [year, year + 1]) { const start = first(p, day, y); if (start >= 0 && start + length(day) > now) return start; }
    return -1;
  }
  // What is heard: a melody, the sound of a clip, and the program's own effects and clip sound.
  function music(p, day, audio) {
    const sound = p.sound[day];
    if (sound === SOUND_OFF) return {tune:0, clip:-1, effects:false, track:false};
    if (sound >= SOUND_TUNE) return {tune:TUNE + sound - SOUND_TUNE, clip:-1, effects:true, track:false};
    if (sound >= SOUND_CLIP) return {tune:0, clip:sound - SOUND_CLIP, effects:false, track:false};
    return {tune:audio ? 0 : day < OWN ? TUNE : Show.FX[list[day - OWN][4]], clip:-1, effects:true, track:true};
  }
  const theme = day=>day < OWN ? null : {back:list[day - OWN][7], colors:list[day - OWN][8]};
  const greeting = day=>day < OWN ? null : Show.greetings[day === COUNTDOWN ? 0 : day - OWN - 1];
  // The painted scene that a day plays instead of its built-in program, or 0.
  const scene = (day, show)=>show !== defaults().show[day] ? 0 : day < OWN ? Scenes.ID.PARTY : day === COUNTDOWN ? Scenes.ID.COUNT : Scenes.ID.NEW_YEAR + day - COUNTDOWN - 1;
  return {OWN, COUNT, COUNTDOWN, SOUND_OFF, SOUND_CLIP, SOUND_TUNE, TUNE, name, defaults, issue, first, length, today, next, music, theme, greeting, scene};
})(typeof module === "object" && module.exports ? require("./show-engine.js") : KnShow, typeof module === "object" && module.exports ? require("./show-sounds.js") : KN_SHOW_SOUNDS, typeof module === "object" && module.exports ? require("./show-scene.js") : KnScene);
if (typeof module === "object" && module.exports) module.exports = KnShowDays;
