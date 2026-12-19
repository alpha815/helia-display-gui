/*
 * sunflower.js  -  Sunflower buddy art and rig (uses mascot.js)
 */

const SUN_FACE_T = "translate(120 99) scale(0.8) translate(-100 -108)";   /* face space → disc */

const SUNF_DEFS = `
  <radialGradient id="sfdisc" cx="45%" cy="40%" r="65%"><stop offset="0" stop-color="#F0B460"/><stop offset=".7" stop-color="#C98034"/><stop offset="1" stop-color="#9A5A24"/></radialGradient>
  <linearGradient id="sfpetal" x1="0" y1="1" x2="0" y2="0"><stop offset="0" stop-color="#FFB521"/><stop offset="1" stop-color="#FFDA55"/></linearGradient>
  <linearGradient id="sfpetalb" x1="0" y1="1" x2="0" y2="0"><stop offset="0" stop-color="#E88C12"/><stop offset="1" stop-color="#F7B23A"/></linearGradient>
  <linearGradient id="sfleaf" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#A2DC74"/><stop offset="1" stop-color="#3F8F45"/></linearGradient>
  <linearGradient id="sfstalk" x1="0" y1="0" x2="1" y2="0"><stop offset="0" stop-color="#4E9A42"/><stop offset=".45" stop-color="#7CC25F"/><stop offset="1" stop-color="#3F8638"/></linearGradient>
  <linearGradient id="sfpot" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#86B3E2"/><stop offset="1" stop-color="#5D8BC2"/></linearGradient>`;

const PETAL = (len, w, r0) => `M0 ${-r0} C${w} ${-r0 - len * 0.3} ${w * 0.8} ${-r0 - len * 0.8} 0 ${-r0 - len} C${-w * 0.8} ${-r0 - len * 0.8} ${-w} ${-r0 - len * 0.3} 0 ${-r0} Z`;
const SEEDS = (() => {
  let s = "";
  for (let i = 0; i < 140; i++) {
    const r = 32 * Math.sqrt(i / 140), a = i * 2.39996;                  /* golden angle */
    if (r < 26) continue;
    s += `<circle cx="${(120 + r * Math.cos(a)).toFixed(1)}" cy="${(96 + r * Math.sin(a)).toFixed(1)}" r="1.35" fill="#6E3F18" opacity=".55"/>`;
  }
  return s;
})();

const SUN_ACC = {
  scarf: `<g><path d="M100 136 Q120 147 140 136 L141 147 Q120 159 99 147 Z" fill="#FF7A6B"/>
          <path d="M106 140 l3 -6 M116 143 l2 -7 M126 143 l1 -7 M135 140 l0 -6" stroke="#E65A4C" stroke-width="2.4"/>
          <path d="M104 144 L96 178 L108 180 L113 147 Z" fill="#FF7A6B"/><path d="M97 172 h11" stroke="#E65A4C" stroke-width="2.4"/></g>`,
};

function sunflowerSVG(moodName, size = 240) {
  const m = MOODS[moodName], e = EXPR[m.expr];
  const eyes = e.eyes === "open" ? EXPR.eyesOpen : e.eyes;
  const umb = m.acc.includes("umbrella");
  const back = Array.from({ length: 16 }, (_, i) => `<path d="${PETAL(36, 10, 24)}" fill="url(#sfpetalb)" transform="translate(120 96) rotate(${i * 22.5 + 11})"/>`).join("");
  const front = Array.from({ length: 14 }, (_, i) => `<g transform="translate(120 96) rotate(${i * 25.7})"><path d="${PETAL(31, 9.5, 26)}" fill="url(#sfpetal)"/><path d="M0 -29 V-52" stroke="#F2A41A" stroke-width="1.2" opacity=".55"/></g>`).join("");
  const leafL = `<path d="M118 198 C100 178 74 178 58 190 C76 208 102 210 118 198 Z" fill="url(#sfleaf)"/><path d="M118 198 Q90 191 62 190" stroke="#357C3A" stroke-width="1.3" fill="none" opacity=".55"/>`;
  const leafR = umb
    ? `<path d="M122 172 C140 154 164 152 180 162 C164 180 140 182 122 172 Z" fill="url(#sfleaf)"/>
       <path d="M176 160 L128 22" stroke="#7A5B48" stroke-width="3.2" stroke-linecap="round"/>
       <g transform="rotate(-12 128 22)"><path d="M54 30 Q128 -30 202 30 Q189 22 177 31 Q165 21 153 31 Q140 21 128 31 Q116 21 103 31 Q91 21 79 31 Q66 22 54 30 Z" fill="#6FC3E8"/>
       <path d="M128 -2 Q108 10 103 31 M128 -2 Q148 10 153 31 M128 -2 Q86 6 79 31 M128 -2 Q170 6 177 31" stroke="#A8DDF3" stroke-width="2.4" fill="none"/><circle cx="128" cy="-3" r="3.4" fill="#6FC3E8"/></g>`
    : `<path d="M122 172 C140 154 164 152 180 162 C164 180 140 182 122 172 Z" fill="url(#sfleaf)"/><path d="M122 172 Q150 164 176 162" stroke="#357C3A" stroke-width="1.3" fill="none" opacity=".55"/>`;
  const headAcc = m.acc.filter(a => a !== "umbrella" && a !== "scarf").map(a => `<g id="m-acc-${a}">${ACC[a]}</g>`).join("");
  return `<svg width="${size}" height="${size * 300 / 240}" viewBox="0 0 240 300" style="overflow:visible">
    <defs>${SUNF_DEFS}</defs>
    <g id="m-plant">
      <path d="M120 232 C116 202 126 172 120 132" stroke="url(#sfstalk)" stroke-width="10" fill="none" stroke-linecap="round"/>
      <g id="m-armL">${leafL}</g>
      <g id="m-armR">${leafR}</g>
      <g id="m-flower"><g transform="translate(120 96) scale(1.15) translate(-120 -96)">
        <g id="m-petals">${back}${front}</g>
        <circle cx="120" cy="96" r="33" fill="url(#sfdisc)"/>
        ${SEEDS}
        <circle cx="120" cy="96" r="33" fill="none" stroke="#8A4E1E" stroke-opacity=".35" stroke-width="2"/>
        <ellipse cx="110" cy="80" rx="12" ry="6" fill="#fff" opacity=".18" transform="rotate(-20 110 80)"/>
        <g transform="${SUN_FACE_T}">
          <g id="m-face">
            <ellipse cx="72" cy="119" rx="8" ry="5" fill="${e.cheeks || "#FF8F8F"}" opacity=".5"/><ellipse cx="128" cy="119" rx="8" ry="5" fill="${e.cheeks || "#FF8F8F"}" opacity=".5"/>
            <g id="m-eyes">${eyes.replaceAll(INK, "#3A2110")}</g>${(e.brows || "").replaceAll(INK, "#3A2110")}<g id="m-mouth">${e.mouth.replaceAll(INK, "#3A2110")}</g>
          </g>
          ${headAcc}
          <g id="m-sweat" style="display:${m.sweat ? "inline" : "none"}"><path d="M140 80 q-6 9 0 12 q6 -3 0 -12 z" fill="#9ED2FF"/></g>
        </g>
      </g></g>
    </g>
    <g id="m-pot">
      <path d="M70 244 L170 244 L161 294 Q160 300 152 300 L88 300 Q80 300 79 294 Z" fill="url(#sfpot)"/>
      <rect x="60" y="226" width="120" height="22" rx="9" fill="#9CC3EA"/>
      <ellipse cx="120" cy="229" rx="52" ry="4.5" fill="#6B4A32"/>
      <path d="M78 262 h84" stroke="#fff" stroke-opacity=".28" stroke-width="5" stroke-linecap="round"/>
      ${[92, 106, 120, 134, 148].map(x => `<circle cx="${x}" cy="280" r="2.6" fill="#fff" opacity=".45"/>`).join("")}
    </g>
    <g id="m-extra"></g>
  </svg>`;
}

/* sun position → head angle: morning looks left (east), evening right (west), like the Forecast sun arc */
const sunLean = () => ((FIX.sun?.nowFrac ?? 0.5) - 0.5) * 46;

const RIG_SUN = {
  plant: [120, 232], body: [120, 232], armL: [118, 198], armR: [122, 172], flower: [120, 134],
  zzz: [162, 66], puff: [128, 108], flowerWobble: 4,
  flowerBias: (mood) => ({ sunny: sunLean(), content: -6, yawn: -16, sleep: 34, hot: 18, storm: 6, cold: 0 }[mood] ?? sunLean() * 0.5),
  tick: (root, mood, t) => {
    const p = root.querySelector("#m-petals");
    let rot = 1.5 * Math.sin(t * 1.2), sc = 1;
    if (mood === "windy") rot = 8 * Math.sin(t * 9) + 6;
    if (mood === "cold") sc = 0.9;
    if (mood === "hot") sc = 0.94;
    if (mood === "sleep") sc = 0.86;
    if (mood === "snow") rot = 10 * Math.sin(t * 0.8);
    if (mood === "storm") sc = 0.9 + 0.02 * Math.sin(t * 40);
    p.setAttribute("transform", `translate(120 96) rotate(${rot}) scale(${sc}) translate(-120 -96)`);
  },
};
