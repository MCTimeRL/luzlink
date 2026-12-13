"""S4.4-S4.7 loopback tests using two real encrypted UDP fakepeer endpoints (ephemeral port 0). No game required."""
import csv
from pathlib import Path
import re
import socket
import subprocess
import sys
import tempfile
import time


def run_pair(build, name, host_args, guest_args, duration_host=7, duration_guest=6):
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


def parse_vehdetail_lines(log):
    pat = re.compile(
        r"vehdetail tracked=(\d+) det=(\d+)/(\d+) act=(\d+)/(\d+) remRep=(\d+)/(\d+) "
        r"expl=(\d+)/(\d+) horn=(\d+) door=(\d+) appUpd=(\d+) plate=(\S+) types=(\d+)/(\d+)/(\d+)"
    )
    out = []
    for m in pat.finditer(log):
        out.append({
            "tracked": int(m.group(1)),
            "det_tx": int(m.group(2)),
            "det_rx": int(m.group(3)),
            "act_tx": int(m.group(4)),
            "act_rx": int(m.group(5)),
            "rem_tx": int(m.group(6)),
            "rem_acc": int(m.group(7)),
            "expl": int(m.group(8)),
            "expl_sup": int(m.group(9)),
            "horn": int(m.group(10)),
            "door": int(m.group(11)),
            "app_upd": int(m.group(12)),
            "plate": m.group(13),
            "boat": int(m.group(14)),
            "heli": int(m.group(15)),
            "plane": int(m.group(16)),
        })
    return out


def test_veh_damage_bidirectional(build):
    """S4.4 live appearance + S4.5 bidirectional damage & explosion + S4.6 horn/hood/lights over 10% loss."""
    h_log, g_log, h_rows, g_rows = run_pair(
        build, "veh_damage_bidirectional",
        ["--stand", "0", "0", "10", "--scenario", "veh_damage", "--loss", "10", "--lag", "25", "--seed", "44"],
        ["--stand", "8", "0", "10", "--scenario", "veh_damage", "--loss", "10", "--lag", "25", "--seed", "45"],
        duration_host=7, duration_guest=6,
    )
    h_vd = parse_vehdetail_lines(h_log)
    g_vd = parse_vehdetail_lines(g_log)
    if not h_vd or not g_vd:
        raise RuntimeError(("missing vehdetail verbose lines", h_log, g_log))
    h_last, g_last = h_vd[-1], g_vd[-1]
    if h_last["app_upd"] < 1 or g_last["plate"] != "LUZLINK":
        raise RuntimeError(("S4.4 live appearance/plateText did not reach guest", h_last, g_last, g_log))
    if g_last["horn"] < 1 or g_last["door"] < 1:
        raise RuntimeError(("S4.6 horn or hood door action missing at guest", h_last, g_last, g_log))
    if g_last["rem_tx"] < 2 or h_last["rem_acc"] < 2:
        raise RuntimeError(("S4.5 bidirectional non-owner damage reports not accepted by host", h_last, g_last, h_log, g_log))
    if h_last["expl"] < 1 or g_last["expl"] < 1:
        raise RuntimeError(("S4.5 explosion did not sync cleanly", h_last, g_last, h_log, g_log))

    h_det_out = sum(int(r["veh_detail_out"]) for r in h_rows)
    g_det_in = sum(int(r["veh_detail_in"]) for r in g_rows)
    h_ev_in = sum(int(r["ev_veh_in"]) for r in h_rows)
    g_ev_in = sum(int(r["ev_veh_in"]) for r in g_rows)
    if h_det_out < 3 or g_det_in < 2 or h_ev_in < 2 or g_ev_in < 3:
        raise RuntimeError(("CSV veh_detail/ev_veh counts too low", h_det_out, g_det_in, h_ev_in, g_ev_in))
    if any(None in r for r in h_rows) or any(None in r for r in g_rows):
        raise RuntimeError(("CSV column mismatch", h_rows[:2], g_rows[:2]))
    print(f"PASS veh_damage_bidirectional host(remAcc={h_last['rem_acc']}, appUpd={h_last['app_upd']}, detOut={h_det_out}) "
          f"guest(plate={g_last['plate']}, horn={g_last['horn']}, door={g_last['door']}, expl={g_last['expl']}, detIn={g_det_in})")


def test_veh_types_profiles(build):
    """S4.7 Boat (anchor), Heli (rotor) and Plane (landing gear) stream cleanly over Msg::VehicleDetail."""
    h_log, g_log, h_rows, g_rows = run_pair(
        build, "veh_types_profiles",
        ["--stand", "0", "0", "10", "--scenario", "veh_types", "--loss", "5", "--lag", "20", "--seed", "47"],
        ["--stand", "15", "0", "10", "--scenario", "veh_types", "--loss", "5", "--lag", "20", "--seed", "48"],
        duration_host=6, duration_guest=5,
    )
    g_vd = parse_vehdetail_lines(g_log)
    if not g_vd:
        raise RuntimeError(("missing vehdetail lines in veh_types", g_log))
    g_last = g_vd[-1]
    if not (g_last["boat"] == 1 and g_last["heli"] == 1 and g_last["plane"] == 1):
        raise RuntimeError(("guest did not receive all 3 vehicle types (boat/heli/plane)", g_last, h_log, g_log))
    g_det_in = sum(int(r["veh_detail_in"]) for r in g_rows)
    if g_det_in < 3 or any(None in r for r in g_rows):
        raise RuntimeError(("CSV veh_detail_in missing in veh_types", g_det_in))
    print(f"PASS veh_types_profiles       guest(boat={g_last['boat']}, heli={g_last['heli']}, plane={g_last['plane']}, detIn={g_det_in})")


if __name__ == "__main__":
    root = Path(__file__).resolve().parents[1]
    build = root / (sys.argv[1] if len(sys.argv) > 1 else "build/s44")
    test_veh_damage_bidirectional(build)
    test_veh_types_profiles(build)
    print("ALL S4.4-S4.7 VEHICLE DETAIL UDP TESTS PASSED")
