# Wikipedia Reader

Read Wikipedia from a local ZIM archive, group articles into tab sets, and explore the links between saved articles. Install the reader on your phone or desktop and keep selected articles available offline.

[Run locally](#run-locally) · [Use your own domain](#use-your-own-domain) · [Screenshots](#screenshots) · [Tabs and history](#tabs-and-reading-history)

![Explore page with search, a featured Hokusai print, topic shortcuts and illustrated article suggestions](docs/screenshots/explore.png)

## Run locally

You need Docker Compose and a Wikipedia ZIM file. The archive is a separate download. This reader was built for the December 2026 English edition. Place the archive alongside `compose.yml` or set `ZIM_FILE` in a local `.env` file. You can copy [`.env.example`](.env.example) to get started.

```sh
docker compose up --build -d
docker compose logs -f reader
```

Open [localhost on port 9332](http://localhost:9332) after the server starts listening. Opening a large archive and running the first search can take time on a hard disk. The archive is mounted read-only and excluded from the Docker build context. The image build requires internet access. The running reader uses local assets and indexes.

## Use your own domain

The reader uses relative URLs. For automatic HTTPS with Caddy, point your hostname's DNS records at your server and make TCP ports 80 and 443 available to Caddy.

1. Copy `.env.example` to `.env` if you haven't already. Git ignores `.env`.
2. Set `READER_DOMAIN` in `.env` to your hostname, without a scheme, port or path.
3. Run the following command from the project directory. Use the same pair of Compose files for updates and shutdowns.

```sh
docker compose -f compose.yml -f compose.https.yml up --build -d
```

Open your hostname over HTTPS. The optional [HTTPS configuration](compose.https.yml) keeps port 9332 inside the Docker network, enables secure session cookies and stores Caddy's certificates in a separate volume.

If you already run a reverse proxy, use the base `compose.yml` alone. Forward requests to port 9332, preserve the original `Host` header and set `SECURE_COOKIE=1` in `.env`. Your proxy sets the hostname in this setup.

## Screenshots

Select a screenshot for the full view. The examples use a demonstration account.

| Light mode | Dark mode |
|:---:|:---:|
| [![The Great Wave off Kanagawa with a section index and the woodblock print](docs/screenshots/article-light.png)](docs/screenshots/article-light.png) | [![Albert Einstein with three physics articles open in tabs](docs/screenshots/article-dark.png)](docs/screenshots/article-dark.png) |
| **Tab sets** | **Reading history** |
| [![Separate sets for Japanese art, the night sky and modern physics with progress for each article](docs/screenshots/sets.png)](docs/screenshots/sets.png) | [![Searchable reading history with last visit times and reading progress](docs/screenshots/history.png)](docs/screenshots/history.png) |

**Article map** · Follow links from *The Great Wave off Kanagawa* to Hokusai, Mount Fuji and other related articles.

[![Article map showing saved articles in burgundy and outgoing links to other articles in teal](docs/screenshots/map.png)](docs/screenshots/map.png)

<details>
<summary>Phone screenshots</summary>

| Reading | Tab sets | History |
|:---:|:---:|:---:|
| [![Dark mode article on a phone](docs/screenshots/mobile-article.png)](docs/screenshots/mobile-article.png) | [![Tab sets on a phone](docs/screenshots/mobile-sets.png)](docs/screenshots/mobile-sets.png) | [![Reading history on a phone](docs/screenshots/mobile-history.png)](docs/screenshots/mobile-history.png) |

</details>

## Reading and saving

- Press `/` to focus search. Title search includes suggestions. Select **Full text** on the results page to search article bodies.
- The article view includes section navigation, a reading progress indicator, adjustable text size, and expandable article details. The reader follows the device color scheme by default. The moon and sun switch saves your choice in this browser. A first-party cookie (`wreader_theme`) lets the server render each page in your chosen theme for up to a year. Local storage keeps the preference available for offline reading and synchronizes open tabs.
- Create an account with a username and password. **Save article** adds the canonical article and its outgoing internal links to that account. Removing the article removes its outgoing links.
- In **Article map**, use the selector to focus any saved article. Burgundy nodes are saved. The large node is the focus. Teal nodes open linked articles. Arrows point from the article containing the link to its target. Select another saved node to change focus. Pan by dragging the background and zoom with the controls.
- The map includes the focus, up to eight other recent saves, and the current page of 12 outbound links. Use the filter and page controls to inspect more links. The graph uses article links, excluding site navigation, category and file links. Redirect titles can appear separately from their canonical destinations.
- **Read offline** stores a text copy in this browser. **Offline articles** lists and removes device copies. These persist across sign-out and are visible to others using the same browser profile. Device copies do not include account information or media. Search, account changes and the map require a connection to the reader.

## Tabs and reading history

Sign in to see the tab bar. Opening an article adds a tab to your current set. Opening the same article again selects the existing tab. Use **+** to search for another article or return to a recent one. On a phone, swipe along the row to see more tabs.

- Select **Main** (the grid icon on small screens) to create or switch sets. Each set has its own tabs, active article and reading positions. For example, you can leave a history project open while you read about music in another set.
- Select **Move this tab to…** in the grid menu to send an article to a set that doesn’t already contain it. **Manage tab sets** shows every set, lets you jump to any article, and includes **Edit** for renaming or deleting a set. You always have at least one set.
- Press **Alt + Shift + Left/Right** to cycle through tabs and **Alt + Shift + Up/Down** to cycle through sets.
- **History** lists each article once, most recent first, across all your sets. Search by title and select an entry to reopen it. Remove individual entries or clear the list. Clearing history keeps your open tabs, their positions and your saved articles. Closing a tab leaves its history entry available.

These features use your account on the reader server and require a connection. The current set is shared across your signed-in devices. Reload to see changes made elsewhere. Restored positions are approximate when page layout changes. Guest visits and offline copies stay out of your account history.

## Installation and storage

Install the app from the browser's install menu or use Add to Home Screen. The service worker requires localhost or HTTPS. The base Compose file publishes HTTP port 9332 on all host interfaces. Keep that port on a trusted network. Registration is open. This deployment does not provide email recovery or public-facing rate limiting.

Compose keeps accounts, sessions, bookmarks, edges, tab sets and reading history in SQLite in the `library` volume. Rebuilding or stopping the app leaves this volume intact. Back it up before deleting volumes. Passwords use libsodium's Argon2id password hashing. Session cookies are HTTP-only, expire after 30 days, and have separate form tokens for library changes.

Optional environment variables can go in a local `.env` file.

| Setting | Default | Purpose |
|---|---|---|
| ZIM_FILE | ./wikipedia_en_all_maxi_2026-12.zim | Path to the English archive |
| READER_DOMAIN | unset | Hostname required by `compose.https.yml` |
| READER_SUBNET | 10.93.32.0/28 | Dedicated Compose network on hosts with exhausted address pools |
| SECURE_COOKIE | 0 | Set to 1 for your own HTTPS proxy. The Caddy configuration sets it automatically. |

The editorial selections, edition label, media paths and cached links target the December 2026 English archive. Update them when changing editions.

## Implementation and tests

The C server uses facil.io's C STL, pinned and checksum-verified during build. A C++ adapter exposes libzim to the C application. libxml2 parses archived pages. The renderer keeps a subset of HTML and MathML, rewrites local URLs and discards archived scripts and styles. Complex Wikipedia templates, interactive widgets and some media may differ from the original.

Clang builds `src/client.c` into freestanding WebAssembly. The Docker build embeds the module in the browser bridge so it can restore the reading theme before first paint. It controls reader settings, the featured article carousel, search timing, map geometry, pan and zoom. `public/host.js` binds browser APIs to Wasm. `public/sw.js` handles service worker events and offline navigation.

Use Playwright through uv to review phone and desktop screenshots in `/tmp/reader-review`.

```sh
uv run --with playwright playwright install chromium firefox
uv run tests/theme.py
uv run tests/review.py
uv run tests/review.py Mathematics Philosophy
```

Run the account and offline flow against temporary storage. Wait for the health endpoint before launching the test.

```sh
docker run -d --rm --name reader-smoke --tmpfs /data:uid=10001,gid=10001 \
  -v "$PWD/wikipedia_en_all_maxi_2026-12.zim:/archive.zim:ro" \
  -p 127.0.0.1:19332:9332 "$(docker compose images -q reader)"
until curl -fsS http://localhost:19332/health; do sleep 1; done
uv run tests/browser.py
uv run tests/reading.py firefox chromium
docker stop reader-smoke
```

## Credits

Wikipedia text is by its contributors under [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/) unless otherwise stated. The reader reformats it and omits site navigation. Individual media have their own licenses. The featured works are Hokusai's *The Great Wave off Kanagawa*, Van Gogh's *The Starry Night* and Caspar David Friedrich's *Wanderer above the Sea of Fog*. The thumbnails come from this ZIM. The library engraving was generated for this project. Source Serif 4, Inter, Lucide and facil.io license notices are in `public/`. This is an independent reader.
