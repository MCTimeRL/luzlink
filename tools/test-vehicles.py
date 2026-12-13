"""Automated two-process UDP tests for S4.2 (Mitfahren) and S4.3 (Fahrerwechsel & Besitz).

Tests over real encrypted loopback UDP (always binding a free ephemeral port 0):
1. Passenger seat arbitration + driver seat protection (`DriverProtected`) + `SeatGrant(0)`.
2. Cooperative driver<->passenger seat swap (`DriverSwapAsk` -> `DriverSwapAccept`) + seamless S3.1
   `Ask -> Give -> Confirm` vehicle ownership handoff to Guest under simulated DSL loss/jitter.
3. S1.9 `TrafficLog` CSV verification (`ev_veh_in,ev_veh_out` present and aligned).

Usage: python -I tools/test-vehicles.py [build_dir]
"""
import csv
import os
import re
import socket
import subprocess
import sys
import tempfile
import time


def free_udp_port() -> int:
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def find_fakepeer(root: str, build_dir: str) -> str:
    cand = os.path.join(root, build_dir, "Release", "fakepeer.exe")
    if os.path.isfile(cand):
        return cand
    raise FileNotFoundError(f"fakepeer.exe not found at {cand}")


def parse_last_vehicle_line(text: str) -> dict:
    matches = re.findall(
        r"vehicle car=(\d+) mine=(\d+) seat=(-?\d+)/(-?\d+) phase=(\d+) "
        r"cl=(\d+)/(\d+) gr=(\d+)/(\d+) dn=(\d+)/(\d+) drvProt=(\d+) "
        r"swReq=(\d+) swAcc=(\d+) swDone=(\d+)",
        text,
    )
    if not matches:
        return {}
    m = matches[-1]
    return {
        "car": int(m[0]),
        "mine": int(m[1]),
        "localSeat": int(m[2]),
        "peerSeat": int(m[3]),
        "phase": int(m[4]),
        "clSent": int(m[5]),
        "clRecv": int(m[6]),
        "grSent": int(m[7]),
        "grRecv": int(m[8]),
        "dnSent": int(m[9]),
        "dnRecv": int(m[10]),
        "drvProt": int(m[11]),
        "swReq": int(m[12]),
        "swAcc": int(m[13]),
        "swDone": int(m[14]),
    }


def run_passenger_and_swap_test(exe: str, net_args: list[str], label: str) -> None:
    port = free_udp_port()
    with tempfile.TemporaryDirectory() as tmp:
        host_csv = os.path.join(tmp, "host.csv")
        guest_csv = os.path.join(tmp, "guest.csv")

        host_cmd = [
            exe,
            "--listen",
            "--port",
            str(port),
            "--scenario",
            "passenger",
            "--seconds",
            "7",
            "--verbose",
            "--netlog",
            host_csv,
            *net_args,
        ]
        guest_cmd = [
            exe,
            "--host",
            "127.0.0.1",
            "--port",
            str(port),
            "--scenario",
            "passenger",
            "--seconds",
            "7",
            "--verbose",
            "--netlog",
            guest_csv,
            *net_args,
        ]

        p_host = subprocess.Popen(host_cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        time.sleep(0.25)
        p_guest = subprocess.Popen(guest_cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)

        g_out, _ = p_guest.communicate(timeout=20)
        h_out, _ = p_host.communicate(timeout=20)

        assert p_host.returncode == 0, f"[{label}] host failed ({p_host.returncode}):\n{h_out}"
        assert p_guest.returncode == 0, f"[{label}] guest failed ({p_guest.returncode}):\n{g_out}"

        h_st = parse_last_vehicle_line(h_out)
        g_st = parse_last_vehicle_line(g_out)
        assert "station=3" in g_out and "station=7" in h_out, f"[{label}] missing radio before/after swap"
        assert "tow: coupled" in g_out and "tow: detached" in g_out, f"[{label}] missing tow lifecycle: {g_out}"
        assert h_st, f"[{label}] missing host vehicle summary:\n{h_out}"
        assert g_st, f"[{label}] missing guest vehicle summary:\n{g_out}"

        # S4.2 assertions: shared vehicle discovered, forged driver claim denied (DriverProtected), passenger seat granted.
        assert h_st["car"] > 0 and g_st["car"] == h_st["car"], f"[{label}] car mismatch: host={h_st} guest={g_st}"
        assert h_st["drvProt"] >= 1, f"[{label}] host did not deny forged driver claim: {h_st}\n{h_out}"
        assert g_st["drvProt"] >= 1, f"[{label}] guest did not receive DriverProtected: {g_st}\n{g_out}"
        assert h_st["grSent"] >= 1 and g_st["grRecv"] >= 1, f"[{label}] SeatGrant missing: host={h_st} guest={g_st}"

        # S4.3 assertions: cooperative driver swap completed and S3.1 ownership transferred to Guest (mine=1, seat=-1).
        assert g_st["swReq"] >= 1 and g_st["swAcc"] >= 1, f"[{label}] guest swap ask/accept missing: {g_st}"
        assert h_st["swAcc"] >= 1, f"[{label}] host swap accept missing: {h_st}"
        assert g_st["mine"] == 1 and h_st["mine"] == 0, (
            f"[{label}] S3.1 ownership did not transfer to Guest: host={h_st} guest={g_st}\nHOST:\n{h_out}\nGUEST:\n{g_out}"
        )
        assert g_st["localSeat"] == -1 and h_st["localSeat"] == 0, (
            f"[{label}] final seats wrong (expected guest=-1, host=0): host={h_st} guest={g_st}"
        )
        assert g_st["swDone"] >= 1 and h_st["swDone"] >= 1, (
            f"[{label}] swap did not settle cleanly on both peers: host={h_st} guest={g_st}"
        )

        # S1.9 CSV verification: ev_veh_in and ev_veh_out present, aligned, and non-zero.
        for side, path in (("host", host_csv), ("guest", guest_csv)):
            with open(path, newline="", encoding="utf-8") as f:
                rows = list(csv.reader(f))
            assert len(rows) >= 2, f"[{label}] {side} CSV empty"
            hdr = rows[0]
            assert all(sum(int(row[hdr.index(k)]) for row in rows[1:]) > 0 for k in ("radio_in", "radio_out"))
            assert "ev_veh_in" in hdr and "ev_veh_out" in hdr, f"[{label}] {side} CSV missing ev_veh columns: {hdr}"
            i_in = hdr.index("ev_veh_in")
            i_out = hdr.index("ev_veh_out")
            tot_in = 0
            tot_out = 0
            for r in rows[1:]:
                assert len(r) == len(hdr), f"[{label}] {side} CSV column mismatch: {len(r)} vs {len(hdr)}"
                tot_in += int(r[i_in])
                tot_out += int(r[i_out])
            assert tot_in >= 2 and tot_out >= 2, (
                f"[{label}] {side} CSV ev_veh counts too low: in={tot_in} out={tot_out}"
            )

        print(
            f"PASS {label}: port={port} car={h_st['car']} drvProt={h_st['drvProt']} "
            f"grant={h_st['grSent']} swapDone=host:{h_st['swDone']}/guest:{g_st['swDone']} "
            f"owner=guest(seat={g_st['localSeat']},host={h_st['localSeat']})"
        )


def main() -> int:
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    build_dir = sys.argv[1] if len(sys.argv) > 1 else "build/s4"
    exe = find_fakepeer(root, build_dir)
    run_passenger_and_swap_test(exe, [], "passenger_swap_lan")
    run_passenger_and_swap_test(
        exe, ["--net", "dsl", "--loss", "15", "--seed", "4243"], "passenger_swap_loss15"
    )
    print("test-vehicles.py: ALL PASSED")
    return 0


if __name__ == "__main__":
    sys.exit(main())
