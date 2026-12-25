"""Tiny RESP2 client + server harness shared by the integration tests (stdlib only)."""
import os, signal, socket, subprocess, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BIN = os.environ.get("REDBLOOD_BIN", os.path.join(ROOT, "redblood"))


class ReplyError(Exception):
    pass


def enc(*args):
    out = [b"*%d\r\n" % len(args)]
    for a in args:
        b = a if isinstance(a, bytes) else str(a).encode()
        out.append(b"$%d\r\n" % len(b) + b + b"\r\n")
    return b"".join(out)


class Client:
    def __init__(self, port, timeout=10.0):
        self.s = socket.create_connection(("127.0.0.1", port), timeout=timeout)
        self.s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        self.buf = bytearray()
        self.pos = 0

    def _fill(self):
        if self.pos > 1 << 20:
            del self.buf[:self.pos]
            self.pos = 0
        c = self.s.recv(1 << 18)
        if not c:
            raise EOFError("server closed the connection")
        self.buf += c

    def _line(self):
        while True:
            i = self.buf.find(b"\r\n", self.pos)
            if i >= 0:
                out = bytes(self.buf[self.pos:i])
                self.pos = i + 2
                return out
            self._fill()

    def read(self):
        ln = self._line()
        t, body = ln[:1], ln[1:]
        if t == b"+":
            return body.decode()
        if t == b"-":
            return ReplyError(body.decode())
        if t == b":":
            return int(body)
        if t == b"$":
            n = int(body)
            if n < 0:
                return None
            while len(self.buf) - self.pos < n + 2:
                self._fill()
            out = bytes(self.buf[self.pos:self.pos + n])
            assert self.buf[self.pos + n:self.pos + n + 2] == b"\r\n"
            self.pos += n + 2
            return out
        if t == b"*":
            n = int(body)
            return None if n < 0 else [self.read() for _ in range(n)]
        raise RuntimeError(f"bad reply line {ln!r}")

    def pipe(self, cmds):
        self.s.sendall(b"".join(enc(*c) for c in cmds))
        return [self.read() for _ in cmds]

    def __call__(self, *cmd):
        r = self.pipe([cmd])[0]
        if isinstance(r, ReplyError):
            raise r
        return r

    def close(self):
        self.s.close()


def free_port():
    s = socket.socket()
    s.bind(("127.0.0.1", 0))
    p = s.getsockname()[1]
    s.close()
    return p


class Server:
    def __init__(self, *args, binary=None, preexec_fn=None):
        self.port = free_port()
        self.p = subprocess.Popen([binary or BIN, "--port", str(self.port), *map(str, args)],
                                  stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                                  preexec_fn=preexec_fn)
        for _ in range(200):
            if self.p.poll() is not None:
                raise RuntimeError(f"server exited early with {self.p.returncode}")
            try:
                socket.create_connection(("127.0.0.1", self.port), timeout=0.2).close()
                return
            except OSError:
                time.sleep(0.02)
        raise RuntimeError("server did not start")

    def client(self, **kw):
        return Client(self.port, **kw)

    def rss_mib(self):
        o = subprocess.run(["ps", "-o", "rss=", "-p", str(self.p.pid)], capture_output=True, text=True).stdout.strip()
        return int(o or 0) / 1024

    def alive(self):
        return self.p.poll() is None

    def stop(self, sig=signal.SIGTERM):
        if self.p.poll() is None:
            self.p.send_signal(sig)
            try:
                self.p.wait(15)
            except subprocess.TimeoutExpired:
                self.p.kill()
                self.p.wait()
                raise RuntimeError("server did not shut down in 15s")

    def __enter__(self):
        return self

    def __exit__(self, *_):
        if self.p.poll() is None:
            self.p.kill()
            self.p.wait()
