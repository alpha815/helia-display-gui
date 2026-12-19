/*
 * lib.js  -  Shared art kit: fixture data, icons, small components
 */

/* ------------------------------------------------------------ fixture */
const FIX = {
  place: "London",
  now: { time: "11:08", greet: "Good morning", date: "Sunday, 6 December" },
  out: {
    temp: 8, cond: "Partly cloudy", icon: "partly-day", feels: 7, hi: 10, lo: 5,
    hum: 82, press: 1018, pressTrend: "rising", wind: 8, gust: 14, wdir: 315, wdirName: "NW",
    dew: 5, vis: 10, rainToday: 0.0, lux: 14000, sunrise: "07:51", sunset: "15:53",
    aqi: 1, aqiText: "Good", aqiDot: "#4CD964", pm25: 11, yesterday: +1,
  },
  slots: [
    { t: "Now",   icon: "partly-day",   temp: 8,  pop: 1 },
    { t: "12:00", icon: "partly-day",   temp: 9,  pop: 1 },
    { t: "15:00", icon: "sun",          temp: 10, pop: 0 },
    { t: "18:00", icon: "moon",         temp: 8,  pop: 0 },
    { t: "21:00", icon: "moon",         temp: 7,  pop: 2 },
    { t: "00:00", icon: "partly-night", temp: 7,  pop: 5 },
    { t: "03:00", icon: "cloudy",       temp: 6,  pop: 20 },
    { t: "06:00", icon: "rain",         temp: 6,  pop: 39 },
    { t: "09:00", icon: "partly-day",   temp: 7,  pop: 10 },
  ],
  days: [
    { d: "Today", icon: "partly-day", hi: 10, lo: 5, pop: 5,  cond: "Partly cloudy" },
    { d: "Mon",   icon: "rain",       hi: 9,  lo: 6, pop: 45, cond: "Light rain" },
    { d: "Tue",   icon: "partly-day", hi: 9,  lo: 5, pop: 10, cond: "Partly cloudy" },
    { d: "Wed",   icon: "sun",        hi: 9,  lo: 4, pop: 0,  cond: "Sunny" },
    { d: "Thu",   icon: "sun",        hi: 8,  lo: 3, pop: 0,  cond: "Sunny" },
  ],
  summary: "Partly cloudy today with a high of 10°. Light rain likely early Monday.",
  room: { name: "Bedroom", temp: 22.4, hum: 45, co2: 640, pm25: 8, aqi: 33, status: "Fresh air", note: "Great for sleep" },
};

/* ------------------------------------------------------------ weather icons (baked to PNG for LVGL) */
let _gid = 0;
const CLOUD = "M18 50h30a10.5 10.5 0 0 0 1.2-20.9A14 14 0 0 0 22.5 25.4A12.6 12.6 0 0 0 18 50z";

function wx(name, size = 64) {
  const id = "g" + (++_gid);
  const defs = `
    <radialGradient id="${id}s" cx="38%" cy="35%" r="70%"><stop offset="0" stop-color="#FFE68A"/><stop offset="1" stop-color="#F6A623"/></radialGradient>
    <radialGradient id="${id}h" cx="50%" cy="50%" r="50%"><stop offset="0.55" stop-color="#FFD45C" stop-opacity=".45"/><stop offset="1" stop-color="#FFD45C" stop-opacity="0"/></radialGradient>
    <linearGradient id="${id}c" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#FFFFFF"/><stop offset="1" stop-color="#D3DFEF"/></linearGradient>
    <linearGradient id="${id}d" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#E4EAF3"/><stop offset="1" stop-color="#9AA8BE"/></linearGradient>
    <linearGradient id="${id}m" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#FFF3C4"/><stop offset="1" stop-color="#F1C863"/></linearGradient>
    <radialGradient id="${id}g" cx="50%" cy="50%" r="50%"><stop offset="0.5" stop-color="#FFE9A8" stop-opacity=".35"/><stop offset="1" stop-color="#FFE9A8" stop-opacity="0"/></radialGradient>
    <mask id="${id}k"><rect width="64" height="64" fill="#fff"/><circle cx="43" cy="20" r="13" fill="#000"/></mask>`;
  const sun = (cx, cy, r) => `<circle cx="${cx}" cy="${cy}" r="${r * 1.55}" fill="url(#${id}h)"/><circle cx="${cx}" cy="${cy}" r="${r}" fill="url(#${id}s)"/>`;
  const moon = (tx = 0, ty = 0, sc = 1) => `<g transform="translate(${tx} ${ty}) scale(${sc})"><circle cx="30" cy="31" r="24" fill="url(#${id}g)"/><circle cx="32" cy="30" r="16" fill="url(#${id}m)" mask="url(#${id}k)"/></g>`;
  const cloud = (dark, tx = 0, ty = 0, sc = 1) => `<path d="${CLOUD}" transform="translate(${tx} ${ty}) scale(${sc})" fill="url(#${id}${dark ? "d" : "c"})"/>`;
  const drops = (n = 3) => Array.from({ length: n }, (_, i) =>
    `<path d="M${22 + i * 10} 54l-3 6" stroke="#6FB8FF" stroke-width="3.2" stroke-linecap="round"/>`).join("");
  let body = "";
  switch (name) {
    case "sun": body = sun(32, 32, 15); break;
    case "moon": body = moon(); break;
    case "partly-day": body = sun(24, 22, 12) + cloud(false, 4, 4, 0.95); break;
    case "partly-night": body = moon(-8, -8, 0.8) + cloud(false, 4, 4, 0.95); break;
    case "cloudy": body = cloud(false, -6, -4, 0.85) + cloud(true, 4, 4, 0.95); break;
    case "rain": body = cloud(true, 0, -6, 1) + drops(3); break;
    case "showers": body = sun(24, 18, 11) + cloud(true, 4, -2, 0.95) + drops(3); break;
    case "thunder": body = cloud(true, 0, -6, 1) + `<path d="M33 42l-7 11h6l-3 9 10-13h-6l4-7z" fill="#FFC83D"/>`; break;
    case "snow": body = cloud(false, 0, -6, 1) + [22, 32, 42].map(x => `<circle cx="${x}" cy="56" r="2.6" fill="#fff"/>`).join(""); break;
    case "haze": body = `<g opacity=".8">${sun(32, 24, 13)}</g>` + [40, 48, 56].map((y, i) => `<path d="M${10 + i * 4} ${y}h${44 - i * 8}" stroke="#E9DCC6" stroke-width="3.4" stroke-linecap="round"/>`).join(""); break;
    case "unknown": body = `<g opacity=".5">${cloud(false, 0, -2, 1)}</g>` +
      `<path d="M28.4 31.2a4.2 4.2 0 1 1 5.9 3.8c-1.3.6-2.3 1.6-2.3 3v.9" fill="none" stroke="#fff" stroke-width="3.2" stroke-linecap="round"/><circle cx="32" cy="44.4" r="2" fill="#fff"/>`; break;
    case "fog": body = cloud(false, 0, -8, 1) + [48, 55].map((y, i) => `<path d="M${14 + i * 6} ${y}h${34 - i * 8}" stroke="#E4ECF6" stroke-width="3.4" stroke-linecap="round"/>`).join(""); break;
  }
  return `<svg width="${size}" height="${size}" viewBox="0 0 64 64"><defs>${defs}</defs>${body}</svg>`;
}

/* ------------------------------------------------------------ line icons (symbol font on LVGL) */
const LI = {
  pin: '<path d="M12 21s-6.5-5.6-6.5-11.2a6.5 6.5 0 0 1 13 0C18.5 15.4 12 21 12 21z"/><circle cx="12" cy="9.8" r="2.3"/>',
  wifi: '<path d="M2.5 9a14 14 0 0 1 19 0M5.8 12.6a9 9 0 0 1 12.4 0M9.2 16.1a4 4 0 0 1 5.6 0"/><circle cx="12" cy="19.4" r=".9" fill="currentColor"/>',
  cloudok: '<path d="M7 18h10a4 4 0 0 0 .6-8 6 6 0 0 0-11.4 1.6A3.3 3.3 0 0 0 7 18z"/><path d="M9.6 13.6l1.7 1.7 3.2-3.3"/>',
  gear: '<path d="M9.74 5.06L10.02 1.79A10.4 10.4 0 0 1 13.98 1.79L14.26 5.06A7.3 7.3 0 0 1 16.88 6.58L19.85 5.18A10.4 10.4 0 0 1 21.83 8.61L19.14 10.48A7.3 7.3 0 0 1 19.14 13.52L21.83 15.39A10.4 10.4 0 0 1 19.85 18.82L16.88 17.42A7.3 7.3 0 0 1 14.26 18.94L13.98 22.21A10.4 10.4 0 0 1 10.02 22.21L9.74 18.94A7.3 7.3 0 0 1 7.12 17.42L4.15 18.82A10.4 10.4 0 0 1 2.17 15.39L4.86 13.52A7.3 7.3 0 0 1 4.86 10.48L2.17 8.61A10.4 10.4 0 0 1 4.15 5.18L7.12 6.58A7.3 7.3 0 0 1 9.74 5.06z"/><circle cx="12" cy="12" r="3"/>',
  drop: '<path d="M12 3.2s-6 6.6-6 11a6 6 0 0 0 12 0c0-4.4-6-11-6-11z"/>',
  wind: '<path d="M3 9h11a3 3 0 1 0-3-3M3 15h15a3 3 0 1 1-3 3M3 12h7"/>',
  gauge: '<path d="M4.5 17a8.5 8.5 0 1 1 15 0"/><path d="M12 13l3.5-4"/>',
  thermo: '<path d="M10 4a2 2 0 0 1 4 0v9.5a4 4 0 1 1-4 0z"/><path d="M12 9v6"/>',
  bed: '<path d="M3 18V7M3 14h18v4M21 14v-2.5A2.5 2.5 0 0 0 18.5 9H11v5"/><circle cx="7" cy="11" r="1.8"/>',
  umbrella: '<path d="M3 12a9 9 0 0 1 18 0z"/><path d="M12 12v6.5a2 2 0 0 1-4 0"/>',
  shirt: '<path d="M8 4l-5 3 2 4 2-1v10h10V10l2 1 2-4-5-3a4 4 0 0 1-8 0z"/>',
  window: '<rect x="4" y="3.5" width="16" height="17" rx="2"/><path d="M12 3.5v17M4 12h16"/>',
  moon: '<path d="M19.5 14.5A8 8 0 0 1 9.5 4.5a8 8 0 1 0 10 10z"/>',
  leaf: '<path d="M5 19c0-8 5-13 14-14-1 9-6 14-14 14z"/><path d="M5 19l7-7"/>',
  sunrise: '<path d="M4 18h16M7.5 18a4.5 4.5 0 0 1 9 0M12 4v5M9.5 6.5L12 4l2.5 2.5M4.5 13l1.6 1M19.5 13l-1.6 1"/>',
  sunset: '<path d="M4 18h16M7.5 18a4.5 4.5 0 0 1 9 0M12 4v5M9.5 6.5L12 9l2.5-2.5M4.5 13l1.6 1M19.5 13l-1.6 1"/>',
  mask: '<path d="M4 9c3-1 5-1 8 1 3-2 5-2 8-1v3c0 4-4 6-8 6s-8-2-8-6z"/><path d="M4 9.5L2 8M20 9.5L22 8"/>',
  co2: '<circle cx="8" cy="13" r="4.5"/><circle cx="16.5" cy="10" r="4"/>',
  sparkle: '<path d="M12 3v4M12 17v4M3 12h4M17 12h4M6 6l2.5 2.5M15.5 15.5L18 18M6 18l2.5-2.5M15.5 8.5L18 6"/>',
  eye: '<path d="M2.5 12S6 5.5 12 5.5 21.5 12 21.5 12 18 18.5 12 18.5 2.5 12 2.5 12z"/><circle cx="12" cy="12" r="3"/>',
  rain: '<path d="M7 14h10a4 4 0 0 0 .6-8A6 6 0 0 0 6.2 7.6 3.3 3.3 0 0 0 7 14z"/><path d="M8 17.5l-1 2.5M12 17.5l-1 2.5M16 17.5l-1 2.5"/>',
  chev: '<path d="M9 5l7 7-7 7"/>',
  up: '<path d="M12 19V5M6 11l6-6 6 6"/>',
  home: '<path d="M3.5 11.2L12 4l8.5 7.2"/><path d="M5.8 9.4V20h12.4V9.4"/><path d="M10 20v-5.6h4V20"/>',
  check: '<path d="M5 12.6l4.4 4.4L19 7.4"/>',
  sun: '<circle cx="12" cy="12" r="4.2"/><path d="M12 2.8v2.2M12 19v2.2M2.8 12h2.2M19 12h2.2M5.5 5.5l1.6 1.6M16.9 16.9l1.6 1.6M5.5 18.5l1.6-1.6M16.9 7.1l1.6-1.6"/>',
  info: '<circle cx="12" cy="12" r="8.6"/><path d="M12 11v5.6"/><circle cx="12" cy="7.8" r=".9" fill="currentColor"/>',
  ruler: '<rect x="2.8" y="7.6" width="18.4" height="8.8" rx="1.8"/><path d="M7 7.6v3.2M10.5 7.6v4.6M14 7.6v3.2M17.5 7.6v4.6"/>',
  search: '<circle cx="10.8" cy="10.8" r="6.3"/><path d="M15.4 15.4l4.6 4.6"/>',
  x: '<path d="M6.5 6.5l11 11M17.5 6.5l-11 11"/>',
  power: '<path d="M12 3.2v8"/><path d="M17.7 6.6a8 8 0 1 1-11.4 0"/>',
  help: '<circle cx="12" cy="12" r="8.6"/><path d="M9.6 9.7a2.5 2.5 0 1 1 3.5 2.3c-.7.3-1.1.9-1.1 1.6v.5"/><circle cx="12" cy="16.6" r=".9" fill="currentColor"/>',
  alert: '<circle cx="12" cy="12" r="8.6"/><path d="M12 7.6v5.6"/><circle cx="12" cy="16.4" r=".9" fill="currentColor"/>',
  calendar: '<rect x="3.5" y="5" width="17" height="15.5" rx="2.6"/><path d="M3.5 10h17M8 3v4M16 3v4"/><circle cx="8.5" cy="14.5" r=".9" fill="currentColor"/><circle cx="12" cy="14.5" r=".9" fill="currentColor"/><circle cx="15.5" cy="14.5" r=".9" fill="currentColor"/>',
  station: '<path d="M12 21V6M8.5 21h7M5.5 6h13"/><circle cx="5.5" cy="6" r="1.9"/><circle cx="18.5" cy="6" r="1.9"/><rect x="9" y="11" width="6" height="4.5" rx="1"/>',
  globe: '<circle cx="12" cy="12" r="8.8"/><path d="M3.2 12h17.6M12 3.2c2.6 2.6 3.8 5.6 3.8 8.8s-1.2 6.2-3.8 8.8M12 3.2C9.4 5.8 8.2 8.8 8.2 12s1.2 6.2 3.8 8.8"/>',
  wifi1: '<path d="M9.2 16.1a4 4 0 0 1 5.6 0" opacity=".28"/><path d="M5.8 12.6a9 9 0 0 1 12.4 0" opacity=".28"/><path d="M2.5 9a14 14 0 0 1 19 0" opacity=".28"/><circle cx="12" cy="19.4" r=".9" fill="currentColor"/>',
  wifi2: '<path d="M9.2 16.1a4 4 0 0 1 5.6 0"/><path d="M5.8 12.6a9 9 0 0 1 12.4 0" opacity=".28"/><path d="M2.5 9a14 14 0 0 1 19 0" opacity=".28"/><circle cx="12" cy="19.4" r=".9" fill="currentColor"/>',
  wifi3: '<path d="M9.2 16.1a4 4 0 0 1 5.6 0"/><path d="M5.8 12.6a9 9 0 0 1 12.4 0"/><path d="M2.5 9a14 14 0 0 1 19 0" opacity=".28"/><circle cx="12" cy="19.4" r=".9" fill="currentColor"/>',
  wifioff: '<path d="M2.5 9a14 14 0 0 1 19 0M5.8 12.6a9 9 0 0 1 12.4 0M9.2 16.1a4 4 0 0 1 5.6 0" opacity=".45"/><circle cx="12" cy="19.4" r=".9" fill="currentColor"/><path d="M4 3.5l16 17"/>',
  lock: '<rect x="5" y="10.5" width="14" height="10" rx="2.2"/><path d="M8.2 10.5V7.6a3.8 3.8 0 0 1 7.6 0v2.9"/>',
  refresh: '<path d="M19.6 9A8 8 0 1 0 20 13.2"/><path d="M20.2 3.8V9h-5.2"/>',
  db: '<ellipse cx="12" cy="6" rx="7" ry="2.8"/><path d="M5 6v12c0 1.5 3.1 2.8 7 2.8s7-1.3 7-2.8V6M5 12c0 1.5 3.1 2.8 7 2.8s7-1.3 7-2.8"/>',
};
function li(name, size = 22, color = "currentColor", sw = 1.9) {
  return `<svg width="${size}" height="${size}" viewBox="0 0 24 24" fill="none" stroke="${color}" stroke-width="${sw}" stroke-linecap="round" stroke-linejoin="round" style="color:${color};flex:none">${LI[name]}</svg>`;
}

/* ------------------------------------------------------------ components */

/* hourly strip: time / icon / temp / curve / pop.
 * w = width of strip, n = slots shown. Returns HTML (absolute-positioned inside a relative box). */
function hourlyStrip(slots, w, opts = {}) {
  const n = slots.length, colW = w / n;
  const iconS = opts.icon || 48, curveH = opts.curveH || 44;
  const temps = slots.map(s => s.temp), mn = Math.min(...temps), mx = Math.max(...temps);
  const yOf = t => 6 + (1 - (t - mn) / Math.max(1, mx - mn)) * (curveH - 12);
  const xs = slots.map((_, i) => colW * i + colW / 2);
  const pts = xs.map((x, i) => [x, yOf(temps[i])]);
  let d = `M${pts[0][0]} ${pts[0][1]}`;
  for (let i = 1; i < pts.length; i++) {               /* smooth catmull-rom → bezier */
    const p0 = pts[Math.max(0, i - 2)], p1 = pts[i - 1], p2 = pts[i], p3 = pts[Math.min(pts.length - 1, i + 1)];
    d += ` C${p1[0] + (p2[0] - p0[0]) / 6} ${p1[1] + (p2[1] - p0[1]) / 6} ${p2[0] - (p3[0] - p1[0]) / 6} ${p2[1] - (p3[1] - p1[1]) / 6} ${p2[0]} ${p2[1]}`;
  }
  const cols = slots.map((s, i) => `
    <div class="col" style="position:absolute;left:${colW * i}px;width:${colW}px;align-items:center;top:0">
      <div class="t-cap" style="${i === 0 ? "color:#fff;font-weight:700" : ""}">${s.t}</div>
      <div style="height:${iconS}px;margin-top:8px">${wx(s.icon, iconS)}</div>
      <div style="font-size:26px;font-weight:600;margin-top:4px">${s.temp}°</div>
    </div>
    <div class="row t-cap" style="position:absolute;left:${colW * i}px;width:${colW}px;justify-content:center;gap:4px;top:${iconS + 96 + curveH}px;color:${s.pop >= 30 ? "var(--rain)" : "var(--t3)"}">
      ${li("drop", 14, s.pop >= 30 ? "#9ED2FF" : "rgba(255,255,255,.6)", 2.2)}${s.pop}%
    </div>`).join("");
  const top = iconS + 82;
  const curve = `<svg style="position:absolute;left:0;top:${top}px" width="${w}" height="${curveH}">
      <path d="${d}" fill="none" stroke="#F7C948" stroke-width="3"/>
      ${pts.map(p => `<circle cx="${p[0]}" cy="${p[1]}" r="4.5" fill="#fff"/>`).join("")}
    </svg>`;
  return `<div style="position:relative;width:${w}px;height:${top + curveH + 30}px">${cols}${curve}</div>`;
}

function dots(n, on) { return `<div class="dots">${Array.from({ length: n }, (_, i) => `<i class="${i === on ? "on" : ""}"></i>`).join("")}</div>`; }
