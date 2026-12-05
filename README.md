# RT-950 App Store

Community apps for the **RT-950 Pro** radio with the **CEC Dock firmware**: browse them on the store page, install them with the
**CEC RT-950 Manager** (Apps → catalogue **App Store**), share your own.

## Upload an app

1. Build your package with the CEC Dock SDK (`make` → `build/yourapp.cpk`). `package.json` decides how it is listed:
   `"categories"`, `"desc"` (one line), `"description"` (40-1000 bytes), `"version"`.
2. Put the `.cpk` into a `.zip` (GitHub issues do not take `.cpk` attachments).
3. Open **[Upload an app](../../issues/new?template=upload-app.yml)**, drop the zip and up to 6 screenshots, submit.

A GitHub Action checks the package (format, CRC, size, the radio's slot limits), files it under `apps/<name>/<version>/`, makes the
icon PNG from the package, rebuilds `catalog.json` and the page, and answers in the issue. An app belongs to the account that
uploaded it first; only that account (or the store owner) can publish new versions of it.

## How it works

| Path | What |
|---|---|
| `index.html`, `assets/` | the store page (static, reads `catalog.json`) |
| `catalog.json`, `feed.xml` | built by `tools/build_catalog.py` from `apps/` (the Manager reads `catalog.json` too) |
| `apps/<slug>/app.json` | owner, versions, screenshots, notes |
| `apps/<slug>/<version>/` | the `.cpk`, `icon.png`, screenshots |
| `tools/cpk.py` | reads a package (no code is run), draws its icon |
| `tools/publish.py` | an upload issue → a published version |
| `tools/seed.py` | publish packages from a PC as the owner |
| `.github/workflows/` | `publish.yml` (issues), `site.yml` (GitHub Pages) |

Taking an app down: set `"hidden": true` in its `app.json` (or delete its folder) and push.

Python standard library only; nothing to install.
