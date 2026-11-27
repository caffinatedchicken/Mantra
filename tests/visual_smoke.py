"""Exercise the packaged WebGL page with an installed Chromium and Playwright."""
import base64
import io
import math
import os
from pathlib import Path
from PIL import Image
from playwright.sync_api import sync_playwright

page_file = Path(__file__).resolve().parents[1] / "build" / "visualizer.html"
with sync_playwright() as p:
    browser = p.chromium.launch(executable_path=os.environ.get("CHROMIUM","/usr/bin/chromium"),
        args=["--use-angle=swiftshader", "--enable-unsafe-swiftshader", "--no-sandbox"])
    page = browser.new_page(viewport={"width":400,"height":300})
    errors = []
    page.on("pageerror", lambda error: errors.append(str(error)))
    page.goto(page_file.as_uri())
    assert not page.locator("output").inner_text(), page.locator("output").inner_text()
    assert page.locator("option").count()==4
    pcm = bytes(int(128+110*math.sin(i/14)) for i in range(1024) for _ in range(2))
    for i in range(4):
        page.locator("select").select_option(index=i)
        page.evaluate("s=>{audioFrame(s); expiry=performance.now()+20000}",base64.b64encode(pcm).decode())
        page.wait_for_timeout(1800)
        assert page.evaluate("visualizer.renderer.audioLevels.bass > 0")
        pixels=Image.open(io.BytesIO(page.screenshot())).convert("RGB").crop((0,0,400,210))
        assert len(pixels.getcolors(400*210))>12,(i,pixels.getextrema())
    assert not errors, errors
    print("Four presets rendered with nonzero audio response.")
    browser.close()
