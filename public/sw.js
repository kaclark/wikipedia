// Service worker event adapter. No account, search, or library responses are cached.
const shell = "reader-shell-@ASSET_VERSION@";
const assets = [
  "/offline.html",
  "/style.css",
  "/inter.woff2",
  "/serif.woff2",
  "/icons.svg",
  "/mark.svg",
  "/host.js",
  "/manifest.json",
  "/icon-192.png",
  "/icon-512.png",
  "/maskable.png",
];
self.addEventListener("install", (e) =>
  e.waitUntil(
    caches
      .open(shell)
      .then((c) => c.addAll(assets.map(path => new Request(path, { cache: "reload" }))))
      .then(() => self.skipWaiting()),
  ),
);
self.addEventListener("activate", (e) =>
  e.waitUntil(
    (async () => {
      for (const key of await caches.keys())
        if (key.startsWith("reader-shell-") && key !== shell)
          await caches.delete(key);
      await self.clients.claim();
    })(),
  ),
);
self.addEventListener("fetch", (e) => {
  const url = new URL(e.request.url);
  if (url.origin !== location.origin || e.request.method !== "GET") return;
  if (assets.includes(url.pathname)) {
    // Fetch the exact URL (including its revision) while online. An offline
    // article may refer to an earlier revision, so fall back by pathname.
    e.respondWith(
      fetch(e.request, { cache: url.searchParams.has("v") ? "default" : "no-cache" })
        .catch(() => caches.match(url.pathname, { cacheName: shell })),
    );
  } else if (e.request.mode === "navigate") {
    e.respondWith(
      fetch(e.request).catch(async () => {
        if (url.pathname.startsWith("/wiki/")) {
          const copy = await caches.match("/copy/" + url.pathname.slice(6));
          if (copy) return copy;
        }
        return caches.match("/offline.html", { cacheName: shell });
      }),
    );
  }
});
