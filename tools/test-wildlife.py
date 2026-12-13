"""S3.8 wildlife loopback test using two real encrypted UDP fakepeer endpoints (ephemeral port 0)."""
import csv
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import time


def test_wildlife_sync(build):
    """Host shares a dangerous predator + 2 ambient animals (dog + airborne bird) under 10% loss; Guest receives all 3."""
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

        with spawn("host", ["--listen", "--stand", "0", "0", "10", "--scenario", "wildlife",
                            "--loss", "10", "--lag", "20", "--jitter", "10", "--seed", "38"], 5) as host:
            time.sleep(0.25)
            with spawn("guest", ["--host", "127.0.0.1", "--stand", "10", "0", "10", "--scenario", "wildlife"], 4) as guest:
                h_log = host.communicate(timeout=15)[0].decode(errors="replace")
                g_log = guest.communicate(timeout=15)[0].decode(errors="replace")
                if host.returncode or guest.returncode or "connected with" not in h_log or "connected with" not in g_log:
                    raise RuntimeError(("wildlife connect failed", h_log, g_log))

        with (Path(tmp) / "guest.csv").open(newline="") as f:
            g_rows = list(csv.DictReader(f))

    if "wildlife animals=3 peds=3" not in h_log:
        raise RuntimeError(("host did not create all 3 wildlife animals", h_log))
    if "wildlife animals=3 peds=3" not in g_log:
        raise RuntimeError(("guest did not receive all 3 wildlife animals with kDescAnimal", g_log))
    ent_in = sum(int(r["ev_entity_in"]) for r in g_rows)
    if ent_in < 3 or any(None in r for r in g_rows):
        raise RuntimeError(("guest CSV missing ev_entity_in for wildlife", ent_in, g_rows))
    print(f"PASS wildlife_sync  animals=3 ev_entity_in={ent_in}")


if __name__ == "__main__":
    root = Path(__file__).resolve().parents[1]
    build = root / (sys.argv[1] if len(sys.argv) > 1 else "build/s3789")
    test_wildlife_sync(build)
