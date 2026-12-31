"""Convierte una exportación de canciones de Holyrics (.mufl) a JSON.

Uso: python -I convertir_himnario.py entrada.mufl salida.json [correcciones.json]

El .mufl es una lista Java serializada. Aquí solo se leen los datos; no se
instancia ninguna clase del archivo.
"""
import json
import re
import struct
import sys


class Lector:
    def __init__(self, datos):
        self.d, self.p, self.refs = datos, 0, []

    def leer(self, fmt):
        v = struct.unpack_from(">" + fmt, self.d, self.p)[0]
        self.p += struct.calcsize(">" + fmt)
        return v

    def utf(self, largo=None):
        n = self.leer("H") if largo is None else largo
        b = self.d[self.p:self.p + n]
        if len(b) != n:
            raise ValueError("archivo truncado")
        self.p += n
        # UTF-8 modificado de Java
        s = b.replace(b"\xc0\x80", b"\0").decode("utf-8", "surrogatepass")
        return s.encode("utf-16", "surrogatepass").decode("utf-16")

    def ref(self, v):
        self.refs.append(v)
        return v

    def clase(self):
        t = self.leer("B")
        if t == 0x70:
            return None
        if t == 0x71:
            return self.refs[self.leer("I") - 0x7E0000]
        if t != 0x72:
            raise ValueError(f"clase no reconocida: {t:#x} en {self.p}")
        c = {"nombre": self.utf()}
        self.p += 8
        self.ref(c)
        c["flags"] = self.leer("B")
        c["campos"] = []
        for _ in range(self.leer("H")):
            tipo, nombre = chr(self.leer("B")), self.utf()
            if tipo in "L[":
                self.objeto()
            c["campos"].append((tipo, nombre))
        while self.d[self.p] != 0x78:
            self.objeto()
        self.p += 1
        c["padre"] = self.clase()
        return c

    def valor(self, tipo):
        if tipo in "L[":
            return self.objeto()
        return self.leer({"B": "b", "C": "H", "D": "d", "F": "f", "I": "i",
                          "J": "q", "S": "h", "Z": "?"}[tipo])

    def objeto(self):
        t = self.leer("B")
        if t == 0x70:
            return None
        if t == 0x71:
            return self.refs[self.leer("I") - 0x7E0000]
        if t == 0x74:
            return self.ref(self.utf())
        if t == 0x7C:
            return self.ref(self.utf(self.leer("Q")))
        if t == 0x77:
            n = self.leer("B")
            self.p += n
            return None
        if t == 0x75:
            c = self.clase()
            a = self.ref([])
            a.extend(self.valor(c["nombre"][1]) for _ in range(self.leer("i")))
            return a
        if t == 0x73:
            c = self.clase()
            o = self.ref({"_clase": c["nombre"]})
            cadena = []
            while c:
                cadena.insert(0, c)
                c = c["padre"]
            for c in cadena:
                for tipo, nombre in c["campos"]:
                    o[nombre] = self.valor(tipo)
                if c["flags"] & 1:  # datos extra (elementos de listas)
                    extra = o.setdefault("_datos", [])
                    while self.d[self.p] != 0x78:
                        bloque = self.d[self.p] == 0x77
                        v = self.objeto()
                        if not bloque:
                            extra.append(v)
                    self.p += 1
            return o
        raise ValueError(f"dato no reconocido: {t:#x} en {self.p}")


def convertir(datos):
    lector = Lector(datos)
    if lector.leer("I") != 0xACED0005:
        raise ValueError("no es una exportación .mufl válida")
    lista = lector.objeto()
    if lector.p != len(datos):
        raise ValueError("quedaron datos sin leer")
    himnos = []
    for m in lista["_datos"]:
        titulo = (m["title"] or "").strip()
        n = re.match(r"(\d+)[\s.\-]*(.*)", titulo, re.S)
        letra = (m["lyrics"] or "").replace("\r\n", "\n").strip()
        himnos.append({
            "numero": int(n[1]) if n else None,
            "titulo": n[2].strip() if n else titulo,
            "autor": m["author"] or m["artist"] or "",
            "diapositivas": [e.strip() for e in re.split(r"\n\s*\n", letra) if e.strip()],
        })
    himnos.sort(key=lambda h: (h["numero"] is None, h["numero"] or 0))
    return himnos


def corregir(himnos, c):
    """Aplica las correcciones; falla si alguna ya no coincide con el texto."""
    for r in c["renumerar"]:
        h, = [h for h in himnos if (h["numero"], h["titulo"]) == (r["de"], r["titulo"])]
        h["numero"] = r["a"]
    por_numero = {h["numero"]: h for h in himnos}
    if len(por_numero) != len(himnos):
        raise ValueError("hay números repetidos")
    for t in c["textos"]:
        h = por_numero[t["numero"]]
        todo = "\n\n".join([h["titulo"], *h["diapositivas"]])
        # un corte de línea del original puede caer entre dos diapositivas
        patron = re.escape(t["antes"]).replace("\\\n", r"[ ]*(\n+)")
        def cambio(m, d=t["despues"]):
            return d.replace("\n", m[1]) if m.groups() else d
        todo, veces = re.subn(patron, cambio, todo)
        if not veces:
            raise ValueError(f"no coincide: {t}")
        h["titulo"], *h["diapositivas"] = todo.split("\n\n")
    for n in c["dividir_cada_2_lineas"]:
        h = por_numero[n]
        h["diapositivas"] = ["\n".join(l[i:i + 2]) for d in h["diapositivas"]
                             for l in [d.split("\n")] for i in range(0, len(l), 2)]
    himnos.sort(key=lambda h: h["numero"])


if __name__ == "__main__":
    if len(sys.argv) not in (3, 4):
        sys.exit(__doc__)
    with open(sys.argv[1], "rb") as f:
        resultado = convertir(f.read())
    if len(sys.argv) == 4:
        with open(sys.argv[3], encoding="utf-8") as f:
            corregir(resultado, json.load(f))
    with open(sys.argv[2], "w", encoding="utf-8", newline="\n") as f:
        json.dump(resultado, f, ensure_ascii=False, indent=1)
    print(f"{len(resultado)} himnos")
