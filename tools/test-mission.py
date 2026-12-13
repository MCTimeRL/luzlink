"""Automated two-process UDP tests for S8.2 (Mission starten, Host-Vorrang, Gast-Stillhalten & Flug-Einladung).

Tests over real encrypted loopback UDP (always binding a free ephemeral port 0):
1. `mission_start_flow_lan` & `mission_start_flow_loss15`:
   - Guest triggers a stray solo mission while Idle -> sends `GuestConflict` (Host `conf >= 1`).
   - Host starts mission (after 600 ms hysteresis) with cutscene active + sends `MissionStart` (plus intentional
     duplicate `Start` replay to verify Guest dedup!) + automatic 30 s `MissionInvite` + S8.8 `Objective`.
   - Guest blocks duplicate `Start` (`dup >= 1`), accepts `SkyCam` flight invite (`inv_acc >= 1` on BOTH sides!).
   - Host transitions Cutscene -> Active -> `MissionEnd` (`Passed`), both sides cleanly return to `phase == 0`
     (`start >= 1`, `end >= 1`).
   - CSV column alignment & `ev_mission_in/out` verified.

Usage: python -I tools/test-mission.py [build_dir]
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


def parse_last_mission(text: str) -> dict:
    matches = re.findall(
        r"mission phase=(\d+) id=(\d+) start=(\d+) end=(\d+) inv=(\d+)/(\d+)/(\d+) conf=(\d+) dup=(\d+) obj=(\d+)",
        text,
    )
    if not matches:
        return {}
    m = matches[-1]
    return {
        "phase": int(m[0]),
        "id": int(m[1]),
        "start": int(m[2]),
        "end": int(m[3]),
        "inv_s": int(m[4]),
        "inv_r": int(m[5]),
        "inv_acc": int(m[6]),
        "conf": int(m[7]),
        "dup": int(m[8]),
        "obj": int(m[9]),
    }


def check_csv(path: str, label: str, side: str, required_min: dict) -> None:
    with open(path, newline="", encoding="utf-8") as f:
        rows = list(csv.reader(f))
    assert len(rows) >= 2, f"[{label}] {side} CSV empty"
    hdr = rows[0]
    totals = {}
    for col in required_min:
        assert col in hdr, f"[{label}] {side} CSV missing column {col}"
        totals[col] = 0
    for r in rows[1:]:
        assert len(r) == len(hdr), f"[{label}] {side} CSV column mismatch: {len(r)} vs {len(hdr)}"
        for col in required_min:
            totals[col] += int(r[hdr.index(col)])
    for col, min_val in required_min.items():
        assert totals[col] >= min_val, f"[{label}] {side} CSV {col}={totals[col]} < {min_val}"


def run_mission_test(exe: str, label: str, loss_pct: int) -> None:
    port = free_udp_port()
    secs = "7" if loss_pct > 0 else "6"
    extra = ["--net", "dsl", "--loss", str(loss_pct), "--seed", "8202"] if loss_pct > 0 else []
    with tempfile.TemporaryDirectory() as tmp:
        h_csv = os.path.join(tmp, "host.csv")
        g_csv = os.path.join(tmp, "guest.csv")
        p_host = subprocess.Popen(
            [exe, "--listen", "--port", str(port), "--scenario", "mission", "--seconds", secs, "--verbose",
             "--netlog", h_csv] + extra,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
        )
        time.sleep(0.25)
        p_guest = subprocess.Popen(
            [exe, "--host", "127.0.0.1", "--port", str(port), "--scenario", "mission", "--seconds", secs,
             "--verbose", "--netlog", g_csv] + extra,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
        )
        h_out, _ = p_host.communicate(timeout=20)
        g_out, _ = p_guest.communicate(timeout=20)
        assert p_host.returncode == 0, f"[{label}] host rc={p_host.returncode}\n{h_out}"
        assert p_guest.returncode == 0, f"[{label}] guest rc={p_guest.returncode}\n{g_out}"

        hs = parse_last_mission(h_out)
        gs = parse_last_mission(g_out)
        assert hs and gs, f"[{label}] missing mission summary\nHOST:\n{h_out}\nGUEST:\n{g_out}"

        assert hs["start"] >= 1 and hs["end"] >= 1 and hs["phase"] == 0, f"[{label}] host lifecycle failed: {hs}"
        assert gs["start"] >= 1 and gs["end"] >= 1 and gs["phase"] == 0, f"[{label}] guest lifecycle failed: {gs}"
        assert hs["inv_acc"] >= 1 and gs["inv_acc"] >= 1, f"[{label}] flight invite not accepted: {hs} {gs}"
        assert hs["conf"] >= 1 and gs["conf"] >= 1, f"[{label}] guest conflict not reported: {hs} {gs}"
        assert gs["dup"] >= 1, f"[{label}] duplicate MissionStart not deduped: {gs}"

        check_csv(h_csv, label, "host", {"ev_mission_in": 2, "ev_mission_out": 4})
        check_csv(g_csv, label, "guest", {"ev_mission_in": 4, "ev_mission_out": 2})
        print(f"PASS {label}: start/end={hs['start']}/{hs['end']} inv_acc={hs['inv_acc']}/{gs['inv_acc']} "
              f"conf={hs['conf']} dup={gs['dup']}")


def main() -> int:
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    build_dir = sys.argv[1] if len(sys.argv) > 1 else "build/s82"
    exe = find_fakepeer(root, build_dir)
    run_mission_test(exe, "mission_start_flow_lan", 0)
    run_mission_test(exe, "mission_start_flow_loss15", 15)
    print("ALL S8.2 MISSION START UDP TESTS PASSED")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
