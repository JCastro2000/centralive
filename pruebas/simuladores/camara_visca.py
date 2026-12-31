"""Cámara PTZ falsa: responde VISCA por UDP como una cámara real.

Uso: python -I camara_visca.py [--puerto 5678] [--sin-posicion] [--muda]
  --sin-posicion  no informa de su posición (hay cámaras así)
  --muda          recibe órdenes pero nunca contesta
"""
import argparse
import socket
import time

LIM_PAN, LIM_TILT = 2448, 1296


def nibbles(v):
    v &= 0xFFFF
    return bytes((v >> s) & 0xF for s in (12, 8, 4, 0))


def entero(b):
    v = 0
    for x in b:
        v = v << 4 | (x & 0xF)
    return v - 0x10000 if v & 0x8000 else v


class Camara:
    def __init__(self):
        self.pan = self.tilt = self.zoom = 0.0
        self.vp = self.vt = 0.0
        self.destino = None  # (pan, tilt, velocidad, cliente)
        self.memorias = {}
        self.t = time.monotonic()

    def avanzar(self):
        """Actualiza la posición; devuelve el cliente si terminó un movimiento."""
        ahora = time.monotonic()
        dt, self.t = ahora - self.t, ahora
        if not self.destino:
            self.pan = max(-LIM_PAN, min(LIM_PAN, self.pan + self.vp * dt))
            self.tilt = max(-LIM_TILT, min(LIM_TILT, self.tilt + self.vt * dt))
            return None
        dp, dt_, vel, cliente = self.destino
        paso = vel * dt
        for eje, meta in (("pan", dp), ("tilt", dt_)):
            v = getattr(self, eje)
            setattr(self, eje, meta if abs(meta - v) <= paso else v + (paso if meta > v else -paso))
        if (self.pan, self.tilt) == (dp, dt_):
            self.destino = None
            return cliente
        return None

    def orden(self, m, cliente):
        """Devuelve las respuestas a un mensaje VISCA."""
        ok = [b"\x90\x41\xff", b"\x90\x51\xff"]
        c = m[1:-1]
        if c[:3] == b"\x01\x06\x01" and len(c) == 7:
            self.destino = None
            self.vp = {1: -1, 2: 1}.get(c[5], 0) * c[3] * 30.0
            self.vt = {1: 1, 2: -1}.get(c[6], 0) * c[4] * 30.0
            return ok
        if c[:3] == b"\x01\x06\x02" and len(c) == 13:
            self.vp = self.vt = 0
            self.destino = (entero(c[5:9]), entero(c[9:13]), max(1, c[3]) * 30.0, cliente)
            return ok[:1]
        if c[:3] == b"\x01\x04\x3f" and len(c) == 5:
            if c[3] == 1:
                self.memorias[c[4]] = (round(self.pan), round(self.tilt))
                return ok
            if c[3] == 2 and c[4] in self.memorias:
                self.vp = self.vt = 0
                self.destino = (*self.memorias[c[4]], 400.0, cliente)
                return ok[:1]
        if c[:3] == b"\x01\x04\x07" and len(c) == 4:
            return ok
        if c[:3] == b"\x01\x04\x47" and len(c) == 7:
            self.zoom = entero(c[3:7])
            return ok
        if c == b"\x09\x00\x02":
            return [b"\x90\x50\x00\x01\x05\x00\x01\x00\x02\xff"]
        if c == b"\x09\x04\x47":
            return [b"\x90\x50" + nibbles(round(self.zoom)) + b"\xff"]
        if c == b"\x09\x06\x12":
            return [b"\x90\x50" + nibbles(round(self.pan)) + nibbles(round(self.tilt)) + b"\xff"]
        return [b"\x90\x60\x02\xff"]


def main():
    a = argparse.ArgumentParser()
    a.add_argument("--puerto", type=int, default=5678)
    a.add_argument("--sin-posicion", action="store_true")
    a.add_argument("--muda", action="store_true")
    a = a.parse_args()
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.bind(("127.0.0.1", a.puerto))
    s.settimeout(0.02)
    cam = Camara()
    print(f"Cámara simulada en 127.0.0.1:{a.puerto}", flush=True)
    while True:
        try:
            m, cliente = s.recvfrom(64)
        except (socket.timeout, ConnectionResetError):
            m = None
        fin = cam.avanzar()
        if fin and not a.muda:
            s.sendto(b"\x90\x51\xff", fin)
        if not m or len(m) < 4 or m[0] != 0x81 or m[-1] != 0xFF:
            continue
        r = cam.orden(m, cliente)
        if a.sin_posicion and m[1:-1] == b"\x09\x06\x12":
            r = [b"\x90\x60\x02\xff"]
        print(m.hex(" "), "| pan", round(cam.pan), "tilt", round(cam.tilt), flush=True)
        if not a.muda:
            for x in r:
                s.sendto(x, cliente)


if __name__ == "__main__":
    main()
