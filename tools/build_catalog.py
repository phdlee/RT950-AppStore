"""
build_catalog.py - apps/*/app.json + the packages -> catalog.json (the web page and the Manager read it) and feed.xml (Atom: new
apps and updates, for feed readers). Everything shown comes from the package itself (cpk.py), so it cannot disagree with it.

catalog.json: {"store": 1, "built": ..., "apps": [ {slug, name, version, author, desc, about, categories, kind, perms, size,
data_kb, date, owner, created, updated, cpk, sha256, icon, shots, notes, versions: [...], entries, source, head} ]}
"head" is the package header and its tables (base64): the Manager shows the app from it before it downloads the package.
"""
import base64
import json
import os
import sys
import time
from xml.sax.saxutils import escape

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cpk  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def main(site_url=""):
    apps = []
    adir = os.path.join(ROOT, "apps")
    for slug in sorted(os.listdir(adir)) if os.path.isdir(adir) else []:
        mp = os.path.join(adir, slug, "app.json")
        if not os.path.exists(mp): continue
        meta = json.load(open(mp, encoding="utf-8"))
        if meta.get("hidden"): continue                               # taken down by the store's owner
        vs = meta["versions"]
        if not vs: continue
        cur = vs[0]
        base = f"apps/{slug}/{cur['version']}/"
        data = open(os.path.join(ROOT, base, slug + ".cpk"), "rb").read()
        info = cpk.parse(data)
        apps.append({
            "slug": slug, "name": info["name"], "version": info["version"], "author": info["author"], "desc": info["desc"],
            "about": info["about"], "categories": info["categories"], "kind": info["kind"], "perms": info["perms"],
            "size": info["size"], "data_kb": info["data_kb"], "date": info["date"], "api": info["api"],
            "owner": meta["owner"], "created": meta["created"], "updated": meta.get("updated", cur["published"]),
            "cpk": base + slug + ".cpk", "sha256": cur["sha256"], "icon": base + "icon.png",
            "shots": [base + s for s in cur.get("shots", [])], "notes": cur.get("notes", ""),
            "entries": [e["name"] for e in info["entries"] if e["menu"]] or [e["name"] for e in info["entries"]],
            "source": meta.get("source", ""), "issue": cur.get("issue"),
            "versions": [{"version": v["version"], "published": v["published"], "notes": v.get("notes", ""),
                          "cpk": f"apps/{slug}/{v['version']}/{slug}.cpk", "sha256": v["sha256"]} for v in vs],
            "head": base64.b64encode(data[:info["tables_end"]]).decode(),
        })
    apps.sort(key=lambda a: a["updated"], reverse=True)
    now = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())
    cat = {"store": 1, "built": now, "categories": cpk.CATEGORIES, "apps": apps}
    json.dump(cat, open(os.path.join(ROOT, "catalog.json"), "w", encoding="utf-8"), ensure_ascii=False, separators=(",", ":"))
    # Atom feed: the 30 latest uploads
    items = []
    for a in apps:
        for v in a["versions"]:
            items.append((v["published"], a, v))
    items.sort(key=lambda x: x[0], reverse=True)
    x = ['<?xml version="1.0" encoding="utf-8"?>', '<feed xmlns="http://www.w3.org/2005/Atom">',
         "<title>RT-950 App Store</title>", f'<link href="{escape(site_url)}"/>', f"<updated>{now}</updated>",
         f"<id>{escape(site_url or 'rt950-appstore')}</id>"]
    for when, a, v in items[:30]:
        link = f"{site_url}#/app/{a['slug']}"
        x += ["<entry>", f"<title>{escape(a['name'])} {escape(v['version'])}</title>", f'<link href="{escape(link)}"/>',
              f"<id>{escape(link)}/{escape(v['version'])}</id>", f"<updated>{when}</updated>",
              f"<author><name>{escape(a['owner'])}</name></author>",
              f"<summary>{escape(a['desc'] + (' - ' + v['notes'] if v.get('notes') else ''))}</summary>", "</entry>"]
    x.append("</feed>")
    open(os.path.join(ROOT, "feed.xml"), "w", encoding="utf-8").write("\n".join(x))
    print(f"catalog.json: {len(apps)} apps")


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "")
