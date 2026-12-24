"""Receive-only classic SocketCAN monitoring, independent of Candinista."""
import re
import secrets
import socket
import struct
import threading
import time

FRAME = struct.Struct("=IB3x8s")
EFF, RTR, ERR, ID_MASK = 0x80000000, 0x40000000, 0x20000000, 0x1fffffff
MAX_IDS = 4096
LEASE_SECONDS = 10


class LiveCAN:
    def __init__(self, socket_factory=None, clock=time.monotonic):
        self.socket_factory = socket_factory or (
            lambda: socket.socket(socket.AF_CAN, socket.SOCK_RAW, socket.CAN_RAW))
        self.clock = clock
        self.lock = threading.Lock()
        self.session = None

    def start(self, interface, mux):
        if not isinstance(interface, str) or not re.fullmatch(r"[A-Za-z0-9_.-]{1,15}", interface):
            raise ValueError("Invalid CAN interface")
        if not isinstance(mux, list) or len(mux) > 1024:
            raise ValueError("Invalid multiplexing rules")
        rules = {}
        for rule in mux:
            if not isinstance(rule, list) or len(rule) != 3:
                raise ValueError("Invalid multiplexing rule")
            can_id, offset, value = rule
            if (any(type(n) is not int for n in rule) or not 0 <= can_id <= ID_MASK
                    or not 0 <= offset < 8 or not 0 <= value <= 255):
                raise ValueError("Invalid multiplexing rule")
            rules.setdefault(can_id, set()).add((offset, value))
        with self.lock:
            if self.session and not self.session["stop"].is_set():
                raise RuntimeError("A monitor is already running; stop it or wait for its lease to expire")
            sock = self.socket_factory()
            try:
                sock.bind((interface,))
                sock.settimeout(0.25)
            except BaseException:
                sock.close()
                raise
            now = self.clock()
            session = dict(token=secrets.token_urlsafe(18), interface=interface,
                           rules=rules, frames={}, mux={}, previous={}, mux_previous={},
                           started_at=now, previous_at=now, touched=now, stop=threading.Event(),
                           error=None, ignored=0, overflow=0, sock=sock)
            self.session = session
            thread = threading.Thread(target=self._receive, args=(session,), daemon=True)
            session["thread"] = thread
            thread.start()
            return {"token": session["token"], "interface": interface}

    def _receive(self, s):
        sock = s["sock"]
        try:
            while not s["stop"].is_set():
                with self.lock:
                    if self.clock() - s["touched"] > LEASE_SECONDS:
                        s["stop"].set()
                        break
                try:
                    raw = sock.recv(FRAME.size)
                except socket.timeout:
                    continue
                if not raw:
                    raise OSError("CAN socket closed")
                self._ingest(s, raw)
        except OSError as exc:
            with self.lock:
                s["error"] = str(exc)
        finally:
            sock.close()
            s["stop"].set()

    def _ingest(self, s, raw):
        with self.lock:
            if len(raw) != FRAME.size:
                s["ignored"] += 1
                return
            can_id, length, payload = FRAME.unpack(raw)
            if can_id & (RTR | ERR) or length > 8:
                s["ignored"] += 1
                return
            extended = bool(can_id & EFF)
            can_id &= ID_MASK if extended else 0x7ff
            key = (can_id, extended)
            if key not in s["frames"] and len(s["frames"]) >= MAX_IDS:
                s["overflow"] += 1
                return
            now = self.clock()
            previous = s["frames"].get(key)
            b = list(payload[:length])
            # Each byte stores [samples, min, max, changes, varying mask, last].
            # A missing byte (shorter DLC) is not a sample or a zero. Compare
            # the next occurrence against the last observed value at that offset.
            stats = previous["byte_stats"] if previous else []
            for i, value in enumerate(b):
                if i == len(stats):
                    stats.append([1, value, value, 0, 0, value])
                else:
                    st = stats[i]
                    st[0] += 1
                    if value < st[1]:
                        st[1] = value
                    if value > st[2]:
                        st[2] = value
                    if value != st[5]:
                        st[3] += 1
                        st[4] |= value ^ st[5]
                        st[5] = value
            s["frames"][key] = dict(id=can_id, extended=extended, bytes=b,
                                   count=(previous["count"] if previous else 0) + 1,
                                   at=now, byte_stats=stats)
            for offset, value in s["rules"].get(can_id, ()):
                if offset < length and b[offset] == value:
                    mux_key = (can_id, extended, offset, value)
                    previous_mux = s["mux"].get(mux_key)
                    s["mux"][mux_key] = dict(
                        id=can_id, extended=extended, offset=offset, value=value,
                        bytes=b, count=(previous_mux["count"] if previous_mux else 0) + 1,
                        at=now)

    def _get(self, token):
        s = self.session
        if not isinstance(token, str) or not s or not secrets.compare_digest(token, s["token"]):
            raise RuntimeError("Live CAN session expired or not found")
        return s

    def snapshot(self, token):
        with self.lock:
            s = self._get(token)
            if s["stop"].is_set():
                raise RuntimeError(s["error"] or "Live CAN session stopped or expired")
            now = self.clock()
            s["touched"] = now
            interval = max(now - s["previous_at"], 0.001)
            frames = []
            for key, entry in s["frames"].items():
                row = {k: v for k, v in entry.items() if k != "at"}
                # Freeze compact public statistics under the lock. The receive
                # thread can update its private arrays as soon as we return.
                row["byte_stats"] = [st[:5] for st in entry["byte_stats"]]
                row["age_ms"] = max(0, (now - entry["at"]) * 1000)
                row["hz"] = (entry["count"] - s["previous"].get(key, 0)) / interval
                frames.append(row)
            s["previous"] = {key: v["count"] for key, v in s["frames"].items()}
            s["previous_at"] = now
            mux = []
            for key, entry in s["mux"].items():
                row = {k: v for k, v in entry.items() if k != "at"}
                row["age_ms"] = max(0, (now - entry["at"]) * 1000)
                row["hz"] = (entry["count"] - s["mux_previous"].get(key, 0)) / interval
                mux.append(row)
            s["mux_previous"] = {key: v["count"] for key, v in s["mux"].items()}
            return dict(interface=s["interface"], frames=frames, mux=mux,
                        elapsed_ms=max(0, (now - s["started_at"]) * 1000),
                        ignored=s["ignored"], overflow=s["overflow"])

    def stop(self, token):
        with self.lock:
            s = self._get(token)
            s["stop"].set()
        s["thread"].join(timeout=0.6)
        return {"stopped": True}
