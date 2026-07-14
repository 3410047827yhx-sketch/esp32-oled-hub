"""Embed the mobile editor into a PROGMEM C++ header."""

from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "web" / "index.html"
TARGET = ROOT / "ESP32OLEDHub" / "web_ui.h"


def main() -> None:
    html = SOURCE.read_text(encoding="utf-8")
    marker = "OLEDHUBHTML"
    if f"){marker}" in html:
        raise SystemExit(f"HTML contains reserved raw-string marker: {marker}")
    TARGET.write_text(
        "#pragma once\n\n"
        "const char HUB_WEB_UI[] PROGMEM = R\""
        + marker
        + "(\n"
        + html
        + "\n)"
        + marker
        + "\";\n",
        encoding="utf-8",
    )


if __name__ == "__main__":
    main()
