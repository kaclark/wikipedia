# /// script
# dependencies = ["playwright"]
# ///
"""Run only on disposable storage, as this creates two reader accounts."""

from playwright.sync_api import sync_playwright, expect
import os
import secrets

base = os.getenv("READER_URL", "http://localhost:19332")
with sync_playwright() as p:
    browser = p.chromium.launch()
    ctx = browser.new_context(viewport={"width": 1380, "height": 940})
    page = ctx.new_page()
    page.set_default_timeout(60000)
    errors = []
    page.on("pageerror", lambda e: errors.append(str(e)))

    def visit(path):
        return page.goto(base + path, wait_until="domcontentloaded")

    def credentials(name):
        page.fill("[name=username]", name)
        page.fill("[name=password]", pw)
        page.click(".auth button")

    user = "user" + secrets.token_hex(6)
    pw = secrets.token_hex(16)
    visit("/")
    page.wait_for_selector("html[data-theme]")
    page.evaluate("navigator.serviceWorker.ready")
    page.wait_for_function("!!navigator.serviceWorker.controller")
    page.click("[data-action=next]")
    expect(page.locator("#slide1")).to_be_visible()
    page.click("[data-action=theme]")
    expect(page.locator("html")).to_have_attribute("data-theme", "dark")
    page.click("[data-action=theme]")
    page.fill("#query", "Albert Einstein")
    page.wait_for_selector("#suggestions a")
    page.press("#query", "Enter")
    page.click(".row a[href='/wiki/Albert_Einstein']")
    page.wait_for_selector(".portrait img")
    print("Search and article OK", flush=True)
    page.click(".tools .save")
    page.click(".auth a")
    credentials(user)
    page.wait_for_selector(".tools .filled")
    page.click("[data-action=larger]")
    expect(page.locator("html")).to_have_attribute("data-size", "1")
    page.click("#download")
    expect(page.locator("#download span")).to_have_text("On device", timeout=30000)
    print("Registration, save and download OK", flush=True)
    visit("/map")
    page.wait_for_selector("#n0[transform]")
    assert page.locator("#graph line").count() >= 1
    page.click(".linkitem .save")
    page.wait_for_selector("#n0[transform]")
    page.click("[data-action=in]")
    expect(page.locator("#graph")).not_to_have_attribute("viewBox", "0 0 900 620")
    page.click("[data-action=reset]")
    page.screenshot(path="/tmp/reader-map.png")
    page.click('a[href="/saved"]')
    expect(page.locator(".row")).to_have_count(2)
    page.click(".profile summary")
    page.click(".profile form button")
    visit("/register")
    credentials(user + "2")
    visit("/saved")
    expect(page.locator(".empty")).to_be_visible()
    visit("/login")
    credentials(user)
    visit("/saved")
    expect(page.locator(".row")).to_have_count(2)
    page.click(".row .save")
    expect(page.locator(".row")).to_have_count(1)
    print("Map, removal, user isolation and login OK", flush=True)
    ctx.set_offline(True)
    visit("/")
    page.wait_for_selector("#copies a")
    page.click("[data-action=theme]")
    expect(page.locator("html")).to_have_attribute("data-theme", "dark")
    page.click("#copies a")
    expect(page.locator("html")).to_have_attribute("data-theme", "dark")
    page.click("[data-action=theme]")
    expect(page.locator("html")).to_have_attribute("data-theme", "light")
    expect(page.locator("article h1")).to_have_text("Albert Einstein")
    expect(page.locator(".prose p").first).to_be_visible()
    assert not page.locator(".profile").count()
    assert not errors, errors
    print("Offline navigation and anonymous article OK", flush=True)
    browser.close()
