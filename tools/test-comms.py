"""S10 loopback test: two real encrypted UDP fakepeers chat and share waypoints (--scenario chat). No game required."""
import csv
from pathlib import Path
import re
import socket
import subprocess
import sys
import tempfile
import time


def run_pair(build, name, extra, seconds=9):
    exe = build / "Release" / "fakepeer.exe"
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind(("127.0.0.1", 0))
        port = str(sock.getsockname()[1])
    with tempfile.TemporaryDirectory(dir=build) as tmp:
        # Into files, not pipes: a full pipe would stall the peer that is read last.
        def spawn(role, args, secs, out):
            cmd = [str(exe), "--port", port, "--verbose", "--netlog", role + ".csv", "--seconds", str(secs),
                   "--scenario", "chat", *args, *extra]
            return subprocess.Popen(cmd, cwd=tmp, stdout=out, stderr=subprocess.STDOUT,
                                    creationflags=subprocess.CREATE_NO_WINDOW)

        h_path, g_path = Path(tmp) / "host.log", Path(tmp) / "guest.log"
        with h_path.open("wb") as h_out, g_path.open("wb") as g_out:
            with spawn("host", ["--listen", "--stand", "0", "0", "10", "--seed", "5"], seconds, h_out) as host:
                time.sleep(0.25)
                with spawn("guest", ["--host", "127.0.0.1", "--stand", "20", "0", "10", "--seed", "9"],
                           seconds - 1, g_out) as guest:
                    host.wait(timeout=seconds + 10)
                    guest.wait(timeout=seconds + 10)
        h_log = h_path.read_bytes().decode(errors="replace")
        g_log = g_path.read_bytes().decode(errors="replace")
        if host.returncode or guest.returncode or "connected with" not in h_log or "connected with" not in g_log:
            raise RuntimeError((name, "connect failed", h_log, g_log))
        rows = {}
        for role in ("host", "guest"):
            with (Path(tmp) / (role + ".csv")).open(newline="") as f:
                rows[role] = list(csv.DictReader(f))
        return h_log, g_log, rows["host"], rows["guest"]


def stats(log):
    pat = re.compile(r"comms sent=(\d+) recv=(\d+) limOut=(\d+) limIn=(\d+) wp_tx=(\d+) wp_rx=(\d+) "
                     r"stale=(\d+) bad=(\d+) ping_tx=(\d+) ping_rx=(\d+)")
    keys = ("sent", "recv", "limOut", "limIn", "wp_tx", "wp_rx", "stale", "bad", "ping_tx", "ping_rx")
    found = [dict(zip(keys, map(int, m.groups()))) for m in pat.finditer(log)]
    if not found:
        raise RuntimeError(("no comms stat lines", log))
    return found[-1]


def check(name, build, extra, seconds=9):
    # The last scripted step is 5.5 s after connecting; a lossy line connects and delivers later.
    h_log, g_log, h_rows, g_rows = run_pair(build, name, extra, seconds)
    for who, log in (("host", h_log), ("guest", g_log)):
        for need in ("chat <- Hi from fakepeer",
                     "chat <- Umlaute äöüß — ok? \U0001F697",
                     "waypoint <- set", "waypoint <- clear", "chat <- re: ",
                     "ping <- kind=0 net=0", "ping <- kind=2 net=0", "ping <- kind=1 net=77"):
            if need not in log:
                raise RuntimeError((name, who, "missing", need, log))
        burst = re.search(r"chat burst: (\d+) sent, (\d+) refused", log)
        if not burst or int(burst.group(2)) < 6:
            raise RuntimeError((name, who, "the send limit did not refuse the burst", log))
    h, g = stats(h_log), stats(g_log)
    for who, a, b in (("host", h, g), ("guest", g, h)):
        if a["bad"] or a["limIn"]:
            raise RuntimeError((name, who, "malformed or flooded events", a))
        if a["recv"] != b["sent"] or a["wp_rx"] != b["wp_tx"]:
            raise RuntimeError((name, who, "not everything arrived exactly once", a, b))
        if a["wp_tx"] != 3:
            raise RuntimeError((name, who, "expected set, clear, set", a))
        if a["ping_tx"] != 3 or a["ping_rx"] != b["ping_tx"]:
            raise RuntimeError((name, who, "expected 3 pings (Location, Danger, Entity) both ways", a, b))
    totals = {}
    for who, rows in (("host", h_rows), ("guest", g_rows)):
        if any(None in r for r in rows):
            raise RuntimeError((name, who, "CSV column mismatch", rows[:2]))
        totals[who] = (sum(int(r["ev_comms_in"]) for r in rows), sum(int(r["ev_comms_out"]) for r in rows))
        if min(totals[who]) < 6:
            raise RuntimeError((name, who, "CSV ev_comms_in/out too low", totals[who]))
    print(f"PASS {name:<22} host(chat {h['sent']}/{h['recv']}, wp {h['wp_tx']}/{h['wp_rx']}, ping {h['ping_tx']}/{h['ping_rx']}, csv {totals['host']}) "
          f"guest(chat {g['sent']}/{g['recv']}, wp {g['wp_tx']}/{g['wp_rx']}, ping {g['ping_tx']}/{g['ping_rx']})")


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    root = Path(__file__).resolve().parents[1]
    build = root / (sys.argv[1] if len(sys.argv) > 1 else "build/s10")
    check("chat_clean_line", build, [])
    check("chat_30pct_loss", build, ["--loss", "30", "--lag", "30", "--jitter", "15", "--dup", "3"], seconds=14)
    print("ALL S10 COMMS UDP TESTS PASSED")
