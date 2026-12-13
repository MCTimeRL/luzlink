"""S7.2, S7.4, S7.5 & S7.6 loopback tests using two real encrypted UDP fakepeer endpoints (ephemeral port 0)."""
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


def parse_last_shops(log):
    pat = re.compile(
        r"shops buy=(\d+)/(\d+) spent=(\d+) wmod=(\d+)/(\d+)\(L=(\d+),P=(\d+),fl=(\d),sil=(\d)\) "
        r"work=(\d+)/(\d+)/(\d+) inv=(\d+)/(\d+) sleep=(\d+) gar=(\d+)"
    )
    matches = pat.findall(log)
    if not matches:
        return None
    m = matches[-1]
    return {
        "buy_local": int(m[0]),
        "buy_peer": int(m[1]),
        "spent": int(m[2]),
        "wmod_tx": int(m[3]),
        "wmod_rx": int(m[4]),
        "wmod_local_comps": int(m[5]),
        "wmod_peer_comps": int(m[6]),
        "peer_flash": int(m[7]),
        "peer_sil": int(m[8]),
        "repairs": int(m[9]),
        "washes": int(m[10]),
        "tunes": int(m[11]),
        "inv_tx": int(m[12]),
        "inv_rx": int(m[13]),
        "sleeps": int(m[14]),
        "garage": int(m[15]),
    }


def test_shops_full_cycle(build):
    """Full S7.2/S7.4/S7.5/S7.6 cycle over Ev::Economy (24) under 10% packet loss + 25 ms lag."""
    h_log, g_log, h_rows, g_rows = run_pair(
        build, "shops_full_cycle",
        ["--scenario", "shops", "--loss", "10", "--lag", "25", "--jitter", "15", "--seed", "72456"],
        ["--scenario", "shops"],
        duration_host=7, duration_guest=6,
    )
    hs = parse_last_shops(h_log)
    gs = parse_last_shops(g_log)
    if not hs or not gs:
        raise RuntimeError(("missing shops summary lines", h_log, g_log))

    # S7.2: Guest shop purchase synced to Host.
    if gs["buy_local"] < 1 or hs["buy_peer"] < 1 or gs["spent"] != 550:
        raise RuntimeError(("S7.2 shop purchase/spend mismatch", hs, gs))
    # S7.4: Weapon attachments (3 comps + flashlight + silenced) synced to Host; Host's 1 comp synced to Guest.
    if hs["wmod_rx"] < 1 or hs["wmod_peer_comps"] != 3 or hs["peer_flash"] != 1 or hs["peer_sil"] != 1:
        raise RuntimeError(("S7.4 guest weapon mods not synced to host", hs, gs))
    if gs["wmod_rx"] < 1 or gs["wmod_peer_comps"] != 1:
        raise RuntimeError(("S7.4 host weapon mods not synced to guest", hs, gs))
    # S7.5: Workshop repair + wash synced to Host.
    if hs["repairs"] < 1 or hs["washes"] < 1:
        raise RuntimeError(("S7.5 workshop repair/wash did not sync", hs, gs))
    # S7.6: Safehouse invite, cooperative 2-player sleep (+6 h) & 4-slot garage recall.
    if hs["inv_tx"] < 1 or gs["inv_rx"] < 1:
        raise RuntimeError(("S7.6 safehouse invite did not sync", hs, gs))
    if hs["sleeps"] < 1 or gs["sleeps"] < 1:
        raise RuntimeError(("S7.6 cooperative sleep did not commit for both", hs, gs))
    if hs["garage"] < 1 or gs["garage"] < 1:
        raise RuntimeError(("S7.6 garage recall did not sync", hs, gs))

    # Verify S1.9 CSV columns ev_econ_in / ev_econ_out and row integrity.
    if not h_rows or not g_rows or any(None in r for r in h_rows) or any(None in r for r in g_rows):
        raise RuntimeError(("malformed CSV rows", h_rows, g_rows))
    h_in = sum(int(r["ev_econ_in"]) for r in h_rows)
    h_out = sum(int(r["ev_econ_out"]) for r in h_rows)
    g_in = sum(int(r["ev_econ_in"]) for r in g_rows)
    g_out = sum(int(r["ev_econ_out"]) for r in g_rows)
    if h_in < 5 or h_out < 3 or g_in < 3 or g_out < 5:
        raise RuntimeError(("missing ev_econ CSV counts", h_in, h_out, g_in, g_out))

    print(
        f"PASS shops_full_cycle  buy={gs['buy_local']}/{hs['buy_peer']} wmods={hs['wmod_peer_comps']}/{gs['wmod_peer_comps']} "
        f"rep={hs['repairs']} wash={hs['washes']} sleep={hs['sleeps']}/{gs['sleeps']} gar={hs['garage']} "
        f"csv_econ(H={h_out}/{h_in},G={g_out}/{g_in})"
    )


if __name__ == "__main__":
    root = Path(__file__).resolve().parents[1]
    build = root / (sys.argv[1] if len(sys.argv) > 1 else "build/s7256")
    test_shops_full_cycle(build)
    print("ALL S7.2/S7.4/S7.5/S7.6 SHOPS UDP TESTS PASSED")
