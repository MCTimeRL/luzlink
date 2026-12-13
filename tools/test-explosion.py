"""S3.7 loopback tests using two real encrypted UDP fakepeer endpoints (ephemeral port 0). No game required."""
import csv
from pathlib import Path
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


def test_explosion_fire_and_echo(build):
    """Host sends blast + TTL fire + entity fire under 12% loss; Guest suppresses echo, expires fire, sends own blast."""
    h_log, g_log, h_rows, g_rows = run_pair(
        build, "explosion_cycle",
        ["--stand", "0", "0", "10", "--scenario", "explosion",
         "--loss", "12", "--lag", "25", "--jitter", "10", "--seed", "37"],
        ["--stand", "15", "0", "10", "--scenario", "explosion"],
        duration_host=6, duration_guest=5,
    )
    # Guest received host explosion with safe default damageScale=0.00 and suppressed the echoed local blast.
    if "explosion event sub=1" not in g_log or "dmg=0.00" not in g_log:
        raise RuntimeError(("guest did not apply host blast safely with dmg=0.00", h_log, g_log))
    if "echo=1" not in g_log:
        raise RuntimeError(("guest did not suppress echoed local blast", h_log, g_log))
    if "act=0/1" not in g_log or "act=0/0" not in g_log.split("act=0/1", 1)[1]:
        raise RuntimeError(("guest remote fire did not extinguish cleanly", h_log, g_log))
    if "explosion event sub=3" not in g_log and "explosion remote fire expired" not in g_log:
        raise RuntimeError(("neither host TTL FireStop nor guest backup TTL fired", h_log, g_log))
    if "ent=0/1" not in g_log:
        raise RuntimeError(("guest did not receive entity fire sync", h_log, g_log))
    # Host received guest's distinct explosion with wanted=1 (S3.4 crime hook).
    if "explosion event sub=1" not in h_log or "wanted=1" not in h_log:
        raise RuntimeError(("host did not receive guest blast with wanted=1 hook", h_log, g_log))

    ev_in_g = sum(int(r["ev_expl_in"]) for r in g_rows)
    ev_out_h = sum(int(r["ev_expl_out"]) for r in h_rows)
    ev_in_h = sum(int(r["ev_expl_in"]) for r in h_rows)
    if ev_in_g < 3 or ev_out_h < 3 or ev_in_h < 1 or any(None in r for r in g_rows):
        raise RuntimeError(("missing ev_expl CSV counts", ev_out_h, ev_in_g, ev_in_h, g_rows))
    print(f"PASS explosion_fire_and_echo  host_out={ev_out_h} guest_in={ev_in_g} host_in={ev_in_h}")


if __name__ == "__main__":
    root = Path(__file__).resolve().parents[1]
    build = root / (sys.argv[1] if len(sys.argv) > 1 else "build/s3789")
    test_explosion_fire_and_echo(build)
