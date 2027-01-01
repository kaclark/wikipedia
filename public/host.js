// Browser imports and event bindings for the freestanding C module.
if ("serviceWorker" in navigator) navigator.serviceWorker.register("/sw.js");
const $ = (selector) => document.querySelector(selector);
const decoder = new TextDecoder(),
  encoder = new TextEncoder();
let wasm, timer, request;
function text(ptr) {
  const bytes = new Uint8Array(wasm.memory.buffer);
  return decoder.decode(bytes.subarray(ptr, bytes.indexOf(0, ptr)));
}
function action(name) {
  const bytes = new Uint8Array(wasm.memory.buffer, wasm.address(), 48);
  encoder.encodeInto(name.slice(0, 40) + "\0", bytes);
  wasm.action(wasm.address());
}
let graph, input;
// Commit synchronously so even an immediate navigation sends the preference.
function saveThemeCookie(value) {
  try {
    if (themeCookie() === String(value)) return;
    document.cookie =
      "wreader_theme=" +
      value +
      "; Path=/; Max-Age=31536000; SameSite=Lax" +
      (location.protocol === "https:" ? "; Secure" : "");
  } catch {}
}
function themeCookie() {
  return document.cookie.match(/(?:^|;\s*)wreader_theme=([01])(?:;|$)/)?.[1];
}
const env = {
  sin: Math.sin,
  cos: Math.cos,
  read_num: (s, k) => +($(text(s))?.getAttribute(text(k)) ?? -1),
  set_num: (s, k, v) => $(text(s)).setAttribute(text(k), v),
  set(s, k, v) {
    const el = $(text(s)),
      key = text(k);
    if (!el) return;
    if (key === "textContent") el.textContent = text(v);
    else if (v) el.setAttribute(key, text(v));
    else el.removeAttribute(key);
  },
  svg_point: (s, x, y) =>
    $(text(s)).setAttribute("transform", "translate(" + x + " " + y + ")"),
  view: (...v) => graph?.setAttribute("viewBox", v.join(" ")),
  focus_input: () => input?.focus(),
  cycle_reading(sets, step) {
    const choices = [
      ...document.querySelectorAll(sets ? ".set-choice" : ".reader-tab a"),
    ];
    if (!choices.length) return;
    const index = choices.findIndex((el) =>
      el.matches(".chosen,[aria-current],.last-selected"),
    );
    choices[
      index < 0 ? 0 : (index + step + choices.length) % choices.length
    ].click();
  },
  sync_theme(dark) {
    document.documentElement.dataset.theme = dark ? "dark" : "light";
    const control = $("[data-action=theme]");
    if (control instanceof HTMLInputElement) {
      control.checked = !!dark;
    } else if (control?.name === "reader_theme") {
      control.setAttribute("aria-checked", String(!!dark));
      control.value = dark ? "0" : "1";
    } else {
      // Older downloaded articles have a plain toggle button.
      control?.setAttribute("aria-pressed", String(!!dark));
    }
  },
  load: (k) => {
    const key = text(k);
    if (key === "night") {
      try {
        const saved = themeCookie();
        if (saved !== undefined) {
          // A script-free tab can change just the cookie.
          try {
            if (localStorage.getItem(key) !== saved)
              localStorage.setItem(key, saved);
          } catch {}
          return +saved;
        }
      } catch {}
    }
    try {
      const value = localStorage.getItem(key);
      if (key !== "night") return +value;
      if (value === "1" || value === "0") {
        saveThemeCookie(value); // Migrate settings saved by earlier releases.
        return +value;
      }
    } catch {
      if (key === "night" && document.documentElement.dataset.theme === "dark")
        return 1;
    }
    return key === "night" ? -1 : 0;
  },
  store: (k, v) => {
    const key = text(k);
    if (key === "night") saveThemeCookie(v);
    try {
      localStorage.setItem(key, v);
    } catch {}
  },
  suggest(delay) {
    clearTimeout(timer);
    request?.abort();
    if (!delay) return;
    timer = setTimeout(async () => {
      request = new AbortController();
      try {
        const response = await fetch(
          "/suggest?q=" + encodeURIComponent(input.value),
          { signal: request.signal },
        );
        if (response.ok) {
          $("#suggestions").innerHTML = await response.text();
          wasm.result(1);
        }
      } catch {
        wasm.result(0);
      }
    }, delay);
  },
  offline,
};
// Cache API calls stay in the host. Only anonymous article copies enter this cache.
async function offline(op) {
  const button = $("#download"),
    list = $("#copies");
  if (!button && !list) return;
  try {
    const cache = await caches.open("reader-copies");
    if (list) {
      for (const req of await cache.keys()) {
        const link = document.createElement("a");
        link.href = req.url.replace("/copy/", "/wiki/");
        link.textContent = decodeURIComponent(
          new URL(req.url).pathname.slice(6),
        ).replaceAll("_", " ");
        const remove = document.createElement("button");
        remove.textContent = "Remove";
        const row = document.createElement("div");
        row.className = "row";
        remove.onclick = async () => {
          await cache.delete(req);
          row.remove();
        };
        row.append(link, remove);
        list.append(row);
      }
      return;
    }
    const url = "/copy/" + button.dataset.path;
    if (op === 1) {
      const response = await fetch(url, { credentials: "omit" });
      if (!response.ok || response.headers.get("X-Reader-Copy") !== "1")
        throw Error();
      await cache.put(url, response);
    }
    if (op === 2) await cache.delete(url);
    wasm.status((await cache.match(url)) ? 1 : 0);
  } catch {
    if (!window.isSecureContext) {
      if (button) button.hidden = true;
      if (list) list.textContent = "Offline reading needs HTTPS or localhost.";
    } else wasm.status(-1);
  }
}
// Docker embeds the freestanding module here so the first paint and the
// first click never depend on a second request for the Wasm bytes.
const bytes = Uint8Array.from(atob("@CLIENT_WASM@"), (c) => c.charCodeAt(0));
try {
  wasm = new WebAssembly.Instance(new WebAssembly.Module(bytes), { env })
    .exports;
} catch (error) {
  console.warn("Reader controls are using the HTML fallback.", error);
}
const systemTheme = matchMedia("(prefers-color-scheme: dark)");
function restoreAppearance() {
  wasm.restore(systemTheme.matches);
}
function bindAppearance() {
  restoreAppearance();
  // Server form submissions update the cookie without a storage event.
  addEventListener("pageshow", restoreAppearance);
  addEventListener("focus", restoreAppearance);
  document.addEventListener("visibilitychange", () => {
    if (!document.hidden) restoreAppearance();
  });
  window.cookieStore?.addEventListener("change", (event) => {
    if (event.changed.some((cookie) => cookie.name === "wreader_theme"))
      restoreAppearance();
  });
  addEventListener("storage", (event) => {
    // An older tab can still write only local storage. Ignore superseded events.
    if (
      event.key === "night" &&
      (event.newValue === "1" || event.newValue === "0") &&
      event.storageArea.getItem("night") === event.newValue
    )
      saveThemeCookie(event.newValue);
    if (!event.key || event.key === "night" || event.key === "size")
      restoreAppearance();
  });
  systemTheme.addEventListener("change", restoreAppearance);
  document.addEventListener(
    "change",
    ({ target }) => {
      if (target.matches(".theme-switch")) action("theme");
    },
    true,
  );
  // A single submit button works both before and after the module starts.
  document.addEventListener(
    "click",
    (event) => {
      if (!event.target.closest("button[data-action=theme]")) return;
      action("theme");
      event.preventDefault();
    },
    true,
  );
  document.addEventListener("click", (event) => {
    const trigger = event.target.closest("[data-action]");
    if (trigger && trigger.dataset.action !== "theme")
      action(trigger.dataset.action);
    if (!event.target.closest(".search")) action("dismiss");
  });
}

function bindReading(desk) {
  const picker = desk.querySelector(".set-picker");
  const selected = desk.querySelector(
    ".reader-tab a[aria-current],.last-selected",
  );
  const rail = desk.querySelector(".tab-rail");
  if (selected) {
    const tab = selected.parentElement;
    const reveal = () => {
      const box = tab.getBoundingClientRect();
      const view = rail.getBoundingClientRect();
      if (box.left < view.left || box.right > view.right)
        rail.scrollLeft += box.left - view.left + (box.width - view.width) / 2;
    };
    new ResizeObserver(reveal).observe(rail);
    document.fonts.ready.then(reveal);
    addEventListener("pageshow", reveal, { once: true });
  }
  document.addEventListener("click", (e) => {
    if (!picker.contains(e.target)) picker.open = false;
  });
  document.addEventListener("keydown", (e) => {
    if (e.key === "Escape" && picker.open) {
      picker.open = false;
      picker.querySelector("summary").focus();
    }
    if (!e.altKey || !e.shiftKey || e.metaKey || e.ctrlKey) return;
    const key = {
      ArrowLeft: "leftTab",
      ArrowRight: "rightTab",
      ArrowUp: "prevSet",
      ArrowDown: "nextSet",
    }[e.key];
    if (key) {
      e.preventDefault();
      action(key);
    }
  });
  // A restored document may show tabs from a previous account or set.
  addEventListener("pageshow", (e) => {
    if (e.persisted) location.reload();
  });
  if ($(".new-page")) input?.focus({ preventScroll: true });
  const { tab, token, y, wide, progress } = desk.dataset;
  if (!tab) return;
  const range = () =>
    Math.max(0, document.documentElement.scrollHeight - innerHeight);
  let pending,
    dirty = false;
  if (!location.hash && +y > 0) {
    document.fonts.ready.then(() => {
      if (!dirty && !scrollY)
        scrollTo(0, wasm.resume(+y, +wide, +progress, innerWidth, range()));
    });
  }
  function savePosition() {
    if (!dirty) return;
    clearTimeout(pending);
    const offset = Math.max(0, Math.round(scrollY));
    const data = new URLSearchParams({
      csrf: token,
      op: "position",
      tab,
      y: offset,
      wide: innerWidth,
      progress: wasm.progress(offset, range()),
    });
    dirty = !navigator.sendBeacon("/reading", data);
  }
  addEventListener(
    "scroll",
    () => {
      dirty = true;
      clearTimeout(pending);
      pending = setTimeout(savePosition, 400);
    },
    { passive: true },
  );
  document.addEventListener("visibilitychange", () => {
    if (document.hidden) savePosition();
  });
  document.addEventListener(
    "click",
    (e) => {
      if (e.target.closest("a,button[type=submit],form button")) savePosition();
    },
    true,
  );
  addEventListener("pagehide", savePosition);
}

function bindDocument() {
  graph = $("#graph");
  input = $("#query");
  wasm.init();
  const desk = $("#reading-tabs");
  if (desk) bindReading(desk);
  const contents = $("#contents");
  if (contents) {
    const mobile = matchMedia("(max-width: 950px)");
    contents.open = !mobile.matches;
    mobile.onchange = () => {
      contents.open = !mobile.matches;
    };
    const links = [...contents.querySelectorAll("a")];
    const sections = links.map((link, i) => {
      link.id = "t" + i;
      return document.getElementById(decodeURIComponent(link.hash.slice(1)));
    });
    const update = () =>
      wasm.position(
        (100 * scrollY) / Math.max(1, document.body.scrollHeight - innerHeight),
        Math.max(
          0,
          sections.findLastIndex(
            (el) => el && el.getBoundingClientRect().top < 100,
          ),
        ),
      );
    update();
    addEventListener("scroll", update, { passive: true });
  }
  input?.addEventListener("input", () => wasm.input(input.value.trim().length));
  document.addEventListener("keydown", (event) => {
    if (event.key === "Escape") action("dismiss");
    if (
      event.key === "/" &&
      input &&
      !event.target.matches("input,select,textarea") &&
      !event.ctrlKey &&
      !event.metaKey
    ) {
      event.preventDefault();
      action("focus");
    }
  });
  graph?.addEventListener("pointerdown", (event) => {
    if (!event.target.closest("a")) graph.setPointerCapture(event.pointerId);
  });
  graph?.addEventListener("pointermove", (event) => {
    if (graph.hasPointerCapture(event.pointerId)) {
      const ratio = Math.max(900 / graph.clientWidth, 620 / graph.clientHeight);
      wasm.drag(event.movementX * ratio, event.movementY * ratio);
    }
  });
}
if (wasm) {
  bindAppearance();
  if (document.readyState === "loading")
    document.addEventListener("DOMContentLoaded", bindDocument, { once: true });
  else bindDocument();
}
