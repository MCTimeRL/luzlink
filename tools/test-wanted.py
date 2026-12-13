"""S3.4 loopback tests using two real encrypted UDP fakepeer endpoints (ephemeral port 0). No game required."""
import csv
from pathlib import Path
import re
import socket
import subprocess
import sys
import tempfile
import time


def run_pair(build, name, host_args, guest_args, duration_host=6, duration_guest=5):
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


def test_together_cycle(build):
    """Host and Guest stand 10 m apart: Host raises 3 stars -> Guest couples & suppresses dispatch -> Host clears -> both clear."""
    h_log, g_log, h_rows, g_rows = run_pair(
        build, "together_cycle",
        ["--stand", "0", "0", "10", "--scenario", "wanted", "--wanted-mode", "proximity", "--wanted-radius", "120",
         "--loss", "8", "--lag", "25", "--jitter", "15", "--seed", "42"],
        ["--stand", "10", "0", "10", "--scenario", "wanted", "--wanted-mode", "proximity", "--wanted-radius", "120"],
        duration_host=7, duration_guest=6,
    )
    if "wanted stars=3 local=3 coupled=1 dispatch=0" not in g_log:
        raise RuntimeError(("guest did not couple at 3 stars with dispatch suppressed", h_log, g_log))
    if "wanted stars=0 local=0 coupled=0 dispatch=1" not in g_log.split("coupled=1", 1)[1]:
        raise RuntimeError(("guest did not clear together with host", h_log, g_log))
    ev_in = sum(int(r["ev_wanted_in"]) for r in g_rows)
    ev_out = sum(int(r["ev_wanted_out"]) for r in h_rows)
    if ev_in < 2 or ev_out < 2 or any(None in r for r in g_rows):
        raise RuntimeError(("missing ev_wanted CSV counts", ev_in, ev_out, g_rows))
    print(f"PASS together_cycle   ev_out={ev_out} ev_in={ev_in}")


def test_guest_crime_nearby(build):
    """Guest commits a 4-star crime 15 m from Host: Host adopts 4 stars and both couple."""
    h_log, g_log, h_rows, g_rows = run_pair(
        build, "guest_crime_nearby",
        ["--stand", "0", "0", "10", "--scenario", "wanted", "--wanted-mode", "proximity", "--wanted-stars", "0"],
        ["--stand", "15", "0", "10", "--scenario", "wanted", "--wanted-mode", "proximity", "--wanted-crime", "4"],
        duration_host=6, duration_guest=5,
    )
    if "wanted stars=4 local=4 coupled=1" not in h_log:
        raise RuntimeError(("host did not adopt guest crime nearby", h_log, g_log))
    if "wanted stars=4 local=4 coupled=1 dispatch=0" not in g_log:
        raise RuntimeError(("guest did not receive authoritative coupled state", h_log, g_log))
    ev_in_h = sum(int(r["ev_wanted_in"]) for r in h_rows)
    if ev_in_h < 1:
        raise RuntimeError(("host CSV missing ev_wanted_in", h_rows))
    print(f"PASS guest_crime_nearby  host_ev_in={ev_in_h}")


def test_far_apart_independent(build):
    """Host (3 stars) and Guest (2 stars) stand 500 m apart in realistic Proximity mode: NEVER couple!"""
    h_log, g_log, h_rows, g_rows = run_pair(
        build, "far_apart_independent",
        ["--stand", "0", "0", "10", "--scenario", "wanted", "--wanted-mode", "proximity", "--wanted-radius", "120",
         "--wanted-stars", "3"],
        ["--stand", "500", "0", "10", "--scenario", "wanted", "--wanted-mode", "proximity", "--wanted-radius", "120",
         "--wanted-crime", "2"],
        duration_host=6, duration_guest=5,
    )
    if "coupled=1" in h_log or "coupled=1" in g_log:
        raise RuntimeError(("far-apart players falsely coupled!", h_log, g_log))
    if "dispatch=0" in g_log:
        raise RuntimeError(("far-apart guest falsely suppressed local dispatch!", g_log))
    if "wanted stars=3 local=3 coupled=0" not in h_log or "wanted stars=2 local=2 coupled=0 dispatch=1" not in g_log:
        raise RuntimeError(("independent local stars not preserved far apart", h_log, g_log))
    ev_in_g = sum(int(r["ev_wanted_in"]) for r in g_rows)
    ev_in_h = sum(int(r["ev_wanted_in"]) for r in h_rows)
    if ev_in_g != 0 or ev_in_h != 0:
        raise RuntimeError(("unexpected wanted traffic while far apart", ev_in_h, ev_in_g))
    print("PASS far_apart_independent  (500 m apart: 0 wanted traffic, independent stars & local dispatch)")


def test_always_mode_far(build):
    """With --wanted-mode always, Host's 3 stars DO couple Guest even at 500 m."""
    h_log, g_log, _, _ = run_pair(
        build, "always_mode_far",
        ["--stand", "0", "0", "10", "--scenario", "wanted", "--wanted-mode", "always", "--wanted-stars", "3"],
        ["--stand", "500", "0", "10", "--scenario", "wanted", "--wanted-mode", "always"],
        duration_host=6, duration_guest=5,
    )
    if "wanted stars=3 local=3 coupled=1 dispatch=0" not in g_log:
        raise RuntimeError(("always mode did not couple far-apart guest", h_log, g_log))
    print("PASS always_mode_far  (500 m apart: always mode coupled at 3 stars)")


if __name__ == "__main__":
    root = Path(__file__).resolve().parents[1]
    build = root / (sys.argv[1] if len(sys.argv) > 1 else "build/s34")
    test_together_cycle(build)
    test_guest_crime_nearby(build)
    test_far_apart_independent(build)
    test_always_mode_far(build)
    print("ALL S3.4 WANTED UDP TESTS PASSED")
