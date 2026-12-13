#!/usr/bin/env python3
"""Two-process live UDP verification for S16 (Map UI, Independent Dual Waypoints, Passenger Adoption,
FollowPartner Live Tracking, Corrupt Packet Rejection & S1.9 CSV telemetry) over Ev::MapUi (33).
Always binds a free ephemeral UDP port (0) per docs/richtlinien.md §2.5.

Usage:
    python -I tools/test-mapui.py [build-dir]
"""
import os
import re
import socket
import subprocess
import sys
import tempfile
import time


def free_udp_port() -> int:
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.bind(("127.0.0.1", 0))
    port = s.getsockname()[1]
    s.close()
    return port


def parse_summary(text: str) -> dict:
    m = re.search(r"MAPUI_SUMMARY\s+([^\r\n]+)", text)
    if not m:
        return {}
    out = {}
    for tok in m.group(1).split():
        if "=" in tok:
            k, v = tok.split("=", 1)
            out[k] = int(v)
    return out


def run_case(exe: str, label: str, extra_guest_args: list[str], seconds: int) -> None:
    port = free_udp_port()
    with tempfile.TemporaryDirectory() as tmp:
        host_csv = os.path.join(tmp, "host.csv")
        guest_csv = os.path.join(tmp, "guest.csv")

        host_cmd = [
            exe, "--listen", "--port", str(port), "--scenario", "mapui",
            "--seconds", str(seconds), "--netlog", host_csv, "--verbose",
        ]
        guest_cmd = [
            exe, "--host", "127.0.0.1", "--port", str(port), "--scenario", "mapui",
            "--seconds", str(seconds), "--netlog", guest_csv, "--verbose",
        ] + extra_guest_args

        host = subprocess.Popen(host_cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        time.sleep(0.25)
        guest = subprocess.Popen(guest_cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        h_out, _ = host.communicate(timeout=seconds + 25)
        g_out, _ = guest.communicate(timeout=seconds + 25)

        if host.returncode != 0 or guest.returncode != 0:
            raise AssertionError(
                f"[{label}] nonzero exit host={host.returncode} guest={guest.returncode}\n"
                f"--- HOST ---\n{h_out}\n--- GUEST ---\n{g_out}"
            )

        hs = parse_summary(h_out)
        gs = parse_summary(g_out)
        if not hs or not gs:
            raise AssertionError(f"[{label}] missing MAPUI_SUMMARY\nHOST:\n{h_out}\nGUEST:\n{g_out}")

        checks = [
            ("host ev_tx >= 2", hs.get("ev_tx", 0) >= 2),
            ("host ev_rx >= 2", hs.get("ev_rx", 0) >= 2),
            ("host own_chg >= 2", hs.get("own_chg", 0) >= 2),
            ("host peer_chg >= 1", hs.get("peer_chg", 0) >= 1),
            ("host bad >= 1 (corrupt Ev::MapUi rejected)", hs.get("bad", 0) >= 1),
            ("guest ev_tx >= 3", gs.get("ev_tx", 0) >= 3),
            ("guest ev_rx >= 2", gs.get("ev_rx", 0) >= 2),
            ("guest peer_chg >= 2", gs.get("peer_chg", 0) >= 2),
            ("guest pass_ad >= 1", gs.get("pass_ad", 0) >= 1),
            ("guest pass_res >= 1", gs.get("pass_res", 0) >= 1),
            ("guest flw_start >= 1", gs.get("flw_start", 0) >= 1),
            ("guest clk_p >= 1", gs.get("clk_p", 0) >= 1),
            ("guest clk_wp >= 1", gs.get("clk_wp", 0) >= 1),
        ]
        failed = [name for name, ok in checks if not ok]
        if failed:
            raise AssertionError(
                f"[{label}] failed checks: {failed}\nhost={hs}\nguest={gs}\n"
                f"--- HOST ---\n{h_out}\n--- GUEST ---\n{g_out}"
            )

        # Verify S1.9 CSV netlog contains ev_mapui_in,ev_mapui_out header and nonzero counters.
        with open(host_csv, "r", encoding="utf-8") as fh:
            lines = [ln.strip() for ln in fh if ln.strip()]
        assert lines and "ev_mapui_in,ev_mapui_out" in lines[0], f"[{label}] missing ev_mapui CSV columns: {lines[:2]}"
        cols = lines[0].split(",")
        i_in = cols.index("ev_mapui_in")
        i_out = cols.index("ev_mapui_out")
        total_in = sum(int(ln.split(",")[i_in]) for ln in lines[1:])
        total_out = sum(int(ln.split(",")[i_out]) for ln in lines[1:])
        assert total_in >= 2 and total_out >= 2, (
            f"[{label}] expected nonzero ev_mapui CSV counts, got in={total_in} out={total_out}"
        )

        print(f"[PASS] {label}: host={hs} guest={gs} csv_mapui=({total_in} in, {total_out} out)")


def main() -> int:
    build_dir = sys.argv[1] if len(sys.argv) > 1 else "build/s16"
    exe = os.path.join(build_dir, "Release", "fakepeer.exe")
    if not os.path.isfile(exe):
        print(f"ERROR: fakepeer.exe not found at {exe}", file=sys.stderr)
        return 2

    run_case(exe, "S16 Clean LAN (Dual WP + Passenger Adopt + Follow + Corrupt Guard)", [], seconds=5)
    run_case(exe, "S16 30% Packet Loss + 30 ms Lag (Reliable Ev::MapUi Delivery)",
             ["--loss", "30", "--lag", "30", "--seed", "0x5160FACE"], seconds=8)
    print("ALL PASSED")
    return 0


if __name__ == "__main__":
    sys.exit(main())
