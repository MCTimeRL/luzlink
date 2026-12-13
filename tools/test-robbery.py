"""S6.1-S6.5 loopback tests using two real encrypted UDP fakepeer endpoints (ephemeral port 0). No game required."""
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


def parse_last_robbery(log):
    pat = re.compile(
        r"robbery phase=(\d+) prog=(\d+) rob=(\d+)/(\d+) loot=(\d+)/(\d+) cash=(-?\d+)/(-?\d+) host=(\d+)/(\d+) hide=(\d+)\((\d)/(\d)/(\d)\)"
    )
    matches = pat.findall(log)
    if not matches:
        return None
    m = matches[-1]
    return {
        "phase": int(m[0]),
        "prog": int(m[1]),
        "started": int(m[2]),
        "completed": int(m[3]),
        "won": int(m[4]),
        "denied": int(m[5]),
        "earned": int(m[6]),
        "shared": int(m[7]),
        "hostages": int(m[8]),
        "active_hostages": int(m[9]),
        "hide_escapes": int(m[10]),
        "local_hidden": int(m[11]),
        "peer_hidden": int(m[12]),
        "both_hidden": int(m[13]),
    }


def test_robbery_full_cycle(build):
    """Full S6.1-S6.5 cycle under 10% packet loss + 25 ms lag:
    - S6.1/S6.2: both threaten clerk -> 2-star alarm + register emptied
    - S6.3: guest intimidates hostage -> host computes HandsUp & syncs reaction
    - S6.4: guest claims $800 -> atomic 50/50 split ($400/$400) + duplicate claim denied
    - S6.5: host hides in interior + guest disguises in vehicle -> coupled hideout clear!
    """
    h_log, g_log, h_rows, g_rows = run_pair(
        build, "robbery_full_cycle",
        ["--scenario", "robbery", "--loss", "10", "--lag", "25", "--jitter", "15", "--seed", "6105"],
        ["--scenario", "robbery"],
        duration_host=8, duration_guest=7,
    )
    hs = parse_last_robbery(h_log)
    gs = parse_last_robbery(g_log)
    if not hs or not gs:
        raise RuntimeError(("missing robbery summary lines", h_log, g_log))

    if hs["started"] < 1 or hs["completed"] < 1:
        raise RuntimeError(("host robbery did not complete", hs, h_log, g_log))
    if hs["earned"] != 400 or gs["earned"] != 400:
        raise RuntimeError(("50/50 split failed (expected $400 each)", hs, gs, h_log, g_log))
    if hs["denied"] < 1 or gs["denied"] < 1:
        raise RuntimeError(("anti-double-loot duplicate claim was not denied", hs, gs, h_log, g_log))
    if hs["hostages"] < 1 or gs["hostages"] < 1:
        raise RuntimeError(("S6.3 hostage intimidation reaction did not sync", hs, gs, h_log, g_log))
    if hs["hide_escapes"] < 1 or gs["hide_escapes"] < 1:
        raise RuntimeError(("S6.5 coordinated hideout escape did not trigger", hs, gs, h_log, g_log))

    # Verify S1.9 CSV columns ev_rob_in / ev_rob_out and row integrity.
    if not h_rows or not g_rows or any(None in r for r in h_rows) or any(None in r for r in g_rows):
        raise RuntimeError(("malformed CSV rows", h_rows, g_rows))
    h_out = sum(int(r["ev_rob_out"]) for r in h_rows)
    h_in = sum(int(r["ev_rob_in"]) for r in h_rows)
    g_out = sum(int(r["ev_rob_out"]) for r in g_rows)
    g_in = sum(int(r["ev_rob_in"]) for r in g_rows)
    if h_out < 3 or h_in < 2 or g_out < 2 or g_in < 3:
        raise RuntimeError(("missing ev_rob CSV counts", h_out, h_in, g_out, g_in))

    print(
        f"PASS robbery_full_cycle  host=${hs['earned']} guest=${gs['earned']} "
        f"denied={hs['denied']}/{gs['denied']} hostages={hs['hostages']}/{gs['hostages']} "
        f"hideEsc={hs['hide_escapes']}/{gs['hide_escapes']} csv_rob(H={h_out}/{h_in},G={g_out}/{g_in})"
    )


if __name__ == "__main__":
    root = Path(__file__).resolve().parents[1]
    build = root / (sys.argv[1] if len(sys.argv) > 1 else "build/s6")
    test_robbery_full_cycle(build)
    print("ALL S6 ROBBERY UDP TESTS PASSED")
