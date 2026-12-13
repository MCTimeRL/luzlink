"""S3.3 loopback test using two real encrypted UDP fakepeer endpoints. No game required."""
import csv
from pathlib import Path
import re
import socket
import subprocess
import sys
import tempfile
import time


def run(build):
    exe = build / "Release" / "fakepeer.exe"
    # Always bind an ephemeral free port (0) to avoid collisions across parallel agents.
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind(("127.0.0.1", 0))
        port = str(sock.getsockname()[1])

    with tempfile.TemporaryDirectory(dir=build) as tmp:
        # Host shares S3.3 traffic (12 ambient + 1 interacted = 13 entities) over a lossy simulated line;
        # Guest starts near (20 m -> NearShared, cap 0/0), splits to 175 m (SplitLocal, cap 100/100, ambient released),
        # then returns near (20 m -> NearShared again, ambient re-populated).
        host_log_path = Path(tmp) / "host.log"
        guest_log_path = Path(tmp) / "guest.log"
        with host_log_path.open("wb") as hf, guest_log_path.open("wb") as gf:
            def peer_to(name, out_file, *args):
                cmd = [str(exe), "--port", port, "--verbose", "--netlog", name + ".csv", *args]
                return subprocess.Popen(cmd, cwd=tmp, stdout=out_file, stderr=subprocess.STDOUT,
                                        creationflags=subprocess.CREATE_NO_WINDOW)

            with peer_to("host", hf, "--listen", "--stand", "5", "5", "5", "--scenario", "traffic",
                         "--loss", "6", "--dup", "10", "--lag", "25", "--jitter", "15",
                         "--seed", "33", "--seconds", "12") as host:
                time.sleep(0.25)
                with peer_to("guest", gf, "--host", "127.0.0.1", "--stand", "5", "5", "5",
                             "--scenario", "traffic_split", "--seconds", "11") as guest:
                    for proc in (guest, host):
                        rc = proc.wait(timeout=22)
                        if rc:
                            raise RuntimeError(f"fakepeer exited with {rc}")

        host_log = host_log_path.read_text(errors="replace")
        guest_log = guest_log_path.read_text(errors="replace")
        if "connected with" not in host_log or "connected with" not in guest_log:
            raise RuntimeError((host_log, guest_log))

        # 1. Host entered NearShared, transitioned to SplitLocal on separation, and re-entered NearShared on return.
        host_modes = [int(m) for m in re.findall(r"traffic host mode=(\d)", host_log)]
        if host_modes.count(1) < 2 or 2 not in host_modes:
            raise RuntimeError(("unexpected host mode sequence", host_modes, host_log))

        # 2. Guest received Msg::Population, enabled suppression (0/0), lifted it on split (100/100), and re-enabled it.
        guest_modes = [(int(m), int(s)) for m, s in re.findall(r"traffic guest mode=(\d) .*? suppress=(\d)", guest_log)]
        if (1, 1) not in guest_modes or (2, 0) not in guest_modes or guest_modes.count((1, 1)) < 2:
            raise RuntimeError(("unexpected guest mode/suppress sequence", guest_modes, guest_log))

        # 3. Entities reached full 13-entity shared state (12 ambient + 1 interacted) with matching 64-bit census hashes,
        #    and dropped back to 0 visible during split (interacted car hidden >150 m, ambient deleted).
        host_13 = re.findall(r"entities 13 hash ([0-9A-F]{16})", host_log)
        guest_13 = re.findall(r"entities 13 hash ([0-9A-F]{16})", guest_log)
        if not host_13 or not guest_13 or not (set(host_13) & set(guest_13)):
            raise RuntimeError(("no matching 13-entity census hash", host_13, guest_13, host_log, guest_log))
        if "entities 0 hash 0000000000000000" not in guest_log:
            raise RuntimeError(("guest never cleared ambient traffic on split", guest_log))

        # 4. CSV netlog recorded Msg::Population (pop_in / pop_out) and entity events cleanly without malformed rows.
        with (Path(tmp) / "host.csv").open(newline="") as stream:
            hrows = list(csv.DictReader(stream))
        with (Path(tmp) / "guest.csv").open(newline="") as stream:
            grows = list(csv.DictReader(stream))
        pop_out = sum(int(r["pop_out"]) for r in hrows)
        pop_in = sum(int(r["pop_in"]) for r in grows)
        ev_ent = sum(int(r["ev_entity_in"]) for r in grows)
        if pop_out < 6 or pop_in < 5 or ev_ent < 24 or any(None in r for r in grows):
            raise RuntimeError(("csv counts too low", pop_out, pop_in, ev_ent, host_log, guest_log))

        shared_hash = next(iter(set(host_13) & set(guest_13)))
        print(f"PASS traffic  modes={host_modes}  guest={guest_modes}  hash={shared_hash}  "
              f"pop_out={pop_out}  pop_in={pop_in}  ev_ent={ev_ent}")


if __name__ == "__main__":
    root = Path(__file__).resolve().parents[1]
    build = root / (sys.argv[1] if len(sys.argv) > 1 else "build/s33")
    run(build)
