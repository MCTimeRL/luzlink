#!/usr/bin/env python3
"""S1.10 on one PC: two fakepeers find each other by invite code, punching, relay, LAN beacon and router mapping.

    python tools\\test-verbinden.py build\\s110

The STUN server, the NAT-PMP router and the UPnP router are small stand-ins on the loopback; nothing leaves this PC.
Every port is one the system picks.
"""
import http.server
import os
import re
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BUILD = sys.argv[1] if len(sys.argv) > 1 else "build"
PEER = os.path.join(ROOT, BUILD, "Release", "fakepeer.exe")
STUN_MAGIC = 0x2112A442


def udp():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.bind(("127.0.0.1", 0))
    return s


def serve(sock, answer):
    def run():
        while True:
            try:
                data, addr = sock.recvfrom(2048)
            except ConnectionResetError:
                continue
            except OSError:
                return
            out = answer(data, addr)
            if out:
                sock.sendto(out, addr)
    threading.Thread(target=run, daemon=True).start()
    return "127.0.0.1:%d" % sock.getsockname()[1]


def stun_answer(data, addr):
    if len(data) < 20 or struct.unpack("!HHI", data[:8])[::2] != (0x0001, STUN_MAGIC):
        return None
    ip = struct.unpack("!I", socket.inet_aton(addr[0]))[0]
    mapped = struct.pack("!HHBBHI", 0x0020, 8, 0, 1, addr[1] ^ (STUN_MAGIC >> 16), ip ^ STUN_MAGIC)
    return struct.pack("!HHI", 0x0101, len(mapped), STUN_MAGIC) + data[8:20] + mapped


class NatPmp:
    """A router that says yes: external port = the one asked for, address 203.0.113.5 (documentation range)."""
    def __init__(self):
        self.mapped, self.released = [], []
        self.at = serve(udp(), self.answer)

    def answer(self, data, addr):
        if data == b"\0\0":
            return struct.pack("!BBHI4s", 0, 128, 0, 1, socket.inet_aton("203.0.113.5"))
        if len(data) != 12 or data[:2] != b"\0\1":
            return None
        inner, outer, lifetime = struct.unpack("!HHI", data[4:])
        (self.mapped if lifetime else self.released).append(inner)
        return struct.pack("!BBHIHHI", 0, 129, 0, 1, inner, outer if lifetime else 0, lifetime)


class Upnp:
    """SSDP, the device description and the two SOAP actions of an internet gateway."""
    def __init__(self):
        self.actions = []
        upnp = self

        class Handler(http.server.BaseHTTPRequestHandler):
            def log_message(self, *args):
                pass

            def reply(self, body):
                data = body.encode()
                self.send_response(200)
                self.send_header("Content-Type", "text/xml")
                self.send_header("Content-Length", str(len(data)))
                self.end_headers()
                self.wfile.write(data)

            def do_GET(self):
                self.reply('<?xml version="1.0"?><root><device><deviceList><device><serviceList><service>'
                           "<serviceType>urn:schemas-upnp-org:service:WANIPConnection:1</serviceType>"
                           "<controlURL>/ctl</controlURL></service></serviceList></device></deviceList></device></root>")

            def do_POST(self):
                self.rfile.read(int(self.headers.get("Content-Length", 0)))
                action = self.headers.get("SOAPAction", "").strip('"').split("#")[-1]
                upnp.actions.append(action)
                extra = "<NewExternalIPAddress>203.0.113.7</NewExternalIPAddress>" if action == "GetExternalIPAddress" else ""
                self.reply('<?xml version="1.0"?><s:Envelope><s:Body><u:%sResponse>%s</u:%sResponse></s:Body></s:Envelope>'
                           % (action, extra, action))

        self.server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        threading.Thread(target=self.server.serve_forever, daemon=True).start()
        location = "http://127.0.0.1:%d/desc.xml" % self.server.server_address[1]
        self.at = serve(udp(), lambda data, addr: ("HTTP/1.1 200 OK\r\nLOCATION: %s\r\n\r\n" % location).encode()
                        if data.startswith(b"M-SEARCH") else None)


class Run:
    """One program, its output into a file."""
    def __init__(self, folder, name, command):
        self.path = os.path.join(folder, name + ".log")
        self.log = open(self.path, "wb")
        self.proc = subprocess.Popen(command, stdout=self.log, stderr=subprocess.STDOUT, cwd=ROOT)

    def text(self):
        with open(self.path, "rb") as f:
            return f.read().decode("utf-8", "replace")

    def wait_for(self, pattern, seconds=12):
        until = time.time() + seconds
        while time.time() < until:
            m = re.search(pattern, self.text())
            if m:
                return m
            if self.proc.poll() is not None:
                break
            time.sleep(0.05)
        raise AssertionError("no '%s' in:\n%s" % (pattern, self.text()))

    def end(self, seconds=20):
        try:
            self.proc.wait(seconds)
        except subprocess.TimeoutExpired:
            self.stop()
        return self.text()

    def stop(self):
        if self.proc.poll() is None:
            self.proc.kill()
            self.proc.wait()
        self.log.close()


class Case:
    def __init__(self, folder):
        self.folder, self.runs = folder, []

    def peer(self, name, *args, seconds=9):
        run = Run(self.folder, name, [PEER, "--scenario", "invite", "--seconds", str(seconds)] + list(args))
        self.runs.append(run)
        return run

    def host(self, *args, seconds=11):
        return self.peer("host%d" % len(self.runs), "--listen", "--port", "0", *args, seconds=seconds)

    def guest(self, *args, seconds=9):
        return self.peer("guest%d" % len(self.runs), *args, seconds=seconds)

    def close(self):
        for run in self.runs:
            run.stop()


def code_of(host):
    return host.wait_for(r"invite code (LZ-[0-9A-Z-]+)").group(1)


def talked(host, guest, way):
    guest.wait_for(r"connected via %s, key verified" % way)
    host.wait_for(r"connected via")
    host.wait_for(r"chat <- hello from the guest")
    guest.wait_for(r"chat <- hello from the host")


def test_direct(case, stun):
    host = case.host("--stun", stun)
    guest = case.guest("--code", code_of(host), "--only", "direct", "--stun", stun)
    talked(host, guest, "Direct")


def test_lan_code(case, stun):
    host = case.host("--stun", stun)
    guest = case.guest("--code", code_of(host))
    talked(host, guest, "(LAN|VPN|Direct)")


def test_wrong_key(case, stun):
    host = case.host("--stun", stun)
    guest = case.guest("--code", code_of(host), "--only", "direct", "--wrong-key", seconds=5)
    guest.wait_for(r"wrong key")
    out = guest.end()
    assert "connected via" not in out, out


def test_punch(case, stun):
    ret = os.path.join(case.folder, "return.txt")
    host = case.host("--stun", stun, "--return-file", ret, seconds=14)
    guest = case.guest("--code", code_of(host), "--only", "none", "--stun", stun, seconds=11)
    code = guest.wait_for(r"return code (LR-[0-9A-Z-]+)").group(1)
    with open(ret, "w") as f:
        f.write("here it is: %s thanks" % code)
    host.wait_for(r"punching towards the guest")
    talked(host, guest, "(LAN|VPN|Direct)")


def test_relay(case, stun):
    relay = Run(case.folder, "relay", [sys.executable, "-I", os.path.join(ROOT, "tools", "relay.py"),
                                       "--port", "0", "--bind", "127.0.0.1"])
    case.runs.append(relay)
    at = "127.0.0.1:" + relay.wait_for(r"on UDP port (\d+)").group(1)
    host = case.host("--relay", at, seconds=13)
    guest = case.guest("--code", code_of(host), "--only", "relay", seconds=11)
    talked(host, guest, "Relay")
    relay.wait_for(r"paired: 1")


def test_beacon(case, stun):
    s = udp()
    port = s.getsockname()[1]
    s.close()
    host = case.host("--beacon-to", "127.0.0.1:%d" % port)
    guest = case.guest("--find", str(port))
    guest.wait_for(r"found host fakepeer at 127\.0\.0\.1:\d+")
    guest.wait_for(r"chat <- hello from the host")
    host.wait_for(r"chat <- hello from the guest")


def test_natpmp(case, stun):
    router = NatPmp()
    host = case.host("--natpmp", router.at, seconds=5)
    host.wait_for(r"router: NAT-PMP: 127\.0\.0\.1 forwards port \d+")
    code_of(host)
    out = host.end()
    assert "router: mapping released" in out, out
    assert len(router.mapped) == 1 and router.released == router.mapped, (router.mapped, router.released)


def test_upnp(case, stun):
    router = Upnp()
    host = case.host("--ssdp", router.at, seconds=6)
    host.wait_for(r"router: UPnP: the router forwards port \d+")
    code_of(host)
    out = host.end()
    assert "router: mapping released" in out, out
    assert router.actions == ["AddPortMapping", "GetExternalIPAddress", "DeletePortMapping"], router.actions


def main():
    if not os.path.exists(PEER):
        print("FAIL: %s is not built" % PEER)
        return 1
    stun = serve(udp(), stun_answer)
    failed = 0
    with tempfile.TemporaryDirectory() as tmp:
        for test in (test_direct, test_lan_code, test_wrong_key, test_punch, test_relay, test_beacon, test_natpmp,
                     test_upnp):
            folder = os.path.join(tmp, test.__name__)
            os.mkdir(folder)
            case = Case(folder)
            try:
                test(case, stun)
                print("PASS %s" % test.__name__)
            except AssertionError as error:
                failed += 1
                print("FAIL %s: %s" % (test.__name__, error))
                for run in case.runs:
                    print("--- %s\n%s" % (os.path.basename(run.path), run.text()[-1500:]))
            finally:
                case.close()
    print("%d failed" % failed if failed else "all passed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
