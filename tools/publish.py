"""
publish.py - turn an "Upload an app" issue into a published app (run by .github/workflows/publish.yml).

The issue form has a .zip with the .cpk inside (GitHub does not take .cpk attachments as they are) and screenshots. This script
downloads them (GitHub addresses only), checks the package exactly as the Manager / radio would (cpk.py), files it under
apps/<slug>/<version>/ with its icon as a PNG, and records the uploader: later versions of an app can come only from the same
GitHub account (or the store's owner). The category, the description, the permissions ... all come from the package itself.

Environment: GITHUB_EVENT_PATH (the issue event), GITHUB_TOKEN, GITHUB_REPOSITORY, REPO_OWNER. Writes result.md (the comment) and
sets the step outputs ok=true|false, slug, version.
"""
import io
import json
import os
import re
import sys
import time
import urllib.request
import zipfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cpk  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ALLOWED = re.compile(r"^https://(github\.com/user-attachments/|user-images\.githubusercontent\.com/|private-user-images\.githubusercontent\.com/|"
                     r"objects\.githubusercontent\.com/|raw\.githubusercontent\.com/|github\.com/[^/]+/[^/]+/(releases/download|raw)/)")
URL = re.compile(r"https://[^\s)\]\"'<>]+")
MAX_SHOTS, MAX_SHOT_BYTES, MAX_ZIP = 6, 3 * 1024 * 1024, 2 * 1024 * 1024


class Reject(Exception):
    pass


def slugify(name):
    s = re.sub(r"[^a-z0-9]+", "-", name.lower()).strip("-")
    return s or "app"


def fetch(url, limit):
    if not ALLOWED.match(url): raise Reject(f"only files attached to the issue (GitHub) are taken, not {url}")
    req = urllib.request.Request(url, headers={"User-Agent": "rt950-appstore", "Accept": "*/*"})
    with urllib.request.urlopen(req, timeout=60) as r:
        b = r.read(limit + 1)
    if len(b) > limit: raise Reject(f"{url.rsplit('/', 1)[-1]} is larger than {limit // 1024} KB")
    return b


def sections(body):
    """### Heading -> text of an issue form"""
    out, cur = {}, None
    for line in (body or "").splitlines():
        m = re.match(r"^###\s+(.*)$", line)
        if m: cur = m.group(1).strip().lower(); out[cur] = ""; continue
        if cur is not None: out[cur] += line + "\n"
    return {k: v.strip() for k, v in out.items()}


def pick(sec, *words):
    for k, v in sec.items():
        if any(w in k for w in words): return v
    return ""


def image_ext(b):
    if b[:8] == b"\x89PNG\r\n\x1a\n": return "png"
    if b[:3] == b"\xff\xd8\xff": return "jpg"
    if b[:6] in (b"GIF87a", b"GIF89a"): return "gif"
    if b[:4] == b"RIFF" and b[8:12] == b"WEBP": return "webp"
    return None


def get_package(text):
    urls = [u.rstrip(".,") for u in URL.findall(text)]
    if not urls: raise Reject("no package: drop the .zip with your .cpk into the **Package** field")
    for u in urls:
        b = fetch(u, MAX_ZIP)
        if b[:4] == b"PK\x03\x04":
            z = zipfile.ZipFile(io.BytesIO(b))
            names = [n for n in z.namelist() if n.lower().endswith(".cpk") and not n.startswith("__MACOSX")]
            if len(names) != 1: raise Reject(f"the .zip must hold exactly one .cpk (it has {len(names)})")
            info = z.getinfo(names[0])
            if info.file_size > 0x20000: raise Reject("the .cpk is larger than 128 KB")
            return z.read(names[0])
        if b[:4] == b"CPK1": return b
    raise Reject("the attachment is neither a .zip with a .cpk nor a .cpk")


def get_shots(text):
    shots = []
    for u in [u.rstrip(".,") for u in URL.findall(text)][:MAX_SHOTS]:
        b = fetch(u, MAX_SHOT_BYTES)
        ext = image_ext(b)
        if not ext: raise Reject(f"a screenshot is not a PNG / JPEG / GIF / WebP picture ({u.rsplit('/', 1)[-1]})")
        shots.append((b, ext))
    return shots


def github(method, path, data=None):
    tok = os.environ.get("GITHUB_TOKEN")
    if not tok: return None
    req = urllib.request.Request("https://api.github.com" + path, method=method, data=None if data is None else json.dumps(data).encode(),
                                 headers={"Authorization": f"Bearer {tok}", "Accept": "application/vnd.github+json", "User-Agent": "rt950-appstore"})
    with urllib.request.urlopen(req, timeout=30) as r:
        return json.loads(r.read() or b"null")


def publish(issue, owner):
    sec = sections(issue.get("body", ""))
    login = issue["user"]["login"]
    data = get_package(pick(sec, "package", ".cpk"))
    try:
        info = cpk.parse(data)
    except cpk.CpkError as e:
        raise Reject(f"the package is not valid: {e}")
    if not info["name"]: raise Reject("the package has no name")
    if len(info["about"]) < 40: raise Reject('the package has no long description - add "description" to package.json (40..1000 bytes) and build again')
    if info["role"]: raise Reject("system packages (main screen / radio / recorder role) come with the Manager, not the store")
    shots = get_shots(pick(sec, "screenshot"))
    slug = slugify(info["name"])
    adir = os.path.join(ROOT, "apps", slug)
    meta_path = os.path.join(adir, "app.json")
    meta = json.load(open(meta_path, encoding="utf-8")) if os.path.exists(meta_path) else None
    if meta and login.lower() != meta["owner"].lower() and login.lower() != owner.lower():
        raise Reject(f"**{info['name']}** belongs to @{meta['owner']}: only that account can publish new versions of it. "
                     "Pick another package name if this is a different app.")
    ver = re.sub(r"[^0-9A-Za-z._-]", "_", info["version"] or "1.0")
    vdir = os.path.join(adir, ver)
    if meta and any(v["version"] == ver for v in meta["versions"]) and login.lower() != meta["owner"].lower() and login.lower() != owner.lower():
        raise Reject(f"version {ver} is already published")
    os.makedirs(vdir, exist_ok=True)
    for f in os.listdir(vdir): os.remove(os.path.join(vdir, f))          # the same version again (a fix by its owner): replaced
    open(os.path.join(vdir, slug + ".cpk"), "wb").write(data)
    open(os.path.join(vdir, "icon.png"), "wb").write(cpk.icon_png(data, info))
    shot_names = []
    for i, (b, ext) in enumerate(shots):
        n = f"shot{i + 1}.{ext}"; open(os.path.join(vdir, n), "wb").write(b); shot_names.append(n)
    if not shot_names and meta:                                           # no new screenshots: keep the last version's
        prev = next((v for v in meta["versions"] if v["version"] != ver), None)
        if prev:
            for n in prev.get("shots", []):
                src = os.path.join(adir, prev["version"], n)
                if os.path.exists(src): open(os.path.join(vdir, n), "wb").write(open(src, "rb").read()); shot_names.append(n)
    now = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())
    import hashlib
    v = {"version": ver, "published": now, "issue": issue["number"], "by": login, "size": info["size"], "crc": info["crc"],
         "sha256": hashlib.sha256(data).hexdigest(), "shots": shot_names, "notes": pick(sec, "new", "notes")[:1500],
         "date": info["date"]}
    if not meta: meta = {"slug": slug, "owner": login, "created": now, "versions": []}
    meta["versions"] = [x for x in meta["versions"] if x["version"] != ver]
    meta["versions"].insert(0, v)
    meta["updated"] = now
    src = pick(sec, "source", "code")
    if src and re.match(r"^https?://\S+$", src.strip()): meta["source"] = src.strip()
    json.dump(meta, open(meta_path, "w", encoding="utf-8"), indent=1, ensure_ascii=False)
    return info, slug, ver, len(shot_names), bool(len(meta["versions"]) > 1)


def main():
    ev = json.load(open(os.environ["GITHUB_EVENT_PATH"], encoding="utf-8"))
    issue = ev["issue"]
    owner = os.environ.get("REPO_OWNER", "")
    repo = os.environ.get("GITHUB_REPOSITORY", "")
    site = f"https://{repo.split('/')[0].lower()}.github.io/{repo.split('/')[1]}/" if "/" in repo else ""
    out = open(os.environ.get("GITHUB_OUTPUT", os.devnull), "a")
    try:
        info, slug, ver, nshots, update = publish(issue, owner)
        msg = (f"### ✅ {info['name']} {ver} is published\n\n"
               f"| | |\n|---|---|\n| Categories | {', '.join(info['categories']) or '-'} |\n| Kind | {info['kind']} |\n"
               f"| Uses | {', '.join(info['perms']) or '-'} |\n| Size | {info['size'] // 1024} KB, data {info['data_kb']} KB |\n"
               f"| Screenshots | {nshots} |\n\n"
               f"It shows on the store in a minute or two: {site}#/app/{slug}\n\n"
               f"{'An update of your app' if update else 'Your new app'} - thank you! To publish a new version later, open another "
               "**Upload an app** issue with the new .cpk (same package name).")
        out.write(f"ok=true\nslug={slug}\nversion={ver}\n")
        print(msg)
    except Reject as e:
        msg = (f"### ❌ Not published\n\n{e}\n\nFix it and **edit this issue** (or open a new one): it is checked again automatically.")
        out.write("ok=false\n")
        print(msg)
    except Exception as e:                                                # a network error, a GitHub change ...
        msg = f"### ⚠️ Could not process this upload\n\n`{type(e).__name__}: {e}`\n\nThe store's owner has been notified (this issue stays open)."
        out.write("ok=false\n")
        print(msg)
    open(os.path.join(ROOT, "result.md"), "w", encoding="utf-8").write(msg)


if __name__ == "__main__":
    main()
