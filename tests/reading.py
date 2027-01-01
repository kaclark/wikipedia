# /// script
# dependencies = ["playwright"]
# ///
"""Exercise account reading state. Use only against a disposable database."""

import os
import secrets
import sys

from playwright.sync_api import expect, sync_playwright

base = os.getenv("READER_URL", "http://localhost:19332")


def check(browser):
    ctx = browser.new_context(viewport={"width": 1366, "height": 864})
    p = ctx.new_page()
    p.set_default_timeout(16000)
    errors = []
    p.on("pageerror", lambda e: errors.append(str(e)))
    user = "reader" + secrets.token_hex(6)
    password = secrets.token_hex(16)
    tabs = p.locator(".reader-tab")
    selected = p.locator(".reader-tab a[aria-current]")
    visits = p.locator(".visit a")

    def visit(path):
        p.goto(base + path, wait_until="domcontentloaded")
        p.evaluate("document.fonts.ready")

    def login(name):
        p.fill("[name=username]", name)
        p.fill("[name=password]", password)
        p.click(".auth button")
        expect(p.locator(".profile summary")).to_contain_text(name)

    def logout():
        p.click(".profile summary")
        p.click(".profile form button")
        expect(p.locator(".shelf")).to_have_count(0)

    def fits():
        assert p.evaluate("document.documentElement.scrollWidth <= innerWidth"), p.url

    def visible_tab():
        p.evaluate("document.fonts.ready")
        expect(selected).to_be_in_viewport(ratio=0.99)
        fits()

    def restored():
        expect(selected).to_have_text("Philosophy")
        p.evaluate("document.fonts.ready")
        p.wait_for_timeout(500)
        offset = p.evaluate("scrollY")
        assert abs(offset - 1800) < 150, offset

    visit("/wiki/Philosophy")
    expect(tabs).to_have_count(0)
    visit("/history")
    expect(p).to_have_url(base + "/login?to=history")
    p.click(".auth a")
    login(user)
    expect(p).to_have_url(base + "/history")
    expect(visits).to_have_count(0)
    p.click(".add-tab")
    p.fill("#query", "Albert Einstein")
    p.click("#suggestions a[href='/wiki/Albert_Einstein']")
    expect(selected).to_have_text("Albert Einstein")
    visit("/wiki/Quantum_mechanics")
    visit("/wiki/Philosophy")
    visit("/wiki/Philosophy")
    expect(tabs).to_have_count(3)
    first_set = p.locator(".set-picker [name=set]").first.input_value()
    with p.expect_response(lambda r: r.url.endswith("/reading")) as response:
        p.evaluate("scrollTo(0,1800)")
    assert response.value.status == 200
    p.click(".set-picker summary")
    p.fill(".set-picker [name=name]", "Art & culture")
    p.click(".set-picker .primary")
    expect(p).to_have_url(base + "/new")
    expect(tabs).to_have_count(0)
    visit("/wiki/Philosophy")
    assert p.evaluate("scrollY") < 100
    visit("/wiki/Mount_Fuji")
    p.click(".set-picker summary")
    p.click('.set-choice:has-text("Main")')
    restored()
    p.keyboard.press("Alt+Shift+ArrowUp")
    expect(selected).to_have_text("Mount Fuji")
    p.keyboard.press("Alt+Shift+ArrowDown")
    restored()
    print("Independent sets, duplicate tabs and scroll restoration OK", flush=True)
    p.click('button[aria-label="Close Philosophy"]')
    expect(selected).to_have_text("Quantum mechanics")
    p.click(".history-link")
    expect(visits).to_have_count(4)
    p.fill(".history-search input", "PHIL")
    p.click(".history-search button")
    expect(visits).to_have_text(["Philosophy"])
    visits.first.click()
    restored()
    p.keyboard.press("Alt+Shift+ArrowRight")
    expect(selected).to_have_text("Albert Einstein")
    p.click(".set-picker summary")
    p.select_option(".set-picker select", label="Art & culture")
    p.click(".set-picker .action")
    expect(p.locator(".set-picker summary")).to_have_text("Art & culture")
    expect(tabs).to_have_count(3)
    tab = p.locator("#reading-tabs").get_attribute("data-tab")
    for width in (390, 320):
        p.set_viewport_size({"width": width, "height": 800})
        visit("/wiki/Mount_Fuji")
        visible_tab()
        assert tabs.last.locator("a[aria-current]").count() == 1
        p.keyboard.press("Alt+Shift+ArrowRight")
        expect(selected).to_have_text("Albert Einstein")
        visible_tab()
        p.click(".set-picker summary")
        fits()
        p.click(".set-picker a[href='/sets']")
        fits()
        expect(p.locator(".set-card")).to_have_count(2)
    print("History search, reopening, move and narrow tabs OK", flush=True)
    card = p.locator(".active-set")
    card.locator(".set-actions > details > summary").click()
    card.locator("input[name=name]").fill("Science")
    card.locator(".action").click()
    expect(card.locator("h2")).to_have_text("Science")
    logout()
    visit("/register")
    login(user + "2")
    visit("/history")
    expect(tabs).to_have_count(0)
    expect(visits).to_have_count(0)
    token = p.locator(".profile input[name=csrf]").input_value()

    def post(**data):
        return ctx.request.post(base + "/reading", headers={"Origin": base},
                                form={"csrf": token, **data}, max_redirects=0).status

    assert post(op="clear", csrf="bad") == 403
    assert post(op="switch", set=first_set) == 409
    assert post(op="close", tab=tab) == 409
    assert post(op="position", tab=tab, y="10", wide="800", progress="100") == 409
    assert post(op="delete", set=p.locator(".set-picker [name=set]").input_value()) == 409
    logout()
    visit("/login")
    login(user)
    expect(tabs).to_have_count(3)
    visit("/sets")
    expect(card.locator("h2")).to_have_text("Science")
    card.locator(".set-actions > details > summary").click()
    card.locator(".erase summary").click()
    card.locator(".erase button").click()
    expect(p.locator(".set-card")).to_have_count(1)
    expect(tabs).to_have_count(2)
    for headers in ({"Purpose": "prefetch"}, {"Sec-Purpose": "prefetch"}):
        assert ctx.request.get(base + "/wiki/Japan", headers=headers).ok
    assert ctx.request.get(base + "/copy/Japan").ok
    p.click(".history-link")
    fits()
    expect(visits).to_have_count(4)
    p.locator(".visit button").first.click()
    expect(visits).to_have_count(3)
    p.click(".erase summary")
    p.click(".erase button")
    expect(visits).to_have_count(0)
    expect(tabs).to_have_count(2)
    assert not errors, errors
    ctx.close()
    print("Isolation, sign-in persistence, deletion and history clearing OK", flush=True)


with sync_playwright() as pw:
    for engine in sys.argv[1:] or ["chromium"]:
        print(engine, flush=True)
        browser = getattr(pw, engine).launch()
        check(browser)
        browser.close()
