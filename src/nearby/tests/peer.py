#!/usr/bin/env python3
"""A LocalSend peer for Nearby Share's tests, behaving like the LocalSend 1.18+
apps: its own RSA key and self-signed certificate, the fingerprint as the
SHA-256 of it in upper-case hex, its certificate shown as a client
certificate, uploads sent chunked, and a server that asks for the other
side's certificate.

Used by run-tests.sh; not installed. Standard library + cryptography only.
"""
import hashlib, http.client, json, os, socket, ssl, struct, sys, threading, time, uuid
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlparse, parse_qs, urlencode

from cryptography import x509
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import rsa
from cryptography.x509.oid import NameOID
import datetime

GROUP, PORT = "224.0.0.167", 53317


def make_cert(dirname, reuse=False):
    os.makedirs(dirname, exist_ok=True)
    kp, cp = os.path.join(dirname, "key.pem"), os.path.join(dirname, "cert.pem")
    if reuse and os.path.exists(kp) and os.path.exists(cp):
        # The same device as last time (a phone keeps its key)
        cert = x509.load_pem_x509_certificate(open(cp, "rb").read())
        return kp, cp, hashlib.sha256(cert.public_bytes(serialization.Encoding.DER)).hexdigest().upper()
    key = rsa.generate_private_key(public_exponent=65537, key_size=2048)
    name = x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, "LocalSend User")])
    now = datetime.datetime.now(datetime.timezone.utc)
    cert = (x509.CertificateBuilder().subject_name(name).issuer_name(name).public_key(key.public_key())
            .serial_number(x509.random_serial_number()).not_valid_before(now - datetime.timedelta(days=1))
            .not_valid_after(now + datetime.timedelta(days=3650)).sign(key, hashes.SHA256()))
    with open(kp, "wb") as f:
        f.write(key.private_bytes(serialization.Encoding.PEM, serialization.PrivateFormat.PKCS8, serialization.NoEncryption()))
    with open(cp, "wb") as f:
        f.write(cert.public_bytes(serialization.Encoding.PEM))
    fp = hashlib.sha256(cert.public_bytes(serialization.Encoding.DER)).hexdigest().upper()
    return kp, cp, fp


class Peer:
    def __init__(self, dirname, alias="Sam’s phone", port=53418, model="Samsung", dtype="mobile", reuse=False):
        self.dir = dirname
        self.key, self.cert, self.fingerprint = make_cert(os.path.join(dirname, "key"), reuse)
        self.alias, self.port, self.model, self.dtype = alias, port, model, dtype
        self.received = []            # (fileName, bytes)
        self.registered = []          # infos that registered with us
        self.prepare_answer = "accept"  # accept | decline | text
        self.client_fps = []          # fingerprints shown by clients that connected
        self.inbox = os.path.join(dirname, "inbox")
        os.makedirs(self.inbox, exist_ok=True)

    def info(self, announce=None, with_port=True):
        i = {"alias": self.alias, "version": "2.2", "deviceModel": self.model, "deviceType": self.dtype,
             "fingerprint": self.fingerprint, "download": False}
        if with_port:
            i.update({"port": self.port, "protocol": "https"})
        if announce is not None:
            i["announce"] = announce
        return i

    # ---- the peer's own server (as a LocalSend app runs one)
    def serve(self):
        peer = self

        class Handler(BaseHTTPRequestHandler):
            protocol_version = "HTTP/1.1"

            def log_message(self, *a):
                pass

            def _json(self, status, obj=None):
                body = json.dumps(obj).encode() if obj is not None else b""
                self.send_response(status)
                if body:
                    self.send_header("Content-Type", "application/json")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)

            def _body(self):
                if self.headers.get("Transfer-Encoding", "").lower() == "chunked":
                    out = b""
                    while True:
                        size = int(self.rfile.readline().split(b";")[0].strip(), 16)
                        if size == 0:
                            self.rfile.readline()
                            return out
                        out += self.rfile.read(size)
                        self.rfile.readline()
                n = int(self.headers.get("Content-Length", "0"))
                return self.rfile.read(n)

            def do_POST(self):
                der = self.connection.getpeercert(binary_form=True)
                client_fp = hashlib.sha256(der).hexdigest().upper() if der else ""
                peer.client_fps.append(client_fp)
                u = urlparse(self.path)
                q = {k: v[0] for k, v in parse_qs(u.query).items()}
                body = self._body()
                if u.path == "/api/localsend/v2/register":
                    info = json.loads(body)
                    if client_fp and client_fp != info.get("fingerprint", "").upper():
                        return self._json(403, {"message": "Fingerprint does not match the client certificate"})
                    peer.registered.append(info)
                    return self._json(200, peer.info(with_port=False))
                if u.path == "/api/localsend/v2/prepare-upload":
                    req = json.loads(body)
                    if client_fp != req["info"]["fingerprint"].upper():
                        return self._json(403, {"message": "Fingerprint does not match the client certificate"})
                    files = req["files"]
                    peer.last_prepare = req
                    if peer.prepare_answer == "decline":
                        return self._json(403, {"message": "Rejected"})
                    if len(files) == 1 and list(files.values())[0].get("preview"):
                        peer.received.append(("message", list(files.values())[0]["preview"].encode()))
                        return self._json(204)
                    peer.session = str(uuid.uuid4())
                    peer.tokens = {fid: uuid.uuid4().hex for fid in files}
                    peer.names = {fid: f["fileName"] for fid, f in files.items()}
                    return self._json(200, {"sessionId": peer.session, "files": peer.tokens})
                if u.path == "/api/localsend/v2/upload":
                    if q.get("sessionId") != getattr(peer, "session", None) or peer.tokens.get(q.get("fileId")) != q.get("token"):
                        return self._json(403, {"message": "Invalid token"})
                    peer.received.append((peer.names[q["fileId"]], body))
                    return self._json(200)
                if u.path == "/api/localsend/v2/cancel":
                    peer.session = None
                    return self._json(200)
                return self._json(404, {"message": "Not found"})

        ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        ctx.load_cert_chain(self.cert, self.key)
        # Ask for the client's certificate, any self-signed one (as LocalSend's verifier)
        ctx.verify_mode = ssl.CERT_OPTIONAL
        ctx.load_verify_locations(cafile=os.environ.get("NEARBY_CERT"))
        httpd = ThreadingHTTPServer(("0.0.0.0", self.port), Handler)
        httpd.socket = ctx.wrap_socket(httpd.socket, server_side=True)
        threading.Thread(target=httpd.serve_forever, daemon=True).start()
        self.httpd = httpd

    # ---- talking to Nearby Share
    def announce(self):
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM, socket.IPPROTO_UDP)
        s.setsockopt(socket.IPPROTO_IP, socket.IP_MULTICAST_TTL, 1)
        s.setsockopt(socket.IPPROTO_IP, socket.IP_MULTICAST_LOOP, 1)
        s.sendto(json.dumps(self.info(announce=True)).encode(), (GROUP, PORT))
        s.close()

    def connect(self, host="127.0.0.1", port=PORT, client_cert=True):
        ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
        ctx.check_hostname = False
        ctx.verify_mode = ssl.CERT_NONE
        if client_cert:
            ctx.load_cert_chain(self.cert, self.key)
        c = http.client.HTTPSConnection(host, port, context=ctx, timeout=90)
        c.connect()
        self.server_fp = hashlib.sha256(c.sock.getpeercert(binary_form=True)).hexdigest().upper()
        return c

    def request(self, method, path, body=None, query=None, client_cert=True, chunked=False, conn=None, host="127.0.0.1"):
        c = conn or self.connect(host=host, client_cert=client_cert)
        url = path + ("?" + urlencode(query) if query else "")
        if chunked:
            c.putrequest(method, url)
            c.putheader("Transfer-Encoding", "chunked")
            c.putheader("Content-Type", "application/octet-stream")
            c.endheaders()
            for i in range(0, len(body), 7000):
                part = body[i:i + 7000]
                c.send(b"%x\r\n" % len(part) + part + b"\r\n")
            c.send(b"0\r\n\r\n")
        else:
            data = json.dumps(body).encode() if isinstance(body, (dict, list)) else (body or b"")
            c.request(method, url, body=data, headers={"Content-Type": "application/json"})
        r = c.getresponse()
        raw = r.read()
        try:
            obj = json.loads(raw) if raw else None
        except ValueError:
            obj = raw
        return r.status, obj, c

    def offer(self, name, data, sha=True, ftype="application/octet-stream"):
        fid = str(uuid.uuid4())
        f = {"id": fid, "fileName": name, "size": len(data), "fileType": ftype}
        if sha:
            f["sha256"] = hashlib.sha256(data).hexdigest()
        return fid, f
