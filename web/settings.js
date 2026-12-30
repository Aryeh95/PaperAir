document.querySelectorAll("select[data-v]").forEach(s => s.value = s.dataset.v);

function ipm() {
  document.getElementById("static").style.display = document.querySelector("[name=ipmode]:checked").value == "static" ? "" : "none"
}
ipm();

function upload() {
  const f = document.getElementById("fw").files[0];
  if (!f) {
    alert("Pick a firmware.bin first.");
    return
  }
  if (!confirm("Install " + f.name + " (" + Math.round(f.size / 1024) + " KB)? PaperAir restarts afterwards.")) return;
  const x = new XMLHttpRequest(),
    fd = new FormData(),
    b = document.getElementById("fwbtn"),
    p = document.getElementById("prog"),
    pb = document.getElementById("progb"),
    pt = document.getElementById("progt");
  fd.append("firmware", f, f.name);
  b.disabled = true;
  p.style.display = "";
  pt.textContent = "Sending…";
  x.upload.onprogress = e => {
    if (e.lengthComputable) {
      pb.style.width = Math.round(e.loaded / e.total * 100) + "%";
      pt.textContent = "Sending… " + Math.round(e.loaded / e.total * 100) + "%"
    }
  };
  x.onload = () => {
    if (x.status == 200) {
      pb.style.width = "100%";
      pt.textContent = "Installed. Restarting, the page reloads in 20 seconds…";
      setTimeout(() => location = "/settings", 20000)
    } else {
      let m = "";
      try {
        m = JSON.parse(x.responseText).error
      } catch (e) {}
      pt.textContent = "Failed: " + (m || x.status);
      b.disabled = false
    }
  };
  x.onerror = () => {
    pt.textContent = "Failed: not reachable";
    b.disabled = false
  };
  x.open("POST", "/update");
  x.send(fd)
}

function tog(b) {
  const i = b.parentNode.querySelector("input");
  i.type = i.type == "password" ? "text" : "password";
  b.textContent = i.type == "password" ? "Show" : "Hide"
}
const tzs = document.getElementById("tzsel"),
  tz = document.getElementById("tz");

function syncTz() {
  tzs.value = [...tzs.options].some(o => o.value == tz.value && o.value) ? tz.value : ""
}
syncTz();
tzs.onchange = () => {
  if (tzs.value) tz.value = tzs.value
};
tz.oninput = syncTz;
const esc = s => String(s ?? "").replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;").replace(/"/g, "&quot;");
document.getElementById("scan").onclick = async function() {
  this.textContent = "Scanning…";
  this.disabled = true;
  try {
    const r = await (await fetch("/api/scan")).json();
    r.sort((a, b) => b.rssi - a.rssi);
    document.getElementById("nets").innerHTML = r.length ? r.map(n => `<button type="button" class="net" data-s="${esc(n.ssid)}"><span>${esc(n.ssid)} ${n.secure?"🔒":""}</span><small>${n.rssi} dBm</small></button>`).join("") : '<span class="hint">No networks found. Try again.</span>';
    for (const b of document.querySelectorAll(".net")) b.onclick = () => {
      document.querySelector("[name=ssid]").value = b.dataset.s;
      document.querySelector("[name=pass]").focus()
    }
  } catch (e) {
    alert("Scan failed: " + e)
  }
  this.textContent = "Scan";
  this.disabled = false
};
if (document.querySelector(".notice") && !document.querySelector("[name=ssid]").value) document.getElementById("scan").click();

const form = document.querySelector("form"),
  fields = form.elements;
const presets = [
  [-1, 2, 4, 5, 0, 2, 6, 1000, 15, 250, 50, 80],
  [0, 2, 6, 4, 0, 2, 4, 900, 15, 250, 50, 80],
  [2, 5, 4, 0, 2, 5, 4, 1000, 12, 200, 40, 80],
  [0, 4, 2, 5, 0, 4, 2, 900, 15, 250, 50, 80],
  [2, 4, 6, 3, 2, 4, 6, 1000, 12, 200, 50, 60]
];
const keys = ["pl_big", "pl_s1", "pl_s2", "pl_s3", "trend0", "trend1", "trend2", "co2", "pm", "voc", "nox", "hcho"];
form.addEventListener("change", e => {
  if (e.target.name === "profile" && presets[fields.profile.value])
    presets[fields.profile.value].forEach((v, i) => fields[keys[i]].value = v);
  else if (keys.includes(e.target.name)) fields.profile.value = 5;
  fields.sleep_end.setCustomValidity(fields.sleep_start.value === fields.sleep_end.value ? "Choose a different wake hour." : "");
  previewLayout();
});
form.addEventListener("invalid", e => {
  const group = e.target.closest("details");
  if (group) group.open = true
}, true);

function previewLayout() {
  const c = document.getElementById("preview").getContext("2d");
  const names = ["CO₂", "PM1", "PM2.5", "PM10", "VOC", "NOx", "HCHO"],
    values = ["634", "2.5", "3.1", "4.1", "92", "1", "15"];
  const used = [];
  c.fillStyle = "#d6dcd8";
  c.fillRect(0, 0, 800, 480);

  function text(s, x, y, font = "18px sans-serif", color = "#252b2b") {
    c.fillStyle = color;
    c.font = font;
    c.fillText(s, x, y)
  }
  text("The air is fresh.", 26, 64, "bold 44px Georgia");
  text("Nothing to do.", 26, 98);
  keys.slice(0, 4).forEach((key, i) => {
    let m = +fields[key].value;
    if (m < 0 || used.includes(m)) m = [0, 2, 4, 5, 6, 3, 1].find(n => !used.includes(n));
    used.push(m);
    const x = i ? 510 : 26,
      y = i ? 140 + (i - 1) * 103 : 216,
      w = i ? 250 : 438;
    text(values[m], x, y, i ? "bold 28px Georgia" : "bold 94px Georgia");
    text(names[m], x + (i ? 145 : 232), y);
    c.beginPath();
    for (let j = 0; j <= w; j++) c.lineTo(x + j, y + (i ? 45 : 135) + (i ? 10 : 36) * Math.sin(j / w * fields.pl_hrs.value / 2 + m));
    c.strokeStyle = "#404444";
    c.lineWidth = 3;
    c.stroke();
  });
  text("Last " + fields.pl_hrs.value + " hours", 26, 419);
  const temp = fields.units.value == "f" ? ["Temp", "72.0", "°F"] : ["Temp", "22.2", "°C"],
    aqi = ["Indoor AQI", "17", ""];
  const parts = [
    [temp, ["RH", "44", "%"], ["HCHO", "15", " ppb"], aqi],
    ["PM1", "PM10", "HCHO", "CO₂", "PM2.5", "VOC", "NOx"].filter(n => !used.some(m => names[m] == n)).map(n => [n, values[names.indexOf(n)], n == "HCHO" ? " ppb" : n == "CO₂" ? " ppm" : n == "PM2.5" ? " µg/m³" : ""]).concat([aqi]),
    []
  ][fields.footer.value];
  let x = 26;
  parts.forEach(([label, value, unit], i) => {
    if (i) {
      c.fillStyle = "#444";
      c.fillRect(x + 20, 446, 2, 19);
      x += 42
    }
    for (const [s, font, color] of [[label + " ", "18px sans-serif", "#555"],
      [value, "bold 20px sans-serif", "#000"], [unit, "18px sans-serif", "#333"]]) {
      text(s, x, 462, font, color);
      x += c.measureText(s).width
    }
  });
}
previewLayout();
for (const b of document.querySelectorAll("[data-check]")) b.onclick = async () => {
  b.disabled = true;
  const out = b.nextElementSibling,
    url = "/api/check?service=" + b.dataset.check;
  out.textContent = "Checking saved settings…";
  try {
    const r = await fetch(url, {
      method: "POST"
    });
    if (!r.ok) throw Error();
    for (let i = 0; i < 45; i++) {
      await new Promise(resolve => setTimeout(resolve, 1000));
      const response = await fetch(url, {
        cache: "no-store"
      });
      if (!response.ok) throw Error();
      const status = await response.text();
      if (status != "Checking") {
        out.textContent = status;
        return
      }
    }
    out.textContent = "Timed out. Check the connection and try again.";
  } catch {
    out.textContent = "Cannot reach PaperAir. Check Wi-Fi and sign in again."
  } finally {
    b.disabled = false
  }
};
