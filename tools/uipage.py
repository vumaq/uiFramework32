"""uiFramework32: builds a project's settings pages into a header for its firmware.

A project's tools/make_page.py calls it:

    sys.path.insert(0, str(ROOT / "uiFramework32" / "tools"))
    import uipage
    uipage.build(ROOT, ROOT / "valve32" / "page.h", [("index.html", "PAGE_GZ"), ("admin.html", "ADMIN_GZ")])

For each page (in the project's web/): the Tailwind CSS from web/page.css goes in place of
<link rel="stylesheet" href="page.css">, uiFramework32's web/ui.js in place of <script src="ui.js"></script>, and any
other <script src="x.js"></script> with web/x.js. Then it's gzipped into the header as a PROGMEM byte array.

The board serves the pages from its own Wi-Fi network, where phones have no internet, so everything goes inside the
page, nothing from a CDN. Needs Tailwind's standalone CLI (no Node):

    gh release download v4.3.5 -R tailwindlabs/tailwindcss -p tailwindcss-linux-x64 \\
        -D ~/.cache/tailwindcss/v4.3.5 && chmod +x ~/.cache/tailwindcss/v4.3.5/tailwindcss-linux-x64

or set TAILWINDCSS to where it is.
"""
import gzip
import os
import pathlib
import re
import subprocess
import sys

TAILWIND_VERSION = "4.3.5"
HERE = pathlib.Path(__file__).resolve().parent.parent  # uiFramework32
LINK = '<link rel="stylesheet" href="page.css">'
SCRIPT = re.compile(r'<script src="([\w.-]+\.js)"></script>')


def tailwind():
    exe = os.environ.get("TAILWINDCSS") or os.path.expanduser(
        f"~/.cache/tailwindcss/v{TAILWIND_VERSION}/tailwindcss-linux-x64")
    if not os.access(exe, os.X_OK):
        sys.exit(f"Tailwind's CLI isn't at {exe}: see the top of {__file__} for getting it")
    return exe


def c_array(name, data):
    rows = ",\n".join(",".join(str(b) for b in data[i:i + 32]) for i in range(0, len(data), 32))
    return f"const uint8_t {name}[] PROGMEM = {{\n{rows}}};\n"


def build(root, out, pages, extra=None):
    """pages: [(file in web/, C name)]. extra: a function returning more C to put in the header."""
    root = pathlib.Path(root)
    web = root / "web"
    css = subprocess.run([tailwind(), "--input", str(web / "page.css"), "--minify"],
                         check=True, capture_output=True, text=True, cwd=web).stdout.strip()
    parts = ["// The web pages, gzipped, made by tools/make_page.py (with uiFramework32) from web/: change those, not this.\n"
             "#pragma once\n"]
    for name, var in pages:
        html = (web / name).read_text()
        if html.count(LINK) != 1:
            sys.exit(f"web/{name} needs exactly one {LINK}")
        page = html.replace(LINK, f"<style>{css}</style>")

        def inline(m):
            f = HERE / "web" / "ui.js" if m.group(1) == "ui.js" else web / m.group(1)
            js = f.read_text()
            if "</script" in js.lower():  # it would end the script there
                sys.exit(f"{f} has </script in it: write it as <\\/script")
            return f"<script>{js}</script>"
        page = SCRIPT.sub(inline, page)
        # stored gzipped (a third of the size in flash, and quicker over the board's Wi-Fi); every browser takes it
        gz = gzip.compress(page.encode(), compresslevel=9, mtime=0)
        parts.append(c_array(var, gz))
        print(f"web/{name}: {len(page)} bytes ({len(css)} of them CSS), {len(gz)} gzipped")
    if extra:
        parts.append(extra())
    pathlib.Path(out).write_text("".join(parts))
