# /// script
# dependencies = []
# ///
"""Try the connection to a Mac without starting the artwork.

    uv run Tests/logic_link.py MacBook.local     connect and play four soft chords
"""
import random, select, socket, struct, sys, time

host, _, port = sys.argv[1].partition(":")
port = int(port or 5004)
try:
    address = socket.getaddrinfo(host, port, socket.AF_INET, socket.SOCK_DGRAM)[0][4][0]
except OSError:
    sys.exit(f"Could not find a computer called {host}.\n"
             "On the Mac, open System Settings, Wi-Fi or Network, Details, and use the IP address, such as 192.168.1.20.")
print(f"Found {host} at {address}. Asking to connect...")

control, data = (socket.socket(socket.AF_INET, socket.SOCK_DGRAM) for _ in range(2))
for s in (control, data):
    s.bind(("", 0))
token, me, start = random.getrandbits(32), random.getrandbits(32) | 1, time.perf_counter()
ticks = lambda: int((time.perf_counter() - start) * 10000)


def hear(s, wait):
    """The next message on a socket, or nothing. Windows reports a closed port as a reset."""
    if select.select([s], [], [], wait)[0]:
        try:
            return s.recvfrom(1500)[0]
        except ConnectionResetError:
            time.sleep(.2)
    return b""


def invite(s, to):
    for _ in range(5):
        s.sendto(b"\xff\xffIN" + struct.pack(">III", 2, token, me) + b"Oceanic Memory test\0", (address, to))
        end = time.time() + 1
        while time.time() < end:
            got = hear(s, end - time.time() if end > time.time() else 0)
            if got[2:4] == b"OK":
                return got[16:].split(b"\0")[0].decode(errors="replace")
            if got[2:4] == b"NO":
                sys.exit('The Mac said no. In its MIDI Network Setup window, set "Who may connect to me" to Anyone.')
    return None


name = invite(control, port)
if name is None or invite(data, port + 1) is None:
    sys.exit("The Mac did not answer. Check that:\n"
             "  - the session is ticked on the left of MIDI Network Setup\n"
             f"  - its Port says {port} (if not, add it here, like {host}:5006)\n"
             "  - both computers are on the same network, and neither is on a guest network or VPN")
print(f"Connected to the session \"{name}\".")


def sync(seconds):
    """Wait, answering the clock messages that keep the session open."""
    end, following = time.time() + seconds, time.time()
    while time.time() < end:
        if time.time() >= following:
            data.sendto(b"\xff\xffCK" + struct.pack(">IBxxxQQQ", me, 0, ticks(), 0, 0), (address, port + 1))
            following += 1.5
        got = hear(data, max(0, min(end, following) - time.time()))
        if got[2:4] == b"CK" and len(got) >= 36:
            count, t1, t2 = got[8], *struct.unpack(">QQ", got[12:28])
            if count == 0:
                data.sendto(b"\xff\xffCK" + struct.pack(">IBxxxQQQ", me, 1, t1, ticks(), 0), (address, port + 1))
            if count == 1:
                data.sendto(b"\xff\xffCK" + struct.pack(">IBxxxQQQ", me, 2, t1, t2, ticks()), (address, port + 1))


number = 0


def send(*message):
    global number
    number += 1
    data.sendto(struct.pack(">BBHII", 0x80, 0x61, number, ticks() & 0xFFFFFFFF, me) + bytes([len(message), *message]), (address, port + 1))


sync(2)
print("Playing four soft chords. You should hear them from Logic.")
for chord in ((41, 57, 60, 69), (40, 55, 60, 67), (38, 57, 62, 65), (41, 57, 60, 65)):
    send(0xB0, 64, 127)
    for note in chord:
        send(0x90, note, 48)
        sync(.08)
    sync(2.3)
    for note in chord:
        send(0x80, note, 0)
    send(0xB0, 64, 0)
    sync(.1)
send(0xB0, 123, 0)
control.sendto(b"\xff\xffBY" + struct.pack(">III", 2, token, me), (address, port))
print("Done. If you heard nothing, click the piano track in Logic so it is selected, and try again.")
