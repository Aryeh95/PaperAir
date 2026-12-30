const M = [
  ["co2", "CO₂", "ppm", 0],
  ["pm25", "PM2.5", "µg/m³", 1],
  ["pm10", "PM10", "µg/m³", 1],
  ["pm1", "PM1", "µg/m³", 1],
  ["voc", "VOC", "index", 0],
  ["nox", "NOx", "index", 0],
  ["hcho", "HCHO", "ppb", 0],
  ["temp", "Temperature", "", 1],
  ["humidity", "Humidity", "%", 0]
];
const MOOD = [
  ["Starting up", "var(--muted)"],
  ["No sensor", "var(--bad)"],
  ["All clear", "var(--good)"],
  ["Worth knowing", "var(--info)"],
  ["Take action", "var(--act)"],
  ["Act now", "var(--bad)"]
];
let sel = "co2",
  rng = 288,
  now = null,
  hist = null,
  fetched = 0;
const $ = id => document.getElementById(id);
const esc = s => String(s ?? "").replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;").replace(/"/g, "&quot;");
const f = (v, d) => v == null ? "--" : Number(v).toLocaleString(undefined, {
  maximumFractionDigits: d,
  minimumFractionDigits: d
});
const dec = k => M.find(m => m[0] == k)[3];
const unit = k => k == "temp" ? (now.fahrenheit ? "°F" : "°C") : M.find(m => m[0] == k)[2];
const spans = {
  336: 1800,
  360: 7200,
  365: 86400
};
const keys = ["co2", "pm1", "pm25", "pm10", "voc", "nox", "hcho", "temp", "humidity"];
let live, archives = {},
  generation = 0,
  other = [],
  notes = [];
try {
  notes = JSON.parse(localStorage.getItem("paperair.notes") || "[]")
} catch {}
$("annotate").onclick = () => {
  notes.push({
    time: Date.now(),
    name: $("event").value
  });
  notes = notes.slice(-100);
  try {
    localStorage.setItem("paperair.notes", JSON.stringify(notes))
  } catch {}
  chart();
};
for (const [k, n] of M) $("overlay").add(new Option("Compare · " + n, k));
$("overlay").onchange = () => {
  if ($("overlay").value == "yesterday" && rng > 288) $("ranges").querySelector('[data-r="288"]').click();
  else load()
};
async function archive(interval) {
  const old = archives[interval];
  if (old && old.end + interval > Date.now() / 1000) return old;
  const a = await (await fetch("/api/archive?interval=" + interval)).json();
  a.metrics = Object.fromEntries(keys.map((k, i) => [k, a.rows.map(row => row[i])]));
  return archives[interval] = a;
}

function status(k, v) {
  if (v == null || !now.limits[k]) return null;
  const L = now.limits[k];
  if (k == "humidity") return v < L.low ? ["watch", "Dry"] : v > L.high ? ["watch", "Humid"] : ["good", "Good"];
  if (now.levels?.[k] === -1) return ["muted", "Alerts off"];
  if (now.levels?.[k] != null) return [
    ["good", "Good"],
    ["watch", "Elevated"],
    ["act", "High"],
    ["act", "High"]
  ][now.levels[k]];
  if (v >= L.act) return ["act", "High"];
  if (v >= L.watch) return ["watch", "Elevated"];
  return ["good", "Good"]
}

function aqiColor(a) {
  return a == null ? "var(--muted)" : a <= 50 ? "#3da35d" : a <= 100 ? "#d9b32a" : a <= 150 ? "#ef8a2a" : a <= 200 ? "#d9452b" : a <= 300 ? "#8f3f97" : "#7e0023"
}

function spark(pts, cls) {
  const W = 120,
    H = 30,
    vals = pts.filter(v => v != null);
  if (vals.length < 2) return "";
  let lo = Math.min(...vals),
    hi = Math.max(...vals);
  if (hi == lo) hi = lo + 1;
  let d = "",
    on = false;
  pts.forEach((v, i) => {
    if (v == null) {
      on = false;
      return
    }
    const x = W * i / (pts.length - 1),
      y = 3 + (H - 6) * (1 - (v - lo) / (hi - lo));
    d += (on ? "L" : "M") + x.toFixed(1) + " " + y.toFixed(1) + " ";
    on = true
  });
  return `<svg viewBox="0 0 ${W} ${H}" preserveAspectRatio="none"><path d="${d}" fill="none" stroke="currentColor" stroke-width="1.5" class="${cls}" opacity=".9" vector-effect="non-scaling-stroke"/></svg>`
}

function tiles() {
  const t = $("tiles");
  t.innerHTML = "";
  for (const [k, n, , d] of M) {
    if (k == "hcho" && !now.hcho_fitted) continue;
    const v = now.readings[k],
      st = status(k, v);
    const el = document.createElement("button");
    el.className = "tile" + (k == sel ? " sel" : "");
    el.innerHTML = `<div class="l"><span>${n}</span>${st?`<span class="st ${st[0]}">${st[1]}</span>`:""}</div><div class="v">${f(v,d)}<span class="u">${unit(k)}</span></div>${live?spark(live.metrics[k]||[],st?st[0]:"muted"):""}`;
    if (k == "hcho" && v == null) {
      const value = el.querySelector(".v");
      value.textContent = now.device.sfa40;
      value.style.fontSize = "18px"
    }
    el.onclick = () => {
      sel = k;
      tiles();
      chart()
    };
    t.appendChild(el)
  }
}

function timeAt(i) {
  return fetched - (rng - 1 - i) * hist.interval_s * 1000
}

function tAt(i) {
  const date = new Date(timeAt(i));
  return (rng > 288 ? date.toLocaleDateString() + " " : "") + date.toLocaleTimeString([], {
    hour: "numeric",
    minute: "2-digit"
  })
}

function duration(m) {
  return m >= 1440 ? +(m / 1440).toFixed(1) + " d" : m >= 60 ? +(m / 60).toFixed(1) + " h" : m + " min"
}
let C = null;

function chart() {
  if (!hist) return;
  const name = M.find(x => x[0] == sel)[1];
  $("chartname").textContent = name + " · last " + duration(rng * hist.interval_s / 60);
  const all = hist.metrics[sel] || [],
    pad0 = Math.max(0, rng - all.length),
    pts = Array(pad0).fill(null).concat(all.slice(-rng));
  const svg = $("chart"),
    narrow = (svg.parentNode.clientWidth || 900) < 600,
    W = 900,
    H = narrow ? 420 : 280,
    L = narrow ? 84 : 58,
    R = 18,
    T = 18,
    B = narrow ? 56 : 38,
    fs = narrow ? 20 : 12,
    w = W - L - R,
    h = H - T - B,
    vals = pts.filter(v => v != null),
    Lm = now.limits[sel];
  svg.setAttribute("viewBox", `0 0 ${W} ${H}`);
  const overlay = $("overlay").value,
    prior = overlay == "yesterday";
  other = pts.map((v, i) => {
    if (prior) {
      const a = archives[1800];
      if (!a) return null;
      const index = a.rows.length + Math.floor(((timeAt(i) / 1000) - 86400 - a.end) / 1800);
      return a.metrics[sel][index] ?? null;
    }
    return overlay && overlay != sel ? hist.metrics[overlay]?.at(i - rng) ?? null : null;
  });
  const paired = other.filter(v => v != null);
  let lo = vals.length ? Math.min(...vals) : 0,
    hi = vals.length ? Math.max(...vals) : 1;
  if (Lm && Lm.low != null) {
    lo = Math.min(lo, Lm.low);
    hi = Math.max(hi, Lm.high)
  }
  if (prior && paired.length) {
    lo = Math.min(lo, ...paired);
    hi = Math.max(hi, ...paired)
  }
  if (hi - lo < (sel == "temp" ? 2 : sel == "humidity" ? 10 : 1)) hi = lo + (sel == "temp" ? 2 : sel == "humidity" ? 10 : 1);
  const pad = (hi - lo) * .12;
  lo -= pad;
  hi += pad;
  if (sel != "temp" && lo < 0) lo = 0;
  const X = i => L + w * i / (rng - 1),
    Y = v => T + h * (1 - (v - lo) / (hi - lo));
  C = {
    X,
    Y,
    pts,
    L,
    w,
    W,
    H
  };
  let s = `<defs><linearGradient id="g" x1="0" x2="0" y1="0" y2="1"><stop offset="0" stop-color="var(--accent)" stop-opacity=".28"/><stop offset="1" stop-color="var(--accent)" stop-opacity="0"/></linearGradient></defs>`;
  if (Lm) {
    const band = (a, b, c) => {
      a = Math.max(a, lo);
      b = Math.min(b, hi);
      if (b > a) s += `<rect x="${L}" y="${Y(b)}" width="${w}" height="${Y(a)-Y(b)}" fill="${c}" opacity=".09"/>`
    };
    if (Lm.act != null) {
      band(Lm.watch, Lm.act, "var(--watch)");
      band(Lm.act, hi, "var(--bad)")
    } else {
      band(lo, Lm.low, "var(--watch)");
      band(Lm.high, hi, "var(--watch)")
    }
  }
  for (let i = 0; i <= 4; i++) {
    const v = lo + (hi - lo) * i / 4,
      y = Y(v);
    s += `<line x1="${L}" x2="${W-R}" y1="${y}" y2="${y}" stroke="var(--line)"/><text x="${L-10}" y="${y+4}" text-anchor="end" font-size="${fs}" fill="var(--muted)">${f(v,sel=="temp"||sel.startsWith("pm")?1:0)}</text>`
  }
  if (Lm)
    for (const [key, c] of [
        ["watch", "var(--watch)"],
        ["act", "var(--bad)"],
        ["low", "var(--watch)"],
        ["high", "var(--watch)"]
      ]) {
      const v = Lm[key];
      if (v != null && v > lo && v < hi) s += `<line x1="${L}" x2="${W-R}" y1="${Y(v)}" y2="${Y(v)}" stroke="${c}" stroke-dasharray="5 5" opacity=".8"/>`
    }
  for (let i = 0; i <= 4; i++) {
    const m = rng * hist.interval_s / 60 * (1 - i / 4),
      lab = i == 4 ? (rng > 288 ? "latest" : "now") : duration(m) + (i == 0 ? " ago" : "");
    s += `<text x="${L+w*i/4}" y="${H-14}" text-anchor="${i==0?"start":i==4?"end":"middle"}" font-size="${fs}" fill="var(--muted)">${lab}</text>`
  }
  let line = "",
    area = "",
    on = false,
    start = null;
  for (let i = 0; i < pts.length; i++) {
    const v = pts[i];
    if (v == null) {
      if (on) area += `L${X(i-1).toFixed(1)} ${(T+h).toFixed(1)}Z `;
      on = false;
      continue
    }
    if (!on) {
      line += `M${X(i).toFixed(1)} ${Y(v).toFixed(1)} `;
      area += `M${X(i).toFixed(1)} ${(T+h).toFixed(1)} L${X(i).toFixed(1)} ${Y(v).toFixed(1)} `;
      on = true
    } else {
      const p = `L${X(i).toFixed(1)} ${Y(v).toFixed(1)} `;
      line += p;
      area += p
    }
    if (i == pts.length - 1 && on) area += `L${X(i).toFixed(1)} ${(T+h).toFixed(1)}Z`
  }
  s += `<path d="${area}" fill="url(#g)"/><path d="${line}" fill="none" stroke="var(--accent)" stroke-width="${narrow?3:2.2}" stroke-linejoin="round" stroke-linecap="round"/>`;
  const li = pts.length - 1 - [...pts].reverse().findIndex(v => v != null);
  if (pts[li] != null) s += `<circle cx="${X(li)}" cy="${Y(pts[li])}" r="4.5" fill="var(--accent)" stroke="var(--card)" stroke-width="2"/>`;
  let caption = duration(hist.interval_s / 60) + " averages" + (rng <= 288 ? " · last interval live" : " · completed intervals");
  if (paired.length) {
    const a = Math.min(...paired),
      b = Math.max(...paired),
      key = prior ? sel : overlay;
    const y2 = v => prior ? Y(v) : b == a ? T + h / 2 : T + h * (.9 - .8 * (v - a) / (b - a));
    let path = "",
      pen = false;
    other.forEach((v, i) => {
      if (v == null) {
        pen = false;
        return
      }
      path += (pen ? "L" : "M") + X(i) + " " + y2(v) + " ";
      pen = true
    });
    s += `<path d="${path}" stroke="var(--info)" fill="none" stroke-width="3" stroke-dasharray="7 4"/>`;
    caption += " · Dashed blue — " + (prior ? "previous day (30 min)" : M.find(m => m[0] == key)[1] + " on its own scale") + " · " + f(a, dec(key)) + " to " + f(b, dec(key)) + " " + unit(key);
  } else if (overlay) caption += " · " + (overlay == sel ? "Select a different comparison" : "No comparison data yet");
  $("legend").textContent = caption;
  const visible = notes.filter(n => n.time >= timeAt(0) && n.time <= Date.now());
  $("notes").textContent = visible.map(n => new Date(n.time).toLocaleString() + " · " + n.name).join("   /   ");
  for (const n of visible) {
    const x = X(Math.min(rng - 1, (n.time - timeAt(0)) / 1000 / hist.interval_s));
    s += `<line x1="${x}" x2="${x}" y1="${T}" y2="${T+h}" stroke="var(--muted)" stroke-dasharray="3 5"/>`;
  }
  s += `<g id="guide" style="display:none"><line id="gl" y1="${T}" y2="${T+h}" stroke="var(--muted)" stroke-dasharray="3 3"/><circle id="gc" r="5" fill="var(--card)" stroke="var(--accent)" stroke-width="2.5"/></g>`;
  $("chart").innerHTML = s;
  const u = unit(sel),
    d = dec(sel);
  $("stats").innerHTML = vals.length ? `<span>Low<b>${f(Math.min(...vals),d)} ${u}</b></span><span>Average<b>${f(vals.reduce((a,b)=>a+b,0)/vals.length,d)} ${u}</b></span><span>High<b>${f(Math.max(...vals),d)} ${u}</b></span><span>Points<b>${vals.length} of ${rng}</b></span>${Lm?.act!=null?`<span>Above target<b>~${duration(vals.filter(v=>sel=="voc"||sel=="nox"?v>=Lm.act:v>Lm.act).length*hist.interval_s/60)}</b></span>`:""}` : '<span class="muted">No history yet, the first point arrives after 5 minutes</span>'
}

function hover(e) {
  if (!C) return;
  const svg = $("chart"),
    r = svg.getBoundingClientRect(),
    cx = (e.touches ? e.touches[0].clientX : e.clientX) - r.left,
    x = cx / r.width * C.W;
  let i = Math.round((x - C.L) / C.w * (rng - 1));
  i = Math.max(0, Math.min(rng - 1, i));
  const v = C.pts[i],
    g = svg.querySelector("#guide"),
    tip = $("tip");
  if (v == null) {
    g.style.display = "none";
    tip.style.display = "none";
    return
  }
  g.style.display = "";
  const gx = C.X(i),
    gy = C.Y(v);
  g.querySelector("#gl").setAttribute("x1", gx);
  g.querySelector("#gl").setAttribute("x2", gx);
  g.querySelector("#gc").setAttribute("cx", gx);
  g.querySelector("#gc").setAttribute("cy", gy);
  tip.style.display = "block";
  tip.style.left = gx / C.W * r.width + "px";
  tip.style.top = gy / C.H * r.height + "px";
  tip.innerHTML = `<b>${f(v,dec(sel))} ${unit(sel)}</b>${tAt(i)}${other[i]!=null?" · "+f(other[i],dec($("overlay").value=="yesterday"?sel:$("overlay").value))+" "+unit($("overlay").value=="yesterday"?sel:$("overlay").value):""}`
}

function leave() {
  const g = $("chart").querySelector("#guide");
  if (g) g.style.display = "none";
  $("tip").style.display = "none"
}
$("chart").addEventListener("mousemove", hover);
$("chart").addEventListener("touchmove", hover, {
  passive: true
});
$("chart").addEventListener("mouseleave", leave);
$("chart").addEventListener("touchend", leave);
$("ranges").onclick = e => {
  const b = e.target.closest("button");
  if (!b) return;
  rng = +b.dataset.r;
  if (rng > 288 && $("overlay").value == "yesterday") $("overlay").value = "";
  for (const x of $("ranges").children) x.classList.toggle("on", x == b);
  leave();
  load()
};

function kv(o) {
  return o.map(([k, v]) => `<div><small>${k}</small><b>${v}</b></div>`).join("")
}

function bars(rssi) {
  const n = rssi > -60 ? 4 : rssi > -70 ? 3 : rssi > -80 ? 2 : 1;
  return `<span class="bars">${[4,7,10,12].map((h,i)=>`<i style="height:${h}px" class="${i<n?"on":""}"></i>`).join("")}</span>`
}

function render() {
  const a = now.advice,
    m = MOOD[a.mood] || MOOD[0];
  $("stamp").textContent = now.time || "";
  $("hero").style.setProperty("--mood", m[1]);
  const pill = $("mood");
  pill.style.color = m[1];
  pill.lastElementChild.textContent = m[0];
  $("headline").textContent = a.headline;
  $("detail").textContent = a.detail;
  $("outdoor").textContent = a.outdoor;
  const ai = $("aqi-in"),
    ao = $("aqi-out"),
    o = now.outdoor;
  ai.style.setProperty("--c", aqiColor(now.indoor_aqi >= 0 ? now.indoor_aqi : null));
  ai.children[1].textContent = now.indoor_aqi >= 0 ? now.indoor_aqi : "--";
  ao.style.setProperty("--c", aqiColor(o.ok ? o.aqi : null));
  ao.children[1].textContent = o.ok ? o.aqi : "--";
  ao.children[2].textContent = o.ok ? o.category : "no reading";
  tiles();
  $("outside").innerHTML = o.ok ? `<div class="outbig"><b style="color:${aqiColor(o.aqi)}">${o.aqi}</b><div><div class="cat">${esc(o.category)}</div><div class="muted">${o.pm25!=null?`${o.estimated?"Estimated ":""}PM2.5 ${f(o.pm25,1)} µg/m³ · `:""}${esc(o.source||"outdoor sensor")}${o.dominant&&!(o.dominant=="PM2.5"&&o.pm25!=null)?" · "+esc(o.dominant):""}</div><div class="muted" style="font-size:13px">updated ${esc(o.age)}</div></div></div>` : '<span class="muted">No outdoor reading yet. Add a PurpleAir or AirNow key in Settings.</span>';
  const d = now.device;
  $("device").innerHTML = kv([
    ["Wi-Fi", bars(d.rssi) + esc(d.ssid) + ` <span class="muted">${d.rssi} dBm</span>`],
    ["Address", esc(d.ip) + (d.static_ip ? ' <span class="muted">static</span>' : "")],
    ["Access point", esc(d.bssid) + ` <span class="muted">ch ${d.channel}</span>`],
    ["Up for", esc(d.uptime) + (d.reset ? ` <span class="muted">since ${esc(d.reset)}</span>` : "")],
    ["SEN66", esc(d.sen66)],
    ["SFA40", esc(d.sfa40)],
    ["Screen", esc(d.page) + " page"],
    ["Free memory", esc(d.heap)],
    ["Storage", d.storage === false ? '<span class="act">Not working, history won\'t survive a restart</span>' : "working"],
    ["Clock", now.time_valid ? "synced" : "not set"],
    ["Home Assistant", esc(d.mqtt || "off")]
  ]);
  $("format").hidden = d.storage !== false;
  $("ver").innerHTML = "firmware " + esc(d.version) + " · built " + esc(d.build) + (d.pending ? ' · <span class="watch">not confirmed yet</span>' : "");
  chart()
}
async function load() {
  const seq = ++generation;
  try {
    const r = await fetch("/api/now", {
      cache: "no-store"
    });
    if (r.status == 401) {
      location = "/login";
      return
    }
    const next = await r.json();
    if (seq != generation) return;
    if (now && now.fahrenheit != next.fahrenheit) {
      archives = {};
      live = null
    }
    let bins = live;
    if (!bins || next.history_version != bins.version || !bins.metrics.co2.length)
      bins = await (await fetch("/api/history", {
        cache: "no-store"
      })).json();
    if (seq != generation) return;
    live = bins;
    for (const k of keys)
      if (live.metrics[k]?.length && next.current_bin) live.metrics[k][live.metrics[k].length - 1] = next.current_bin[k];
    if ($("overlay").value == "yesterday") await archive(1800);
    const data = spans[rng] ? await archive(spans[rng]) : live;
    if (seq != generation) return;
    now = next;
    hist = data;
    fetched = hist.end ? hist.end * 1000 : Date.now();
    render();
  } catch (e) {
    $("stamp").textContent = "Not reachable, retrying…"
  }
}
async function formatStorage() {
  if (!confirm("Format the storage? If it still can't be read, this erases the saved history, 7-day to 1-year archives and night reports. Settings are kept.")) return;
  const b = $("format");
  b.disabled = true;
  b.textContent = "Formatting…";
  try {
    const r = await fetch("/api/format", {
      method: "POST"
    });
    if (!r.ok && r.status != 409) throw Error();
    archives = {};
  } catch {
    alert("The storage could not be formatted. Restart PaperAir and try again.")
  }
  b.disabled = false;
  b.textContent = "Format storage";
  load()
}
async function act(a) {
  await fetch("/api/" + a, {
    method: "POST"
  });
  setTimeout(load, a == "restart" ? 15000 : 1500)
}
load();
setInterval(load, 30000);
