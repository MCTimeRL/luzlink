"""S3.5 & S3.6 loopback tests using two real encrypted UDP fakepeer endpoints (ephemeral port 0). No game required."""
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


def test_doors_snapshot_and_mission_authority(build):
    """S3.5: Host sends 2 doors (1 normal + 1 mission) + DoorSnapshot over lossy UDP; Guest modifies normal door and tries forged mission override (Host denies!)."""
    h_log, g_log, h_rows, g_rows = run_pair(
        build, "doors",
        ["--stand", "0", "0", "10", "--scenario", "doors", "--loss", "10", "--lag", "20", "--jitter", "10", "--seed", "35"],
        ["--stand", "5", "0", "10", "--scenario", "doors"],
        duration_host=6, duration_guest=5,
    )
    if not re.search(r"worldprops doors=2 mis=1 .*snap=0/1", g_log):
        raise RuntimeError(("guest did not receive 2 doors (1 mission) + snapshot", h_log, g_log))
    if not re.search(r"worldprops doors=2 mis=1 .*deny=[1-9]", h_log):
        raise RuntimeError(("host did not deny forged mission door override from guest", h_log, g_log))
    ev_out_h = sum(int(r["ev_worldprop_out"]) for r in h_rows)
    ev_in_g = sum(int(r["ev_worldprop_in"]) for r in g_rows)
    if ev_out_h < 3 or ev_in_g < 3 or any(None in r for r in g_rows):
        raise RuntimeError(("missing ev_worldprop CSV counts for doors", ev_out_h, ev_in_g))
    print(f"PASS doors_snapshot_and_mission_authority  host_out={ev_out_h} guest_in={ev_in_g}")


def test_pickups_owner_first_and_prop_broken(build):
    """S3.6: Host spawns Pickup + Object -> Guest claims Pickup once -> Host grants once & removes -> late duplicate claim denied -> Host breaks Object -> Guest receives PropBroken."""
    h_log, g_log, h_rows, g_rows = run_pair(
        build, "pickups",
        ["--stand", "0", "0", "10", "--scenario", "pickups", "--loss", "10", "--lag", "20", "--jitter", "10", "--seed", "36"],
        ["--stand", "2", "0", "10", "--scenario", "pickups"],
        duration_host=6, duration_guest=5,
    )
    if "worldprop pickup resolved id=" not in g_log or "won=1 kind=3 amount=50" not in g_log:
        raise RuntimeError(("guest did not win health pickup grant", h_log, g_log))
    if "worldprop prop broken id=" not in g_log:
        raise RuntimeError(("guest did not receive PropBroken for shared object", h_log, g_log))
    if not re.search(r"worldprops .*pkp_gr=1/0 pkp_dn=[1-9]/0 won=0/1 brk=1/0", h_log):
        raise RuntimeError(("host did not grant exactly once, deny late duplicate claim, and emit PropBroken", h_log, g_log))
    if not re.search(r"worldprops .*pkp_gr=0/1 pkp_dn=0/[1-9] won=1/0 brk=0/1", g_log):
        raise RuntimeError(("guest stats mismatch for pickup grant/deny/broken", h_log, g_log))
    ev_in_h = sum(int(r["ev_worldprop_in"]) for r in h_rows)
    ev_in_g = sum(int(r["ev_worldprop_in"]) for r in g_rows)
    if ev_in_h < 2 or ev_in_g < 3 or any(None in r for r in h_rows):
        raise RuntimeError(("missing ev_worldprop CSV counts for pickups", ev_in_h, ev_in_g))
    print(f"PASS pickups_owner_first_and_prop_broken   host_in={ev_in_h} guest_in={ev_in_g}")


if __name__ == "__main__":
    root = Path(__file__).resolve().parents[1]
    build = root / (sys.argv[1] if len(sys.argv) > 1 else "build/s35")
    test_doors_snapshot_and_mission_authority(build)
    test_pickups_owner_first_and_prop_broken(build)
    print("ALL S3.5/S3.6 WORLDPROPS UDP TESTS PASSED")
