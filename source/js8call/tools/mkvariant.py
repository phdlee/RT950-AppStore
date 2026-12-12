"""mkvariant.py package.json package_kbd.json - the package description of the version with keyboard, made from the normal one"""
import json, sys
p = json.load(open(sys.argv[1], encoding="utf-8"))
p["name"] += "+KBD"
p["desc"] = "JS8CALL with keyboard: goes on receiving while you type"
p["description"] = "JS8CALL with its own keyboard: bigger, but it goes on receiving (and sending) while you type. " + p["description"]
p["data_kb"] = 8
p["components"][0]["bin"] = "build_kbd/main.bin"; p["entries"][0]["name"] = p["name"]
json.dump(p, open(sys.argv[2], "w", encoding="utf-8", newline="\n"), indent=2)
