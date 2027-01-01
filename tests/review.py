# /// script
# dependencies = ["playwright"]
# ///
"""Capture representative desktop and phone article layouts with uv run tests/review.py."""

import os
import sys
from pathlib import Path
from playwright.sync_api import sync_playwright

base = os.getenv("READER_URL", "http://localhost:9332")
output = Path(os.getenv("SHOTS", "/tmp/reader-review"))
output.mkdir(exist_ok=True)
articles = sys.argv[1:] or [
    "Albert_Einstein",
    "Japan",
    "Quantum_mechanics",
    "The_Great_Wave_off_Kanagawa",
    "Philosophy",
    "Aurora",
    "Python_(programming_language)",
    "New_York_City",
    "List_of_countries_and_dependencies_by_population",
    "Mathematics",
]
details = {
    "Albert_Einstein": ".facts summary",
    "New_York_City": ".facts summary",
    "Quantum_mechanics": "#Mathematical_formulation",
    "Python_(programming_language)": "pre",
    "List_of_countries_and_dependencies_by_population": "table.wikitable",
}
with sync_playwright() as playwright:
    browser = playwright.chromium.launch()
    page = browser.new_page(service_workers="block")
    errors = []
    page.on("pageerror", lambda error: errors.append(str(error)))
    for article in articles:
        for width in [1366, 1920, 390]:
            page.set_viewport_size({"width": width, "height": 930})
            response = page.goto(
                f"{base}/wiki/{article}", wait_until="domcontentloaded", timeout=90000
            )
            assert response.ok, (response.status, article)
            page.wait_for_selector("html[data-theme] article h1")
            page.evaluate("document.fonts.ready")
            page.wait_for_timeout(750)
            assert page.evaluate("document.body.scrollWidth") <= width, (article, width)
            if width == 1920:
                assert page.locator(".reader").bounding_box()["width"] >= 1500
                intro = page.locator(".prose .introduction").first
                if intro.count():
                    assert 750 <= intro.bounding_box()["width"] <= 930, article
            print(article, width, flush=True)
            page.screenshot(path=output / f"{article}-{width}.png")
            if article in details:
                selector = details[article]
                element = page.locator(selector).first
                if selector.endswith("summary"):
                    element.click()
                if article == "Quantum_mechanics":
                    assert page.locator("math mfrac").count()
                element.evaluate("el=>el.scrollIntoView()")
                page.wait_for_timeout(500)
                page.screenshot(path=output / f"{article}-{width}-detail.png")
                assert page.evaluate("document.body.scrollWidth") <= width, (
                    article,
                    width,
                )
    browser.close()
    assert not errors, errors
