"""
seed.py - publish packages from this PC as the store's owner, through the same checks as an upload issue (publish.py), e.g. the
apps of CECDockerApp at the start. Usage: python tools/seed.py <github login> <app.cpk>[,shot.png,shot.png...] ...
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import publish  # noqa: E402

login = sys.argv[1]
n = 0
for arg in sys.argv[2:]:
    parts = arg.split(",")
    data = open(parts[0], "rb").read()
    shots = [(open(p, "rb").read(), publish.image_ext(open(p, "rb").read())) for p in parts[1:]]
    publish.get_package = lambda text, d=data: d
    publish.get_shots = lambda text, s=shots: s
    issue = {"number": 0, "user": {"login": login}, "body": "### Package\nlocal\n### What's new\nFirst version on the store."}
    try:
        info, slug, ver, ns, upd = publish.publish(issue, login)
        print(f"{slug} {ver}: {ns} screenshot(s)"); n += 1
    except publish.Reject as e:
        print(f"skipped {os.path.basename(parts[0])}: {e}")
print(f"{n} published")
