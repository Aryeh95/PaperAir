"""Build self-contained offline pages and compress the static dashboard."""
import gzip
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1] if "__file__" in globals() else Path.cwd()


def page(name):
    web = ROOT / "web"
    html = (web / f"{name}.html").read_text(encoding="utf8")
    html = html.replace("<!-- style -->", (web / "style.css").read_text(encoding="utf8"))
    if "<!-- script -->" in html:
        html = html.replace("<!-- script -->", (web / f"{name}.js").read_text(encoding="utf8"))
    return html


def generate():
    out = ROOT / "include/web_assets.h"
    lines = ["#pragma once"]
    for name in ("login", "settings", "saved"):
        lines.append(f'static const char k{name.title()}Page[] PROGMEM = R"HTML({page(name)})HTML";')
    data = gzip.compress(page("index").encode(), mtime=0)
    lines.append("static const uint8_t kPage[] PROGMEM = {" + ",".join(map(str, data)) + "};")
    content = "\n".join(lines) + "\n"
    if not out.exists() or out.read_text(encoding="utf8") != content:
        out.write_text(content, encoding="utf8")


if __name__ == "__main__" or "Import" in globals():
    generate()
