#!/usr/bin/env python3
# steamjs.py JS: evaluates JS in the Steam client's SharedJSContext (CEF remote debugging on 127.0.0.1:8080, which
# Decky Loader turns on) and prints the result as JSON. Runs ON the Deck (tools/deck.sh copies it to /tmp). Stdlib only:
# the Deck's python has no websocket module.
import base64, json, os, socket, struct, sys, urllib.request

def evaluate(js):
    targets = json.load(urllib.request.urlopen("http://127.0.0.1:8080/json", timeout=5))
    url = next(t["webSocketDebuggerUrl"] for t in targets if t["title"] == "SharedJSContext")
    s = socket.create_connection(("127.0.0.1", 8080), timeout=30)
    s.sendall(("GET %s HTTP/1.1\r\nHost: 127.0.0.1:8080\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
               "Sec-WebSocket-Key: %s\r\nSec-WebSocket-Version: 13\r\n\r\n"
               % (url.split(":8080", 1)[1], base64.b64encode(os.urandom(16)).decode())).encode())
    f = s.makefile("rb")
    if b" 101 " not in f.readline(): sys.exit("steamjs: websocket upgrade refused")
    while f.readline() not in (b"\r\n", b""): pass
    msg = json.dumps({"id": 1, "method": "Runtime.evaluate",
                      "params": {"expression": js, "awaitPromise": True, "returnByValue": True}}).encode()
    n = len(msg)
    head = bytes([0x81]) + (bytes([0x80 | n]) if n < 126 else bytes([0xfe]) + struct.pack(">H", n) if n < 65536
                            else bytes([0xff]) + struct.pack(">Q", n))
    mask = os.urandom(4)
    s.sendall(head + mask + bytes(b ^ mask[i % 4] for i, b in enumerate(msg)))
    data = b""
    while True:  # (frames until the text message with our id is complete)
        b0, b1 = f.read(2)
        n = b1 & 0x7f
        if n == 126: n = struct.unpack(">H", f.read(2))[0]
        elif n == 127: n = struct.unpack(">Q", f.read(8))[0]
        data += f.read(n)
        if b0 & 0x80:
            r = json.loads(data) if data[:1] == b"{" else {}
            data = b""
            if r.get("id") == 1: return r["result"]

if __name__ == "__main__":
    r = evaluate(sys.argv[1])
    if "exceptionDetails" in r: sys.exit("steamjs: " + json.dumps(r["exceptionDetails"])[:2000])
    print(json.dumps(r["result"].get("value")))
