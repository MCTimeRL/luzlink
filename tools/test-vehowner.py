"""Automated two-process UDP tests for S4.9 (Eigene Fahrzeuge) and S4.10 (NPC-Autos klauen).

Tests over real encrypted loopback UDP (always binding a free ephemeral port 0):
1. `personal_vehicle_access`: Guest brings tuned personal vehicle (`kDescPersonalVehicle`, `MYCAR1`, 3 mods)
   with `PassengerOnly` -> escalates to `Locked`. Host sees `kDescPersonalVehicle`, cannot steal/carjack it
   (`blk >= 1`, Guest stays owner `mine=1`), and CSV `ev_veh_in/out` aligns.
2. `npc_carjack_handoff` (LAN + 15% DSL loss): Host owns an S3.3 ambient traffic vehicle with an NPC driver.
   Guest sends `CarjackStart` -> Host ejects NPC (`eject=1`, `kPedFlagFleeing`), yields seat -1, and S3.1
   `Ask -> Give -> Confirm` transfers vehicle ownership seamlessly to Guest (`mine=1`) while Guest observes
   the fleeing NPC (`flee=1`).

Usage: python -I tools/test-vehowner.py [build_dir]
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


def parse_last_vehowner(text: str) -> dict:
    matches = re.findall(
        r"vehowner car=(\d+) drv=(\d+) mine=(\d+) persFlag=(\d+) "
        r"locPers=(\d+)\((\d+)\) peerPers=(\d+)\((\d+)\) blk=(\d+) "
        r"jackSt=(\d+) jackGr=(\d+) jackDn=(\d+) jackOk=(\d+) eject=(\d+) flee=(\d+)",
        text,
    )
    if not matches:
        return {}
    m = matches[-1]
    return {
        "car": int(m[0]),
        "drv": int(m[1]),
        "mine": int(m[2]),
        "persFlag": int(m[3]),
        "locPers": int(m[4]),
        "locAcc": int(m[5]),
        "peerPers": int(m[6]),
        "peerAcc": int(m[7]),
        "blk": int(m[8]),
        "jackSt": int(m[9]),
        "jackGr": int(m[10]),
        "jackDn": int(m[11]),
        "jackOk": int(m[12]),
        "eject": int(m[13]),
        "flee": int(m[14]),
    }


def check_csv(path: str, label: str, side: str, min_ev_in: int = 0, min_ev_out: int = 0) -> None:
    with open(path, newline="", encoding="utf-8") as f:
        rows = list(csv.reader(f))
    assert len(rows) >= 2, f"[{label}] {side} CSV empty"
    hdr = rows[0]
    assert "ev_veh_in" in hdr and "ev_veh_out" in hdr, f"[{label}] {side} CSV missing ev_veh columns"
    i_in = hdr.index("ev_veh_in")
    i_out = hdr.index("ev_veh_out")
    tot_in = 0
    tot_out = 0
    for r in rows[1:]:
        assert len(r) == len(hdr), f"[{label}] {side} CSV column mismatch: {len(r)} vs {len(hdr)}"
        tot_in += int(r[i_in])
        tot_out += int(r[i_out])
    assert tot_in >= min_ev_in and tot_out >= min_ev_out, (
        f"[{label}] {side} CSV ev_veh counts too low: in={tot_in} (min {min_ev_in}), out={tot_out} (min {min_ev_out})"
    )


def run_personal_test(exe: str) -> None:
    port = free_udp_port()
    with tempfile.TemporaryDirectory() as tmp:
        h_csv = os.path.join(tmp, "host.csv")
        g_csv = os.path.join(tmp, "guest.csv")
        p_host = subprocess.Popen(
            [exe, "--listen", "--port", str(port), "--scenario", "personal", "--seconds", "6", "--verbose", "--netlog", h_csv],
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
        )
        time.sleep(0.25)
        p_guest = subprocess.Popen(
            [exe, "--host", "127.0.0.1", "--port", str(port), "--scenario", "personal", "--seconds", "6", "--verbose", "--netlog", g_csv],
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
        )
        g_out, _ = p_guest.communicate(timeout=20)
        h_out, _ = p_host.communicate(timeout=20)
        assert p_host.returncode == 0 and p_guest.returncode == 0, f"[personal] exit nonzero:\n{h_out}\n{g_out}"

        hs = parse_last_vehowner(h_out)
        gs = parse_last_vehowner(g_out)
        assert hs and gs, f"[personal] missing summary:\nHOST:\n{h_out}\nGUEST:\n{g_out}"
        assert gs["car"] > 0 and hs["car"] == gs["car"], f"[personal] car mismatch: host={hs} guest={gs}"
        assert hs["persFlag"] == 1 and gs["persFlag"] == 1, f"[personal] kDescPersonalVehicle missing: {hs} {gs}"
        assert hs["peerPers"] == gs["car"] and hs["peerAcc"] == 2, f"[personal] Locked access not synced: {hs}"
        assert hs["blk"] >= 1, f"[personal] Host steal attempt was not blocked: {hs}"
        assert gs["mine"] == 1 and hs["mine"] == 0, f"[personal] Guest lost ownership of protected car: {hs} {gs}"
        check_csv(h_csv, "personal", "host", min_ev_in=2, min_ev_out=0)
        check_csv(g_csv, "personal", "guest", min_ev_in=0, min_ev_out=2)
        print(
            f"PASS personal_vehicle_access: port={port} car={gs['car']} persFlag=1 "
            f"access={hs['peerAcc']} blocked={hs['blk']} owner=guest"
        )


def run_carjack_test(exe: str, net_args: list[str], label: str) -> None:
    port = free_udp_port()
    with tempfile.TemporaryDirectory() as tmp:
        h_csv = os.path.join(tmp, "host.csv")
        g_csv = os.path.join(tmp, "guest.csv")
        p_host = subprocess.Popen(
            [exe, "--listen", "--port", str(port), "--scenario", "carjack", "--seconds", "6", "--verbose", "--netlog", h_csv, *net_args],
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
        )
        time.sleep(0.25)
        p_guest = subprocess.Popen(
            [exe, "--host", "127.0.0.1", "--port", str(port), "--scenario", "carjack", "--seconds", "6", "--verbose", "--netlog", g_csv, *net_args],
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
        )
        g_out, _ = p_guest.communicate(timeout=20)
        h_out, _ = p_host.communicate(timeout=20)
        assert p_host.returncode == 0 and p_guest.returncode == 0, f"[{label}] exit nonzero:\n{h_out}\n{g_out}"

        hs = parse_last_vehowner(h_out)
        gs = parse_last_vehowner(g_out)
        assert hs and gs, f"[{label}] missing summary:\nHOST:\n{h_out}\nGUEST:\n{g_out}"
        assert hs["car"] > 0 and gs["car"] == hs["car"], f"[{label}] car mismatch: {hs} {gs}"
        assert hs["eject"] >= 1 and hs["jackGr"] >= 1, f"[{label}] Host did not eject NPC: {hs}\n{h_out}"
        assert gs["jackSt"] >= 1 and gs["jackOk"] >= 1, f"[{label}] Guest did not complete carjack: {gs}\n{g_out}"
        assert gs["mine"] == 1 and hs["mine"] == 0, (
            f"[{label}] Ownership did not transfer to Guest thief: host={hs} guest={gs}\nHOST:\n{h_out}\nGUEST:\n{g_out}"
        )
        assert gs["flee"] == 1, f"[{label}] Guest did not observe ejected NPC fleeing: {gs}"
        check_csv(h_csv, label, "host", min_ev_in=1, min_ev_out=1)
        check_csv(g_csv, label, "guest", min_ev_in=1, min_ev_out=1)
        print(
            f"PASS {label}: port={port} car={hs['car']} npc={hs['drv']} "
            f"ejected={hs['eject']} flee={gs['flee']} owner=guest"
        )


def main() -> int:
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    build_dir = sys.argv[1] if len(sys.argv) > 1 else "build/s4910"
    exe = find_fakepeer(root, build_dir)
    run_personal_test(exe)
    run_carjack_test(exe, [], "npc_carjack_lan")
    run_carjack_test(exe, ["--net", "dsl", "--loss", "15", "--seed", "4910"], "npc_carjack_loss15")
    print("test-vehowner.py: ALL PASSED")
    return 0


if __name__ == "__main__":
    sys.exit(main())
