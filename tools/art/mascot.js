/*
 * mascot.js  -  Buddy moods, faces, accessories and weather FX
 */

/* ---------------------------------------------------------------- moods */
const MOODS = {
  sunny:   { expr: "happy",   acc: [],                   anim: "sway",    fx: "none",  birds: true },
  content: { expr: "smile",   acc: [],                   anim: "sway",    fx: "none",  lookUp: true },
  rain:    { expr: "smile",   acc: ["umbrella"],         anim: "bounce",  fx: "rain" },
  storm:   { expr: "scared",  acc: [],                   anim: "tremble", fx: "storm" },
  fog:     { expr: "squint",  acc: [],                   anim: "peer",    fx: "fog" },
  haze:    { expr: "worried", acc: ["mask"],             anim: "sway",    fx: "dust" },
  snow:    { expr: "joy",     acc: ["beanie", "scarf"],  anim: "bounce",  fx: "snow" },
  cold:    { expr: "cold",    acc: ["beanie", "scarf"],  anim: "shiver",  fx: "none",  breath: true },
  hot:     { expr: "hot",     acc: ["shades"],           anim: "droop",   fx: "none",  sweat: true },
  windy:   { expr: "brave",   acc: [],                   anim: "lean",    fx: "leaves" },
  sleep:   { expr: "sleep",   acc: ["nightcap"],         anim: "sleep",   fx: "stars", zzz: true, shooting: true },
  yawn:    { expr: "yawn",    acc: [],                   anim: "stretch", fx: "none" },
  /* indoor air (not weather): the confirmed bedroom AQI overrides the weather face */
  stuffy:  { expr: "stuffy",  acc: [],                   anim: "droop",   fx: "none" },
  choke:   { expr: "choke",   acc: [],                   anim: "droop",   fx: "none",  sweat: true },
};

/* theme → mood */
const THEME_MOOD = {
  "clear-day": "sunny", "partly-day": "sunny", "cloudy-day": "content", "rain-day": "rain", "storm-day": "storm",
  "fog-day": "fog", "haze-day": "haze", "snow-day": "snow", "dawn": "yawn", "dusk": "content",
  "clear-night": "sleep", "partly-night": "sleep", "cloudy-night": "sleep", "rain-night": "sleep",
};

/* ---------------------------------------------------------------- faces + accessories (face space 200 x 250, mapped onto the disc by SUN_FACE_T) */
const INK = "#23332A";
const EXPR = {
  eyesOpen: `<ellipse cx="84" cy="104" rx="6.5" ry="8.5" fill="${INK}"/><ellipse cx="116" cy="104" rx="6.5" ry="8.5" fill="${INK}"/>
             <circle cx="86.2" cy="100.6" r="2.4" fill="#fff"/><circle cx="118.2" cy="100.6" r="2.4" fill="#fff"/>`,
  happy:   { eyes: "open", mouth: `<path d="M90 117 Q100 132 110 117 Z" fill="#6B2B2B"/><ellipse cx="100" cy="125" rx="5" ry="3" fill="#FF8FA3"/>` },
  smile:   { eyes: "open", mouth: `<path d="M93 119 Q100 126 107 119" stroke="${INK}" stroke-width="2.6" fill="none" stroke-linecap="round"/>` },
  joy:     { eyes: `<path d="M78 107 Q84 97 90 107 M110 107 Q116 97 122 107" stroke="${INK}" stroke-width="3.2" fill="none" stroke-linecap="round"/>`,
             mouth: `<path d="M90 116 Q100 134 110 116 Z" fill="#6B2B2B"/><ellipse cx="100" cy="126" rx="5.5" ry="3.5" fill="#FF8FA3"/>` },
  scared:  { eyes: `<ellipse cx="84" cy="104" rx="8" ry="10" fill="#fff"/><ellipse cx="116" cy="104" rx="8" ry="10" fill="#fff"/>
                    <circle cx="84" cy="106" r="4" fill="${INK}"/><circle cx="116" cy="106" r="4" fill="${INK}"/>
                    <path d="M75 88 Q83 83 91 88 M109 88 Q117 83 125 88" stroke="${INK}" stroke-width="2.6" fill="none" stroke-linecap="round"/>`,
             mouth: `<path d="M90 124 q2.5 -4 5 0 q2.5 4 5 0 q2.5 -4 5 0 q2.5 4 5 0" stroke="${INK}" stroke-width="2.4" fill="none" stroke-linecap="round"/>` },
  squint:  { eyes: `<path d="M78 105 h12 M110 105 h12" stroke="${INK}" stroke-width="3.4" stroke-linecap="round"/>
                    <path d="M108 94 Q116 89 124 93" stroke="${INK}" stroke-width="2.4" fill="none" stroke-linecap="round"/>`,
             mouth: `<path d="M94 121 q6 2 12 -1" stroke="${INK}" stroke-width="2.6" fill="none" stroke-linecap="round"/>` },
  worried: { eyes: "open", brows: `<path d="M76 93 L90 97 M124 93 L110 97" stroke="${INK}" stroke-width="2.6" stroke-linecap="round"/>`, mouth: "" },
  cold:    { eyes: `<path d="M79 99 L88 104.5 L79 110 M121 99 L112 104.5 L121 110" stroke="${INK}" stroke-width="3.2" fill="none" stroke-linecap="round" stroke-linejoin="round"/>`,
             mouth: `<rect x="90" y="117" width="20" height="9" rx="3" fill="#fff" stroke="${INK}" stroke-width="2"/><path d="M95 117v9M100 117v9M105 117v9" stroke="${INK}" stroke-width="1.4"/>`,
             cheeks: "#9FD0FF" },
  hot:     { eyes: `<path d="M78 103 a6 6 0 0 0 12 0 z M110 103 a6 6 0 0 0 12 0 z" fill="${INK}"/>`,
             mouth: `<path d="M92 119 Q100 125 108 119" stroke="${INK}" stroke-width="2.6" fill="none" stroke-linecap="round"/><path d="M98 122 q4 9 8 0 z" fill="#FF7A8F"/>` },
  brave:   { eyes: "open", brows: `<path d="M77 93 L90 96 M123 93 L110 96" stroke="${INK}" stroke-width="2.6" stroke-linecap="round"/>`,
             mouth: `<path d="M92 120 Q100 124 108 120" stroke="${INK}" stroke-width="2.6" fill="none" stroke-linecap="round"/>` },
  sleep:   { eyes: `<path d="M78 103 Q84 110 90 103 M110 103 Q116 110 122 103" stroke="${INK}" stroke-width="3" fill="none" stroke-linecap="round"/>`,
             mouth: `<ellipse cx="100" cy="121" rx="3" ry="3.6" fill="none" stroke="${INK}" stroke-width="2.2"/>` },
  yawn:    { eyes: `<path d="M78 104 Q84 99 90 104 M110 104 Q116 99 122 104" stroke="${INK}" stroke-width="3" fill="none" stroke-linecap="round"/>`,
             mouth: `<ellipse cx="100" cy="123" rx="6.5" ry="8.5" fill="#6B2B2B"/><ellipse cx="100" cy="128" rx="4" ry="2.4" fill="#FF8FA3"/>` },
  /* stuffy room: heavy lids, a queasy mouth, sickly cheeks */
  stuffy:  { eyes: `<path d="M78 103 a6 6 0 0 0 12 0 z M110 103 a6 6 0 0 0 12 0 z" fill="${INK}"/>
                    <path d="M76.5 102.5 h15 M108.5 102.5 h15" stroke="${INK}" stroke-width="2.8" stroke-linecap="round"/>`,
             brows: `<path d="M76 95 Q83 90 90 91 M124 95 Q117 90 110 91" stroke="${INK}" stroke-width="2.4" fill="none" stroke-linecap="round"/>`,
             mouth: `<path d="M90 124 q2.5 -4 5 -1.5 q2.5 2.5 5 0 q2.5 -2.5 5 0 q2.5 2.5 5 1.5" stroke="${INK}" stroke-width="2.6" fill="none" stroke-linecap="round"/>`,
             cheeks: "#A9CF6A" },
  /* bad air: eyes squeezed shut, gasping, short of breath (bluish cheeks) */
  choke:   { eyes: `<path d="M78 99 L88 104.5 L78 110 M122 99 L112 104.5 L122 110" stroke="${INK}" stroke-width="3.2" fill="none" stroke-linecap="round" stroke-linejoin="round"/>`,
             brows: `<path d="M75 90 Q83 91 89 95 M125 90 Q117 91 111 95" stroke="${INK}" stroke-width="2.6" fill="none" stroke-linecap="round"/>`,
             mouth: `<ellipse cx="100" cy="123" rx="7" ry="9" fill="#6B2B2B"/><path d="M95.5 127 q4.5 11 9 0 z" fill="#FF7A8F"/>`,
             cheeks: "#8FA0E6" },
};

const ACC = {
  shades: `<g><rect x="72" y="95" width="25" height="17" rx="7" fill="#1F2A3A"/><rect x="103" y="95" width="25" height="17" rx="7" fill="#1F2A3A"/>
            <path d="M97 101 h6" stroke="#1F2A3A" stroke-width="3"/><path d="M77 99 l6 -1" stroke="#fff" stroke-width="2" stroke-linecap="round" opacity=".6"/>
            <path d="M108 99 l6 -1" stroke="#fff" stroke-width="2" stroke-linecap="round" opacity=".6"/></g>`,
  mask:   `<g><path d="M54 112 L78 116 M146 112 L122 116" stroke="#DDE8F2" stroke-width="2"/>
            <rect x="77" y="111" width="46" height="27" rx="11" fill="#F1F7FC"/><path d="M82 119 h36 M82 125 h36 M82 131 h36" stroke="#C9D9E8" stroke-width="1.6"/></g>`,
  beanie: `<g><path d="M53 74 Q56 36 100 34 Q144 36 147 74 Z" fill="#FF7A6B"/><rect x="50" y="66" width="100" height="16" rx="8" fill="#E65A4C"/>
            <path d="M60 70v8M70 70v8M80 70v8M90 70v8M100 70v8M110 70v8M120 70v8M130 70v8M140 70v8" stroke="#C94A3E" stroke-width="2"/>
            <circle cx="100" cy="32" r="10" fill="#fff"/></g>`,
  scarf:  `<g><path d="M51 136 Q100 152 149 136 L150 150 Q100 166 50 150 Z" fill="#FFC145"/>
            <path d="M62 146 l6 -11 M80 152 l5 -12 M100 155 l3 -13 M120 152 l2 -12 M138 146 l0 -11" stroke="#F29E2E" stroke-width="3"/>
            <path d="M64 148 L58 178 L72 180 L76 150 Z" fill="#FFC145"/><path d="M59 172 h13" stroke="#F29E2E" stroke-width="3"/></g>`,
  nightcap: `<g><path d="M56 70 Q60 38 100 36 Q140 40 150 62 Q168 82 172 108 Q160 92 146 74 Z" fill="#8C9BFF"/>
            <rect x="52" y="64" width="98" height="14" rx="7" fill="#E9ECFF"/><circle cx="172" cy="110" r="8" fill="#E9ECFF"/></g>`,
};

/* ---------------------------------------------------------------- engine */
const rnd = (s => () => (s = (s * 16807) % 2147483647) / 2147483647)(12345);
const NS = "http://www.w3.org/2000/svg";
const el = (tag, attrs, parent) => { const e = document.createElementNS(NS, tag); for (const k in attrs) e.setAttribute(k, attrs[k]); parent && parent.appendChild(e); return e; };
const tri = (t, p) => 1 - Math.abs(((t / p) % 1) * 2 - 1);  // 0..1..0 triangle
const fade = x => Math.max(0, Math.min(1, x / 70));       // particles fade in at the stage's left edge

/* ---------------------------------------------------------------- in-card cloud deck
 * Clouds drift with the wind; rain / snow / the bolt fall from under them. */
const CLOUD_PUFFS = [[17, -10, 13], [35, -23, 19], [57, -30, 22], [76, -19, 16], [89, -8, 10]];   /* unit cloud, width 100, base y 0 */
const CLOUD_PAL = {
  light: ["#FFFFFF", "#D3DCE8"], rain: ["#C3CDDD", "#7E8DA7"], storm: ["#807CA6", "#44426A"],
  night: ["#58637F", "#323B54"], snow: ["#F6F8FC", "#C6D1DF"], flash: ["#FFFFFF", "#C9C2F0"],
};
const CARD_SKY = {
  "cloudy-day": { deck: "light" }, "rain-day": { deck: "rain", precip: "rain" }, "storm-day": { deck: "storm", precip: "storm" },
  "snow-day": { deck: "snow", precip: "snow" }, "cloudy-night": { deck: "night" }, "rain-night": { deck: "night", precip: "rain_dim" },
};
const MOOD_SKY = { rain: "rain-day", storm: "storm-day", snow: "snow-day" };   /* sheets without a theme */
const cardSky = (wx, mood) => CARD_SKY[wx] ?? CARD_SKY[MOOD_SKY[mood]] ?? null;

function cloudShape(parent) {
  const g = el("g", {}, parent);
  el("rect", { x: 6, y: -14, width: 88, height: 14, rx: 7 }, g);
  CLOUD_PUFFS.forEach(([cx, cy, r]) => el("circle", { cx, cy, r }, g));
  return g;
}

function buildClouds(fxSvg, sky, w, h) {
  const defs = el("defs", {}, fxSvg);
  for (const [k, [a, b]] of Object.entries(CLOUD_PAL)) {
    const g = el("linearGradient", { id: "cl-" + k, x1: 0, y1: -48, x2: 0, y2: 4, gradientUnits: "userSpaceOnUse" }, defs);
    el("stop", { offset: 0, "stop-color": a }, g); el("stop", { offset: 1, "stop-color": b }, g);
  }
  const wind = FIX?.out?.wind ?? 8, dir = Math.sin(((FIX?.out?.wdir ?? 315) + 180) * Math.PI / 180) >= 0 ? 1 : -1;
  const v = 8 + wind * 0.6;
  const dense = !!sky.precip;
  /* [width, base y, speed factor, opacity, phase 0..1] — back layer first */
  const spec = dense
    ? [[110, 44, 0.55, 0.5, 0.15], [96, 38, 0.55, 0.5, 0.65], [152, 70, 1, 0.97, 0.0], [134, 62, 1, 0.97, 0.36], [146, 72, 1, 0.97, 0.7]]
    : [[100, 44, 0.55, 0.5, 0.5], [142, 70, 1, 0.92, 0.1], [116, 60, 1, 0.92, 0.62]];
  const back = el("g", {}, fxSvg), dropsG = el("g", {}, fxSvg), boltG = el("g", {}, fxSvg), front = el("g", {}, fxSvg);
  const C = spec.map(([cw, base, sf, op, ph]) => {
    const g = el("g", {}, sf < 1 ? back : front), shape = cloudShape(g);
    shape.setAttribute("fill", `url(#cl-${sky.deck})`);
    return { cw, base, sf, op, ph, g, shape, x: 0, a: 0 };
  });
  const P = [];
  const per = { rain: 8, storm: 11, rain_dim: 6, snow: 9 }[sky.precip] || 0;
  C.filter(c => c.sf === 1).forEach(c => {
    for (let i = 0; i < per; i++) {
      const snow = sky.precip === "snow", heavy = sky.precip === "storm";
      P.push({ c, snow, off: (0.12 + 0.76 * rnd()) * c.cw, y0: rnd() * 400, ph: rnd() * 6,
        v: snow ? 28 + rnd() * 22 : (heavy ? 620 : 430) + rnd() * 120, l: 14 + rnd() * 8, s: heavy ? 0.3 : 0.14,
        k: sky.precip === "rain_dim" ? 0.4 : snow ? 0.9 : 0.6, r: 1.8 + rnd() * 2,
        e: snow ? el("circle", { fill: "#fff" }, dropsG) : el("line", { stroke: "#D6EBFF", "stroke-width": 2, "stroke-linecap": "round" }, dropsG) });
    }
  });
  const bolt = sky.precip === "storm" ? el("path", { d: "M128 0 L114 44 L124 45 L106 96 L138 36 L127 35 L140 0 Z", fill: "#FFE27A" }, boltG) : null;
  return t => {
    const flash = bolt && stormFlash(t);
    for (const c of C) {
      const L = w + c.cw + 40, u = (c.ph * L + v * c.sf * t) % L;
      c.x = dir > 0 ? u - c.cw - 20 : w + 20 - u;
      const mid = c.x + c.cw / 2;
      c.a = Math.max(0, Math.min(1, (mid - 30) / 120));          /* dissolve before the text column */
      c.g.setAttribute("transform", `translate(${c.x} ${c.base}) scale(${c.cw / 100})`);
      c.g.setAttribute("opacity", c.op * c.a);
      if (bolt) c.shape.setAttribute("fill", flash && c.sf === 1 ? "url(#cl-flash)" : `url(#cl-${sky.deck})`);
    }
    for (const p of P) {
      const top = p.c.base - 4, span = h - top + 20, dy = (p.y0 + p.v * t) % span, y = top + dy;
      if (p.snow) {
        const x = p.c.x + p.off + 7 * Math.sin(t * 1.6 + p.ph);
        p.e.setAttribute("cx", x); p.e.setAttribute("cy", y); p.e.setAttribute("r", p.r);
        p.e.setAttribute("opacity", p.k * p.c.a * fade(x) * Math.min(1, dy / 14));
      } else {
        const x = p.c.x + p.off + dir * dy * p.s;   /* rain slants with the wind */
        p.e.setAttribute("x1", x); p.e.setAttribute("y1", y); p.e.setAttribute("x2", x + dir * p.l * p.s); p.e.setAttribute("y2", y + p.l);
        p.e.setAttribute("opacity", p.k * p.c.a * fade(x));
      }
    }
    if (bolt) {   /* strike only from under a visible cloud, in the gap left of the flower */
      const src = flash && C.filter(c => c.sf === 1 && c.a > 0.5 && c.x + c.cw / 2 > 40 && c.x + c.cw / 2 < 210)
                           .sort((a, b) => b.a - a.a)[0];
      bolt.setAttribute("opacity", src ? 1 : 0);
      if (src) bolt.setAttribute("transform", `translate(${Math.max(-50, Math.min(20, src.x + src.cw / 2 - 123))} ${src.base - 16})`);
    }
  };
}

/* stage = fixed rect inside the card where particles live (one LVGL object) */
function buildFX(fxSvg, type, w, h) {
  const P = [];
  const add = (n, mk) => { for (let i = 0; i < n; i++) P.push(mk(i)); };
  if (type === "rain" || type === "storm") {
    const heavy = type === "storm";
    add(heavy ? 34 : 24, () => ({ k: "drop", x: rnd() * (w + 60), y0: rnd() * h, v: (heavy ? 640 : 440) + rnd() * 120, l: 14 + rnd() * 8, s: heavy ? 0.32 : 0.16,
      e: el("line", { stroke: "#D6EBFF", "stroke-width": 2, "stroke-linecap": "round" }, fxSvg) }));
  }
  if (type === "snow") add(26, () => ({ k: "flake", x: rnd() * w, y0: rnd() * h, v: 26 + rnd() * 26, a: 6 + rnd() * 8, f: 0.4 + rnd() * 0.6, r: 2 + rnd() * 2.2,
    e: el("circle", { fill: "#fff" }, fxSvg) }));
  if (type === "dust") add(18, () => ({ k: "mote", x: rnd() * w, y: 30 + rnd() * (h - 60), v: 8 + rnd() * 10, r: 1.4 + rnd() * 1.6, ph: rnd() * 6,
    e: el("circle", { fill: "#F1DDB8" }, fxSvg) }));
  if (type === "stars") add(14, () => ({ k: "star", x: 20 + rnd() * (w - 30), y: 14 + rnd() * h * 0.42, f: 0.2 + rnd() * 0.5, ph: rnd(), r: 1 + rnd() * 1.4,
    e: el("circle", { fill: "#FFF7DD" }, fxSvg) }));
  if (type === "fog") {
    const defs = el("defs", {}, fxSvg), g = el("radialGradient", { id: "fogg" }, defs);
    el("stop", { offset: "0", "stop-color": "#F4F7FA", "stop-opacity": ".8" }, g); el("stop", { offset: "1", "stop-color": "#F4F7FA", "stop-opacity": "0" }, g);
    [[120, 16, 0], [175, 22, 130], [235, 13, 260], [205, 18, 390], [150, 12, 520]].forEach(([y, v, x0]) =>
      P.push({ k: "band", y, v, x0, e: el("ellipse", { rx: 130, ry: 24, fill: "url(#fogg)" }, fxSvg) }));
  }
  if (type === "leaves") add(6, i => ({ k: "leaf", y: 40 + rnd() * (h - 120), v: 160 + rnd() * 80, x0: rnd() * w, ph: rnd() * 6,
    e: el("path", { d: "M0 0 Q6 -6 12 0 Q6 6 0 0 Z", fill: i % 2 ? "#8BD46B" : "#C7E35B" }, fxSvg) }));
  let bolt = null;
  if (type === "storm") bolt = el("path", { d: "M128 0 L114 44 L124 45 L106 96 L138 36 L127 35 L140 0 Z", fill: "#FFE27A" }, fxSvg);

  return t => {
    for (const p of P) {
      if (p.k === "drop") {
        const y = ((p.y0 + p.v * t) % (h + 40)) - 20, x = p.x - y * p.s;
        p.e.setAttribute("x1", x); p.e.setAttribute("y1", y); p.e.setAttribute("x2", x + p.l * p.s); p.e.setAttribute("y2", y + p.l);
        p.e.setAttribute("opacity", 0.6 * fade(x));
      } else if (p.k === "flake") {
        const y = ((p.y0 + p.v * t) % (h + 20)) - 10, x = p.x + p.a * Math.sin(2 * Math.PI * p.f * t + p.x);
        p.e.setAttribute("cx", x); p.e.setAttribute("cy", y); p.e.setAttribute("r", p.r); p.e.setAttribute("opacity", 0.9 * fade(x));
      } else if (p.k === "mote") {
        const x = (p.x + p.v * t) % w, y = p.y + 6 * Math.sin(t * 0.8 + p.ph);
        p.e.setAttribute("cx", x); p.e.setAttribute("cy", y); p.e.setAttribute("r", p.r); p.e.setAttribute("opacity", 0.6 * fade(x));
      } else if (p.k === "star") {
        p.e.setAttribute("cx", p.x); p.e.setAttribute("cy", p.y); p.e.setAttribute("r", p.r);
        p.e.setAttribute("opacity", (0.25 + 0.75 * (0.5 + 0.5 * Math.sin(2 * Math.PI * (p.f * t + p.ph)))) * fade(p.x));
      } else if (p.k === "band") {
        const x = ((p.x0 + p.v * t) % (w + 260)) - 130;
        p.e.setAttribute("cx", x); p.e.setAttribute("cy", p.y);
        p.e.setAttribute("opacity", Math.max(0, Math.min(1, (x - 130 + 40) / 120)));
      } else if (p.k === "leaf") {
        const x = ((p.x0 + p.v * t) % (w + 40)) - 20, y = p.y + 14 * Math.sin(t * 3 + p.ph);
        p.e.setAttribute("transform", `translate(${x} ${y}) rotate(${(t * 300 + p.ph * 60) % 360} 6 0)`); p.e.setAttribute("opacity", fade(x));
      }
    }
    if (bolt) bolt.setAttribute("opacity", stormFlash(t) ? 1 : 0);
  };
}
const stormFlash = t => { const c = t % 5.5; return (c > 1.0 && c < 1.12) || (c > 1.24 && c < 1.36); };


/* mascot motion: only rotate/translate/scale/opacity of parts */
function buildMascot(root, moodName, rig) {   /* rig = pivot points of the character (RIG_SUN) */
  const m = MOODS[moodName], q = id => root.querySelector("#" + id);
  const plant = q("m-plant"), eyes = q("m-eyes"), flower = q("m-flower"), armL = q("m-armL"), armR = q("m-armR"),
        sweat = q("m-sweat"), extra = q("m-extra");
  const zs = m.zzz ? [0, 1, 2].map(i => el("text", { "font-size": 16 + i * 4, "font-weight": 700, fill: "#fff", "font-family": "Figtree" }, extra)) : [];
  zs.forEach(z => z.textContent = "z");
  const puffs = m.breath ? [0, 1, 2].map(() => el("circle", { fill: "#fff" }, extra)) : [];
  const blinkable = EXPR[m.expr].eyes === "open";
  const S = (sx, sy, cx, cy) => `translate(${cx} ${cy}) scale(${sx} ${sy}) translate(${-cx} ${-cy})`;
  return t => {
    let rot = 0, dx = 0, dy = 0, sx = 1, sy = 1 + 0.015 * Math.sin(2 * Math.PI * t / 3);
    let aL = 0, aR = 0;
    switch (m.anim) {
      case "sway":    rot = 3 * Math.sin(2 * Math.PI * t / 3.2); break;
      case "bounce":  dy = -5 * Math.abs(Math.sin(Math.PI * t / 0.9)); rot = 2 * Math.sin(2 * Math.PI * t / 1.8); break;
      case "tremble": dx = 1.8 * Math.sin(2 * Math.PI * 9 * t); sy = 0.93; sx = 1.03; aL = 48; aR = -48; break;
      case "shiver":  dx = 1.6 * Math.sin(2 * Math.PI * 8 * t); aL = 30; aR = -30; break;
      case "peer":    rot = 7 * Math.sin(2 * Math.PI * t / 5); break;
      case "droop":   rot = 5 + 1.5 * Math.sin(2 * Math.PI * t / 4); sy = 0.96; aL = -18 + 18 * Math.sin(2 * Math.PI * 2.5 * t); break;
      case "lean":    rot = 9 + 3 * Math.sin(2 * Math.PI * t * 1.3); aL = 10; break;
      case "sleep":   rot = 5; sy = 1 + 0.03 * Math.sin(2 * Math.PI * t / 4); break;
      case "stretch": { const k = Math.max(0, Math.sin(2 * Math.PI * t / 5)); sy = 1 + 0.06 * k; aL = 45 * k; aR = -45 * k; break; }
    }
    plant.setAttribute("transform", `rotate(${rot} ${rig.plant}) translate(${dx} ${dy}) ${S(sx, sy, ...rig.body)}`);
    armL.setAttribute("transform", `rotate(${aL} ${rig.armL})`);
    if (!m.acc.includes("umbrella")) armR.setAttribute("transform", `rotate(${aR} ${rig.armR})`);
    const fb = rig.flowerBias ? rig.flowerBias(moodName, t) : 0;
    if (flower) flower.setAttribute("transform", `rotate(${fb + (m.anim === "lean" ? 18 : 0) + (rig.flowerWobble ?? 6) * Math.sin(2 * Math.PI * t / 2.1)} ${rig.flower})`);
    if (rig.tick) rig.tick(root, moodName, t);
    const blink = blinkable && (t % 4.2) < 0.13;
    const look = m.lookUp ? -3 : m.anim === "peer" ? 2.5 * Math.sin(2 * Math.PI * t / 5) : 0;
    eyes.setAttribute("transform", `translate(${m.anim === "peer" ? look : 0} ${m.lookUp ? look : 0}) ${blink ? S(1, 0.12, 100, 104) : ""}`);
    if (m.sweat) { const k = (t % 2) / 2; sweat.setAttribute("transform", `translate(0 ${k * 22})`); sweat.setAttribute("opacity", 1 - k); }
    zs.forEach((z, i) => { const k = ((t / 3 + i / 3) % 1); z.setAttribute("x", rig.zzz[0] + k * 22 + i * 4); z.setAttribute("y", rig.zzz[1] - k * 42); z.setAttribute("opacity", Math.sin(Math.PI * k)); });
    puffs.forEach((p, i) => { const k = ((t / 2.4 + i * 0.12) % 1); p.setAttribute("cx", rig.puff[0] + k * 30 + i * 6); p.setAttribute("cy", rig.puff[1] - k * 10 - i * 4);
      p.setAttribute("r", 3 + k * 7 - i); p.setAttribute("opacity", 0.55 * (1 - k) * (k < 0.6 ? 1 : 0.6)); });
  };
}

/* birds + shooting star: sparse sprites allowed to cross the whole card (tiny dirty rects) */
function buildSky(skySvg, m, w) {
  const out = [];
  if (m.birds) {
    const birds = [0, 1, 2].map(i => ({ dx: -i * 34, dy: i * 10 + (i === 2 ? -16 : 0), e: el("path", { stroke: "#26385A", "stroke-width": 2.4, fill: "none", "stroke-linecap": "round", "stroke-linejoin": "round", opacity: .75 }, skySvg) }));
    out.push(t => {
      const c = t % 12, k = c / 7;
      birds.forEach((b, i) => {
        const x = w * 0.42 + k * (w * 0.62) + b.dx, y = 44 - k * 26 + b.dy * 0.6 + 3 * Math.sin(t * 2 + i), up = Math.floor(t * 6 + i) % 2;
        b.e.setAttribute("d", up ? `M${x - 8} ${y - 1} Q${x - 4} ${y - 7} ${x} ${y} Q${x + 4} ${y - 7} ${x + 8} ${y - 1}` : `M${x - 8} ${y - 3} Q${x - 4} ${y + 2} ${x} ${y} Q${x + 4} ${y + 2} ${x + 8} ${y - 3}`);
        b.e.setAttribute("display", k <= 1 ? "inline" : "none");
      });
    });
  }
  if (m.shooting) {
    const defs = el("defs", {}, skySvg), g = el("linearGradient", { id: "ss", x1: 0, y1: 0, x2: 1, y2: 0 }, defs);
    el("stop", { offset: 0, "stop-color": "#fff", "stop-opacity": 0 }, g); el("stop", { offset: 1, "stop-color": "#fff", "stop-opacity": 1 }, g);
    const s = el("g", {}, skySvg), tail = el("rect", { width: 90, height: 2.4, rx: 1.2, fill: "url(#ss)" }, s), head = el("circle", { r: 2.6, fill: "#fff" }, s);
    head.setAttribute("cx", 90); head.setAttribute("cy", 1.2);
    out.push(t => {
      const c = t % 8, k = (c - 2) / 0.9;
      if (k < 0 || k > 1) { s.setAttribute("display", "none"); return; }
      s.setAttribute("display", "inline");
      s.setAttribute("transform", `translate(${w - 30 - k * 230} ${14 + k * 80}) rotate(160)`); s.setAttribute("opacity", Math.sin(Math.PI * k));
    });
  }
  return t => out.forEach(f => f(t));
}

/* run everything at a capped fps; ?t=<sec> renders one deterministic frame (video export) */
function runCard({ card, stage, sky, mascotBox, icon, moodName, fps = 20, rig, wx }) {
  const m = MOODS[moodName], cs = cardSky(wx, moodName);
  const sw = stage.clientWidth || +stage.getAttribute("width"), sh = stage.clientHeight || +stage.getAttribute("height");
  /* under a cloud deck: precipitation comes from the clouds; no stars or shooting star behind overcast */
  const fxType = cs ? (["rain", "storm", "snow", "stars"].includes(m.fx) ? "none" : m.fx) : m.fx;
  const fx = buildFX(stage, fxType, sw, sh), cl = cs ? buildClouds(stage, cs, sw, sh) : () => {};
  const mas = buildMascot(mascotBox, moodName, rig);
  const sk = buildSky(sky, cs ? { ...m, shooting: false } : m, +sky.getAttribute("width"));
  const stormy = cs ? cs.precip === "storm" : m.fx === "storm";
  const glassBase = getComputedStyle(card).backgroundColor;
  if (m.fx === "fog") stage.style.zIndex = 2;   /* fog drifts in front of the buddy */
  const frame = t => {
    fx(t); cl(t); mas(t); sk(t);
    if (icon) icon.style.transform = `translateY(${2.5 * Math.sin(2 * Math.PI * t / 3)}px)`;
    card.style.background = stormy && stormFlash(t) ? "rgba(255,255,255,.34)" : glassBase;
  };
  const fixed = new URLSearchParams(location.search).get("t");
  if (fixed !== null) { frame(+fixed); return; }
  let last = -1, t0 = performance.now();
  const loop = now => { if (now - last >= 1000 / fps) { last = now; frame((now - t0) / 1000); } requestAnimationFrame(loop); };
  requestAnimationFrame(loop);
}
