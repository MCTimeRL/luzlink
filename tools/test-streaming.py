"""S3.10 loopback tests using two real encrypted UDP fakepeer endpoints (ephemeral port 0). No game required."""
import csv
from pathlib import Path
import re
import socket
import subprocess
import sys
import tempfile
import time


def run_pair(build, name, host_args, guest_args, duration_host=7, duration_guest=6):
    exe = build / "Release" / "fakepeer.exe"
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind(("127.0.0.1", 0))
        port = str(sock.getsockname()[1])
    with tempfile.TemporaryDirectory(dir=build) as tmp:
        def spawn(role, extra, secs):
            cmd = [
                str(exe), "--port", port, "--verbose",
                "--netlog", role + ".csv",
                "--seconds", str(secs),
                *extra,
            ]
            return subprocess.Popen(cmd, cwd=tmp, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                    creationflags=subprocess.CREATE_NO_WINDOW)

        with spawn("host", ["--listen", *host_args], duration_host) as host:
            time.sleep(0.25)
            with spawn("guest", ["--host", "127.0.0.1", *guest_args], duration_guest) as guest:
                h_log = host.communicate(timeout=duration_host + 10)[0].decode(errors="replace")
                g_log = guest.communicate(timeout=duration_guest + 10)[0].decode(errors="replace")
                if host.returncode or guest.returncode or "connected with" not in h_log or "connected with" not in g_log:
                    raise RuntimeError((name, "connect failed", h_log, g_log))

        with (Path(tmp) / "guest.csv").open(newline="") as f:
            g_rows = list(csv.DictReader(f))
        with (Path(tmp) / "host.csv").open(newline="") as f:
            h_rows = list(csv.DictReader(f))
        return h_log, g_log, h_rows, g_rows


def parse_stream_lines(log):
    pat = re.compile(
        r"streaming zone=(\d+) dist=(-?\d+) farIn=(\d+) strIn=(\d+) strTo=(\d+) "
        r"coll=(\d+) far_tx=(\d+) far_rx=(\d+) saved=(\d+) peerInt=(\d+)"
    )
    out = []
    for m in pat.finditer(log):
        out.append({
            "zone": int(m.group(1)),
            "dist": int(m.group(2)),
            "farIn": int(m.group(3)),
            "strIn": int(m.group(4)),
            "strTo": int(m.group(5)),
            "coll": int(m.group(6)),
            "far_tx": int(m.group(7)),
            "far_rx": int(m.group(8)),
            "saved": int(m.group(9)),
            "peerInt": int(m.group(10)),
        })
    return out


def test_far_6km_throttle(build):
    """Host (0,0,10) and Guest (6000,0,10) under 10% packet loss enter Far, exchange FarPresence and throttle Ped."""
    h_log, g_log, h_rows, g_rows = run_pair(
        build, "far_6km_throttle",
        ["--stand", "0", "0", "10", "--scenario", "far", "--loss", "10", "--lag", "30", "--jitter", "15", "--seed", "7"],
        ["--stand", "6000", "0", "10", "--scenario", "far", "--loss", "10", "--lag", "30", "--seed", "11"],
        duration_host=8, duration_guest=7,
    )
    h_st = parse_stream_lines(h_log)
    g_st = parse_stream_lines(g_log)
    if not h_st or not g_st:
        raise RuntimeError(("missing streaming verbose lines", h_log, g_log))
    h_last, g_last = h_st[-1], g_st[-1]
    if h_last["zone"] != 2 or g_last["zone"] != 2:
        raise RuntimeError(("expected both endpoints in Far (zone=2)", h_last, g_last, h_log, g_log))
    if h_last["farIn"] < 1 or g_last["farIn"] < 1:
        raise RuntimeError(("farIn counter did not increment", h_last, g_last))
    if h_last["saved"] < 20 or g_last["saved"] < 20:
        raise RuntimeError(("near Ped stream not throttled in Far mode", h_last, g_last))
    if h_last["peerInt"] != 42:
        raise RuntimeError(("host did not receive guest interiorId=42 via FarPresence", h_last, h_log))
    h_far_in = sum(int(r["far_in"]) for r in h_rows)
    h_far_out = sum(int(r["far_out"]) for r in h_rows)
    g_far_in = sum(int(r["far_in"]) for r in g_rows)
    g_far_out = sum(int(r["far_out"]) for r in g_rows)
    if min(h_far_in, h_far_out, g_far_in, g_far_out) < 2:
        raise RuntimeError(("CSV far_in/far_out too low", h_far_in, h_far_out, g_far_in, g_far_out))
    if any(None in r for r in h_rows) or any(None in r for r in g_rows):
        raise RuntimeError(("CSV column mismatch (None key)", h_rows[:2], g_rows[:2]))
    print(f"PASS far_6km_throttle     host(far_in={h_far_in}, saved={h_last['saved']}, int={h_last['peerInt']}) "
          f"guest(far_in={g_far_in}, saved={g_last['saved']})")


def test_far_cycle_hysteresis(build):
    """Guest cycles 20 m -> 500 m (Far) -> 20 m (StreamingIn -> Near); both endpoints enter Far and cleanly stream back in."""
    h_log, g_log, h_rows, g_rows = run_pair(
        build, "far_cycle_hysteresis",
        ["--stand", "0", "0", "10", "--scenario", "far", "--loss", "5", "--lag", "20", "--seed", "19"],
        ["--stand", "0", "0", "10", "--scenario", "far_cycle", "--loss", "5", "--lag", "20", "--seed", "23"],
        duration_host=8, duration_guest=7,
    )
    h_st = parse_stream_lines(h_log)
    g_st = parse_stream_lines(g_log)
    if not h_st or not g_st:
        raise RuntimeError(("missing streaming verbose lines in far_cycle", h_log, g_log))
    h_last, g_last = h_st[-1], g_st[-1]
    if h_last["farIn"] < 1 or g_last["farIn"] < 1:
        raise RuntimeError(("cycle never entered Far", h_last, g_last, h_log, g_log))
    if h_last["strIn"] < 1 or g_last["strIn"] < 1:
        raise RuntimeError(("cycle never completed StreamingIn -> Near", h_last, g_last, h_log, g_log))
    if h_last["coll"] < 1 or g_last["coll"] < 1:
        raise RuntimeError(("collision requests not issued during StreamingIn", h_last, g_last))
    if h_last["zone"] != 0 or g_last["zone"] != 0:
        raise RuntimeError(("endpoints did not return to Near (zone=0)", h_last, g_last, h_log, g_log))
    if "streaming: zone -> Far" not in h_log or "streaming: zone -> Streaming in" not in h_log or "streaming: zone -> Near" not in h_log:
        raise RuntimeError(("host transition sequence incomplete", h_log))
    if "streaming: zone -> Far" not in g_log or "streaming: zone -> Streaming in" not in g_log or "streaming: zone -> Near" not in g_log:
        raise RuntimeError(("guest transition sequence incomplete", g_log))
    if any(None in r for r in h_rows) or any(None in r for r in g_rows):
        raise RuntimeError(("CSV column mismatch in far_cycle", h_rows[:2], g_rows[:2]))
    print(f"PASS far_cycle_hysteresis host(farIn={h_last['farIn']}, strIn={h_last['strIn']}, coll={h_last['coll']}) "
          f"guest(farIn={g_last['farIn']}, strIn={g_last['strIn']}, coll={g_last['coll']})")


if __name__ == "__main__":
    root = Path(__file__).resolve().parents[1]
    build = root / (sys.argv[1] if len(sys.argv) > 1 else "build/s310")
    test_far_6km_throttle(build)
    test_far_cycle_hysteresis(build)
    print("ALL S3.10 STREAMING UDP TESTS PASSED")
