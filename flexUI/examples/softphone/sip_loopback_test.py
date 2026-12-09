"""Exercise Relay's registration and SIP MESSAGE flow over UDP loopback."""

import os
from pathlib import Path
import socket
import subprocess
import sys
import time


def parse(packet):
    head, body = packet.split(b"\r\n\r\n", 1)
    start, *lines = head.decode("ascii").split("\r\n")
    headers = {key.lower(): value.strip() for key, _, value in (line.partition(":") for line in lines)}
    if int(headers.get("content-length", "0")) != len(body):
        raise AssertionError("Incorrect SIP Content-Length")
    return start, headers, body


def respond(sock, peer, headers, status="200 OK", extra=()):
    to = headers["to"]
    if ";tag=" not in to:
        to += ";tag=loopback"
    lines = [f"SIP/2.0 {status}", f"Via: {headers['via']}", f"From: {headers['from']}",
             f"To: {to}", f"Call-ID: {headers['call-id']}", f"CSeq: {headers['cseq']}",
             *extra, "Content-Length: 0", "", ""]
    sock.sendto("\r\n".join(lines).encode("ascii"), peer)


def exercise(sock, process):
    port = sock.getsockname()[1]
    contact = None
    delivered = acknowledged = unregistered = False
    deadline = time.monotonic() + 20
    while time.monotonic() < deadline and process.poll() is None:
        try:
            packet, peer = sock.recvfrom(8192)
        except socket.timeout:
            continue
        start, headers, body = parse(packet)
        if start.startswith("REGISTER "):
            if "authorization" not in headers:
                respond(sock, peer, headers, "401 Unauthorized",
                        ('WWW-Authenticate: Digest realm="relay-test", nonce="register", algorithm=MD5',))
                continue
            assert 'username="relay-test"' in headers["authorization"]
            contact = headers["contact"].split("<", 1)[1].split(">", 1)[0]
            expires = headers.get("expires", "300")
            unregistered = unregistered or expires == "0" or "expires=0" in headers["contact"]
            respond(sock, peer, headers, extra=(f"Contact: <{contact}>;expires={0 if unregistered else 300}",))
        elif start.startswith("MESSAGE "):
            assert contact and start == "MESSAGE sip:1002@example.invalid SIP/2.0"
            assert headers["content-type"].lower() == "text/plain; charset=utf-8"
            assert body.decode("utf-8") == "SIP hello café"
            if "proxy-authorization" not in headers:
                respond(sock, peer, headers, "407 Proxy Authentication Required",
                        ('Proxy-Authenticate: Digest realm="relay-test", nonce="message", algorithm=MD5',))
                continue
            assert 'username="relay-test"' in headers["proxy-authorization"]
            respond(sock, peer, headers)
            if delivered:
                continue
            delivered = True
            reply = "SIP reply café".encode("utf-8")
            request = [f"MESSAGE {contact} SIP/2.0",
                       f"Via: SIP/2.0/UDP 127.0.0.1:{port};branch=z9hG4bK-relay-loopback",
                       "Max-Forwards: 70", "From: <sip:1002@example.invalid>;tag=loopback",
                       "To: <sip:1001@example.invalid>", "Call-ID: relay-loopback-message",
                       "CSeq: 1 MESSAGE", "Content-Type: text/plain; charset=UTF-8",
                       f"Content-Length: {len(reply)}", "", ""]
            sock.sendto("\r\n".join(request).encode("ascii") + reply, peer)
        elif headers.get("call-id") == "relay-loopback-message":
            assert start == "SIP/2.0 200 OK"
            acknowledged = True
    if not delivered or not acknowledged or not unregistered:
        raise AssertionError("SIP MESSAGE or REGISTER transaction did not complete")


def main():
    executable = Path(sys.argv[1]).resolve()
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind(("127.0.0.1", 0))
        sock.settimeout(0.15)
        env = dict(os.environ, RELAY_TEST_SIP_PORT=str(sock.getsockname()[1]))
        with subprocess.Popen([str(executable), "--smoke"], env=env) as process:
            try:
                exercise(sock, process)
                if process.wait(timeout=3):
                    raise AssertionError("Relay smoke test failed")
            finally:
                if process.poll() is None:
                    process.kill()
    print("REGISTER and authenticated UTF-8 SIP MESSAGE round trip passed")


if __name__ == "__main__":
    main()
