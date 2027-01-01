# /// script
# dependencies = ["playwright"]
# ///
"""Check theme persistence across navigation, early clicks and script failures."""

import os
import sys

from playwright.sync_api import expect, sync_playwright

base = os.getenv("READER_URL", "http://localhost:9332")


def check_palette(page, dark):
    expect(page.get_by_role("switch", name="Toggle dark mode")).to_be_checked(checked=dark)
    expect(page.locator("body")).to_have_css(
        "background-color", "rgb(34, 35, 32)" if dark else "rgb(235, 230, 217)"
    )
    if page.locator("article").count():
        expect(page.locator(".prose p").first).to_have_css(
            "color", "rgb(222, 217, 205)" if dark else "rgb(52, 49, 43)"
        )
    icons = page.locator(".account .round svg")
    expect(icons.nth(int(dark))).to_be_visible()
    expect(icons.nth(int(not dark))).to_be_hidden()


with sync_playwright() as playwright:
    for engine in sys.argv[1:] or ["chromium"]:
        browser = getattr(playwright, engine).launch()
        context = browser.new_context(color_scheme="light", service_workers="block")
        errors = []
        page = context.new_page()
        page.on("pageerror", lambda err: errors.append(str(err)))
        # Reproduce an early press, before the whole page is ready. A separate,
        # slow .wasm request used to leave the visible button inert here.
        page.route("**/client.wasm", lambda route: route.abort())
        page.add_init_script("""
          if (!sessionStorage.getItem('early-click')) {
            const early = new MutationObserver(() => {
              const button = document.querySelector('[data-action=theme]');
              if (!button) return;
              early.disconnect();
              sessionStorage.setItem('early-click', document.readyState);
              button.click();
            });
            early.observe(document, {childList:true,subtree:true});
          }
        """)
        theme = page.locator("[data-action=theme]")

        def check(dark):
            expect(page.locator("html")).to_have_attribute(
                "data-theme", "dark" if dark else "light"
            )
            check_palette(page, dark)
            assert page.evaluate("document.body.scrollWidth <= innerWidth")

        page.goto(base + "/wiki/Albert_Einstein", wait_until="domcontentloaded")
        # WebKit can deliver the first mutation batch just after parsing.
        assert page.evaluate("sessionStorage.getItem('early-click')") in ("loading", "interactive")
        check(True)
        page.reload(wait_until="domcontentloaded")
        check(True)
        page.set_viewport_size({"width": 320, "height": 740})
        for _ in range(5):
            theme.click()
            check(False)
            theme.click()
            check(True)
        page.goto(base + "/", wait_until="domcontentloaded")
        check(True)
        expect(page.locator('.account [role="switch"]')).to_have_count(1)
        theme.press("Space")
        check(False)
        page.go_back(wait_until="domcontentloaded")
        check(False)
        tab = context.new_page()
        tab.goto(base + "/offline.html")
        tab.locator("[data-action=theme]").click()
        check(True)
        tab.close()
        # A second window may use the server form (blocked browser bridge)
        # or an older release that writes only the local storage preference.
        fallback = context.new_page()
        fallback.route("**/host.js*", lambda route: route.abort())
        fallback.goto(base + "/", wait_until="domcontentloaded")
        check_palette(fallback, True)
        fallback.get_by_role("switch").click()
        check_palette(fallback, False)
        page.bring_to_front()
        if not page.evaluate("'cookieStore' in window"):
            # Headless windows can all report focus, even after bring_to_front.
            page.evaluate("window.dispatchEvent(new Event('focus'))")
        check(False)
        assert page.evaluate("localStorage.night") == "0"
        fallback.evaluate("localStorage.setItem('night', '1')")
        check(True)
        fallback.close()
        page.reload(wait_until="domcontentloaded")
        check(True)
        page.emulate_media(color_scheme="light")
        check(True)
        context.clear_cookies()
        page.evaluate("localStorage.clear()")
        page.emulate_media(color_scheme="dark")
        page.reload(wait_until="domcontentloaded")
        check(True)
        assert not errors, errors
        context.close()

        # A link followed immediately after a click must carry the preference
        # in the next HTML response, even if its browser bridge never loads.
        linked = browser.new_page(service_workers="block", color_scheme="light")
        linked.add_init_script("""
            Object.defineProperty(window, 'localStorage', {
                get() { throw new Error('Storage unavailable'); }
            });
        """)
        linked.goto(base + "/", wait_until="domcontentloaded")
        linked.get_by_role("switch").click()
        linked.route("**/host.js*", lambda route: route.abort())
        linked.locator('#topics a[href="/wiki/Philosophy"]').click()
        linked.wait_for_url("**/wiki/Philosophy", wait_until="domcontentloaded")
        check_palette(linked, True)
        linked.unroute("**/host.js*")
        linked.locator('.introduction a[href^="/wiki/"]').first.click()
        linked.wait_for_load_state("domcontentloaded")
        assert not linked.url.endswith("/wiki/Philosophy")
        check_palette(linked, True)
        linked.get_by_role("switch").click()
        linked.locator(".brand").click()
        linked.wait_for_url(base + "/", wait_until="domcontentloaded")
        check_palette(linked, False)
        linked.close()

        # The server form works without any script. Hit the icon, the edge
        # of its touch target and the keyboard, then follow a link.
        plain = browser.new_page(java_script_enabled=False, color_scheme="light")
        plain.goto(base + "/wiki/Albert_Einstein", wait_until="domcontentloaded")
        switch = plain.get_by_role("switch", name="Toggle dark mode")
        check_palette(plain, False)
        switch.click()
        check_palette(plain, True)
        switch.click(position={"x": 4, "y": 20})
        check_palette(plain, False)
        switch.press("Space")
        check_palette(plain, True)
        plain.locator(".brand").click()
        plain.wait_for_url(base + "/", wait_until="domcontentloaded")
        check_palette(plain, True)
        browser.close()
        print(engine, "passed", flush=True)
