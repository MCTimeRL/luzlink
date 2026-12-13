"""S3.9 runtime world-state (IPL + Interior EntitySet) loopback test over real encrypted UDP (ephemeral port 0)."""
import csv
from pathlib import Path
import re
import socket
import subprocess
import sys
import tempfile
import time


def test_worldstate_snapshot_diff_restore(build):
    """Host sends Snapshot + minimal Diff under 12% loss; Guest converges to identical digest, flags story mismatch, restores on leave."""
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

        with spawn("host", ["--listen", "--stand", "0", "0", "10", "--scenario", "worldstate",
                            "--loss", "12", "--lag", "25", "--jitter", "12", "--seed", "39"], 5) as host:
            time.sleep(0.25)
            with spawn("guest", ["--host", "127.0.0.1", "--stand", "5", "0", "10", "--scenario", "worldstate"], 4) as guest:
                h_log = host.communicate(timeout=15)[0].decode(errors="replace")
                g_log = guest.communicate(timeout=15)[0].decode(errors="replace")
                if host.returncode or guest.returncode or "connected with" not in h_log or "connected with" not in g_log:
                    raise RuntimeError(("worldstate connect failed", h_log, g_log))

        with (Path(tmp) / "guest.csv").open(newline="") as f:
            g_rows = list(csv.DictReader(f))
        with (Path(tmp) / "host.csv").open(newline="") as f:
            h_rows = list(csv.DictReader(f))

    # Both sides must converge to the exact same final worldDigest after Snapshot (seq=1) + Diff (seq=2).
    h_digests = re.findall(r"worldstate .* seq=2 .* digest=([0-9A-Fa-f]{16})", h_log)
    g_digests = re.findall(r"worldstate .* seq=2 .* mismatch=1 digest=([0-9A-Fa-f]{16})", g_log)
    if not h_digests or not g_digests or h_digests[-1] != g_digests[-1]:
        raise RuntimeError(("worldstate digest mismatch after Snapshot+Diff", h_digests, g_digests, h_log, g_log))
    if "worldstate restore ipls=4 sets=2" not in g_log:
        raise RuntimeError(("guest did not restore all 4 IPL + 2 InteriorSet baselines on leave", g_log))

    ev_in = sum(int(r["ev_wstate_in"]) for r in g_rows)
    ev_out = sum(int(r["ev_wstate_out"]) for r in h_rows)
    if ev_in != 2 or ev_out != 2 or any(None in r for r in g_rows):
        raise RuntimeError(("unexpected ev_wstate CSV counts", ev_out, ev_in, g_rows))
    print(f"PASS worldstate_snapshot_diff_restore  digest={g_digests[-1]} ev_out={ev_out} ev_in={ev_in} restore=4+2")


if __name__ == "__main__":
    root = Path(__file__).resolve().parents[1]
    build = root / (sys.argv[1] if len(sys.argv) > 1 else "build/s3789")
    test_worldstate_snapshot_diff_restore(build)
