"""Local serial provisioning and authenticated BootRelay client."""
import argparse
import getpass
import hmac
import ipaddress
import os
from pathlib import Path
import socket
import time
import serial

PORT = 32137
STORE = Path(os.environ.get("LOCALAPPDATA", Path.home())) / "BootRelay" / "admin"


def pair(port, action="pair"):
    uart = serial.Serial(None, 115200, timeout=.5)
    uart.port = port
    uart.rts = uart.dtr = False
    with uart as dev:
        time.sleep(2)
        dev.reset_input_buffer()
        dev.write(b"INFO\n")
        info = dev.readline().split()
        if len(info) != 3 or info[0] != b"INFO" or len(info[1]) != 12:
            raise SystemExit("Controller not found")
        ident = info[1].decode()
        print(ident, info[2].decode())
        if action != "pair":
            cmd = b"KEY"
            if action == "setkey":
                value = getpass.getpass("New key: ").encode()
                if not 1 <= len(value) <= 64 or not all(33 <= b <= 126 for b in value):
                    raise SystemExit("Use 1-64 printable ASCII characters without spaces")
                cmd += b" " + value
            for i in range(0,len(cmd),12):
                dev.write(cmd[i:i+12])
                time.sleep(.03)
            dev.write(b"\n")
            result = dev.readline().split()
            if len(result)!=3 or result[:2]!=[b"KEY",info[1]]:
                raise SystemExit("Serial key command failed")
            if action=="setkey" and result[2]!=value:
                raise SystemExit("Key mismatch")
            STORE.mkdir(mode=0o700, parents=True, exist_ok=True)
            (STORE / ident).write_bytes(result[2])
            print(result[2].decode() if action=="key" else "Key updated")
            return
        ssid = input("2.4 GHz SSID: ").encode()
        pw = getpass.getpass("WiFi password: ").encode()
        if not 1 <= len(ssid) <= 32 or not 8 <= len(pw) <= 63:
            raise SystemExit("Check SSID/password length")
        STORE.mkdir(mode=0o700, parents=True, exist_ok=True)
        payload = f"WIFI {ssid.hex()} {pw.hex()}\n".encode()
        for i in range(0, len(payload), 12):
            dev.write(payload[i:i+12])
            time.sleep(.03)
        dev.timeout = 3
        for _ in range(10):
            result = dev.readline().split()
            if not result or result[0] in (b"PAIR", b"ERR", b"BUSY"):
                break

        if len(result) != 3 or result[:2] != [b"PAIR", info[1]]:
            raise SystemExit("Pairing failed")
        (STORE / ident).write_bytes(result[2])
        dev.timeout = .5
        end = time.monotonic() + 30
        while time.monotonic() < end:
            line = dev.readline()
            if line.startswith(b"IP "):
                print(line.decode().strip())
                return
        raise SystemExit("Saved, no IP received. Check SSID/password or retry discover.")


def discover():
    targets = {("0.0.0.0", "255.255.255.255")}
    try:
        import psutil
        for group in psutil.net_if_addrs().values():
            for addr in group:
                if addr.family == socket.AF_INET and addr.netmask and not addr.address.startswith(("127.", "169.254.")):
                    net = ipaddress.ip_network(f"{addr.address}/{addr.netmask}", strict=False)
                    targets.add((addr.address, str(net.broadcast_address)))
    except ImportError:
        pass
    found = set()
    import select
    from contextlib import ExitStack
    with ExitStack() as stack:
        sockets = {}
        for local, broadcast in targets:
            s = stack.enter_context(socket.socket(socket.AF_INET, socket.SOCK_DGRAM))
            try:
                s.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
                s.bind((local, 0))
                s.sendto(b"BRCTRL/2?", (broadcast, PORT))
                sockets[s] = broadcast
            except OSError:
                continue
        end = time.monotonic() + 2
        retry = time.monotonic() + .5
        while sockets and time.monotonic() < end:
            if time.monotonic() >= retry:
                retry += .5
                for s, broadcast in sockets.items():
                    try:
                        s.sendto(b"BRCTRL/2?", (broadcast, PORT))
                    except OSError:
                        continue
            for s in select.select(list(sockets), [], [], .15)[0]:
                try:
                    data, src = s.recvfrom(128)
                except OSError:
                    continue
                fields = data.decode("ascii", "ignore").split()
                if len(fields) == 3 and fields[0] == "BRCTRL/2" and valid(fields[1]):
                    found.add((fields[1], src[0], fields[2]))
    return found


def valid(ident):
    return len(ident) == 12 and all(c in "0123456789abcdef" for c in ident)


def control(ident, host, cmd):
    if not valid(ident):
        raise SystemExit("Invalid ID")
    key = (STORE / ident).read_bytes() if (STORE / ident).exists() else b"admin"
    def sign(body):
        return hmac.digest(key, body.encode(), "sha256").hex()
    with socket.create_connection((host, PORT), 6) as sock, sock.makefile("rb") as stream:
        def read():
            line = stream.readline(256)
            if not line.endswith(b"\n"):
                raise SystemExit("Lost connection. Check state before retrying.")
            return line.decode("ascii").strip().rsplit(" ", 1)
        challenge, mac = read()
        if not challenge.startswith(ident+" ") or not hmac.compare_digest(mac, sign(challenge)):
            raise SystemExit("Wrong device or pairing key")
        sock.sendall((cmd+" "+sign(challenge+" "+cmd)+"\n").encode())
        for expected in (["IDLE"] if cmd == "STATUS" else ["ACK "+cmd, "DONE "+cmd]):
            result, mac = read()
            if not hmac.compare_digest(mac, sign(challenge+" "+result)) or result != expected:
                raise SystemExit("Busy or invalid response")
            print(ident, host, result, flush=True)


def main():
    p = argparse.ArgumentParser()
    p.add_argument("action", choices=["key", "setkey", "pair", "discover", "status", "enter", "reset"])
    p.add_argument("target", nargs="?")
    p.add_argument("--ip")
    a = p.parse_args()
    if a.action in ("pair","key","setkey"):
        if not a.target:
            p.error("Specify COM port")
        return pair(a.target,a.action)
    if a.action == "discover":
        for item in sorted(discover()):
            print(*item)
        return
    if not a.target or not valid(a.target):
        p.error("Specify paired ID")
    if not a.ip:
        ips = {ip for ident, ip, model in discover() if ident == a.target}
        if len(ips) != 1:
            p.error("No unique device. Check LAN or specify --ip")
        a.ip = ips.pop()
    control(a.target, a.ip, a.action.upper())


if __name__ == "__main__":
    main()
