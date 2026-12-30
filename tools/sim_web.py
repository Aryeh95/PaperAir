"""Run with Playwright and Chromium. All requests are served from simulated data."""
import math
import os
import re
import time
from pathlib import Path
from urllib.parse import urlparse, parse_qs

from playwright.sync_api import sync_playwright
from web_assets import page

out = Path(os.getenv("PREVIEW_DIR", ".pio/web-preview"))
out.mkdir(exist_ok=True, parents=True)
readings = dict(co2=1174, pm1=3.8, pm25=5.9, pm10=7.7, voc=114, nox=1, hcho=None, temp=71, humidity=44)
values = dict(DHCP_SEL="checked", F_SEL="checked", H12_SEL="checked", VOC_SEL="checked",
              CO2_SEL="checked", PL_BIG=-1, PL_S1=2, PL_S2=4, PL_S3=5, PL_HRS=24, PROFILE=0,
              FOOTER=0, TREND0=0, TREND1=2, TREND2=6, CO2=1000, PM=15, VOC=250, NOX=50,
              HCHO=80, SLEEP_START=22, SLEEP_END=7, SSID="Example", TZ="UTC0", VER="2.4")
device = dict(rssi=-55, ssid="Example", ip="192.168.1.8", channel=6, uptime="2 hours",
              sen66="reading", sfa40="warming up", page="main", heap="210 KB", version="2.4", build="test")
now = dict(time="Sunday 18 October · 2:32 pm", readings=readings, hcho_fitted=True, fahrenheit=True,
           time_valid=True, history_version=12, indoor_aqi=33, current_bin=dict(readings), device=device,
           advice=dict(headline="Open a window.", detail="CO₂ is up 102 ppm in 30 minutes.",
                       outdoor="Outside is clean.", mood=4),
           outdoor=dict(ok=True, aqi=26, category="clean", source="AirNow", age="2 min ago",
                        dominant="PM2.5", estimated=True, pm25=4.7),
           limits=dict(co2=dict(watch=800, act=1000), pm25=dict(watch=9, act=15)))
metrics = {key: [round(v * (.8 + .2 * math.cos(i / 11)), 1) if v and i != 40 else None
                 for i in range(365)] for key, v in readings.items()}


def serve(route):
    url = urlparse(route.request.url)
    if url.path == "/api/now":
        return route.fulfill(json=now)
    if url.path == "/api/format":
        device["storage"] = True
        return route.fulfill(json=dict(ok=True))
    if url.path == "/api/check":
        return route.fulfill(body="Connected")
    if url.path == "/api/history":
        return route.fulfill(json=dict(interval_s=300, version=12, metrics={k:v[-288:] for k,v in metrics.items()}))
    if url.path == "/api/archive":
        interval = int(parse_qs(url.query)["interval"][0])
        size = {1800:336,7200:360,86400:365}[interval]
        return route.fulfill(json=dict(interval_s=interval, end=int(time.time())//interval*interval,
                                       rows=list(zip(*metrics.values()))[-size:]))
    if url.path in ("/", "/settings"):
        html = page("settings" if url.path == "/settings" else "index")
        html = re.sub("%([A-Z0-9_]+)%", lambda m:str(values.get(m[1], "")), html)
        return route.fulfill(body=html, content_type="text/html")
    route.abort()


with sync_playwright() as pw:
    browser = pw.chromium.launch(executable_path=os.getenv("CHROME"))
    errors = []
    for width in (390, 1180):
        tab = browser.new_page(viewport={"width":width,"height":900})
        tab.on("pageerror", lambda error: errors.append(str(error)))
        tab.route("**/*", serve)
        tab.set_default_timeout(4000)
        tab.goto("http://paperair.test/")
        tab.wait_for_selector("#tiles button")
        assert "warming up" in tab.inner_text("#tiles")
        assert tab.evaluate("document.documentElement.scrollWidth<=innerWidth")
        tab.select_option("#overlay","temp")
        tab.wait_for_function("document.querySelector('#legend').textContent.includes('Temperature')")
        tab.click("#annotate")
        assert "Cooking" in tab.inner_text("#notes")
        tab.screenshot(path=out/f"dashboard-{width}.png",full_page=True)
        for count in (12,72,144,288,336,360,365):
            tab.click(f'[data-r="{count}"]')
            tab.wait_for_function(f"hist.interval_s=={ {336:1800,360:7200,365:86400}.get(count,300) } && C.pts.length=={count}")
        tab.select_option("#overlay","yesterday")
        tab.wait_for_function("document.querySelector('#legend').textContent.includes('previous day')")
        tab.screenshot(path=out/f"compare-{width}.png",full_page=True)
        for state in ("out of range","not responding"):
            device["sfa40"]=state
            tab.evaluate("load()")
            assert state in tab.inner_text("#tiles")
        now["hcho_fitted"]=False
        tab.evaluate("load()")
        assert "HCHO" not in tab.inner_text("#tiles")
        now["hcho_fitted"]=True
        device["sfa40"]="warming up"
        assert tab.is_hidden("#format")
        assert tab.inner_text("#outside").count("PM2.5") == 1
        now["outdoor"]["dominant"]="OZONE"
        tab.evaluate("load()")
        assert "AirNow · OZONE" in tab.inner_text("#outside")
        now["outdoor"]["dominant"]="PM2.5"
        device["storage"]=False
        tab.evaluate("load()")
        assert tab.is_visible("#format") and "Not working" in tab.inner_text("#device")
        tab.once("dialog", lambda dialog: dialog.accept())
        tab.click("#format")
        tab.wait_for_function("document.querySelector('#format').hidden")
        tab.goto("http://paperair.test/settings")
        tab.evaluate("document.querySelectorAll('details').forEach(d=>d.open=true)")
        tab.select_option("#profile","2")
        assert tab.input_value("[name=pl_big]")=="2"
        assert tab.evaluate("document.forms[0].checkValidity()")
        for key in ("mqtt","outdoor"):
            tab.click(f'[data-check="{key}"]')
            tab.wait_for_function(f"""document.querySelector('[data-check="{key}"]+output').textContent=='Connected'""")
        tab.evaluate("window.scrollTo(0,0)")
        tab.screenshot(path=out/f"settings-{width}.png",full_page=True)
        assert tab.evaluate("document.documentElement.scrollWidth<=innerWidth")
        tab.close()
    browser.close()
    assert not errors, errors
    print("Desktop and mobile simulations passed.")
