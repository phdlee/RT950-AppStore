"""logwatch.py - keeps reading the Dock log over CAT (the ring is small: read it while things happen) and appends it to a file.
   python logwatch.py COM55 out.txt 90       (seconds)"""
import os
import sys, time
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "sdk", "tools"))   # SDK tools (apps/dvscan/tools)
import cpkinstall

port, out, secs = sys.argv[1], sys.argv[2], float(sys.argv[3])
r = cpkinstall.Radio(port=port)
t_end = time.time() + secs
with open(out, "a", encoding="utf-8") as f:
    while time.time() < t_end:
        try:
            s = r.log()
            if s: f.write(s); f.flush(); print(s, end="", flush=True)
        except Exception as e:
            print("(read: %s)" % e, flush=True)
        time.sleep(0.2)
