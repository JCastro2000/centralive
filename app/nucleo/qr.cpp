#include "qr.h"

#include <algorithm>
#include <cstdlib>

namespace {

// Por versión (1 a 10), con corrección M: palabras en total, de corrección por bloque y
// bloques (ISO/IEC 18004).
struct Version {
	int total, correccion, bloques;
};
constexpr Version versiones[] = {{26, 10, 1},  {44, 16, 1},  {70, 26, 1},  {100, 18, 2}, {134, 24, 2},
								 {172, 16, 4}, {196, 18, 4}, {242, 22, 4}, {292, 22, 5}, {346, 26, 5}};
// Las posiciones de los patrones de alineación; 0 es que no hay más.
constexpr int alineacion[][3] = {{0, 0, 0},   {6, 18, 0},  {6, 22, 0},  {6, 26, 0},  {6, 30, 0},
								 {6, 34, 0},  {6, 22, 38}, {6, 24, 42}, {6, 26, 46}, {6, 28, 50}};

// Producto en GF(256) con el polinomio x^8+x^4+x^3+x^2+1.
quint8 producto(quint8 a, quint8 b)
{
	int r = 0;
	for (int i = 7; i >= 0; --i) {
		r = (r << 1) ^ ((r >> 7) * 0x11D);
		r ^= ((b >> i) & 1) * a;
	}
	return quint8(r);
}

struct Rejilla {
	int lado;
	QList<bool> oscuros;
	// Los módulos de los patrones fijos: no llevan datos ni máscara.
	QList<bool> fijos;

	explicit Rejilla(int n) : lado(n), oscuros(n * n, false), fijos(n * n, false) {}
	bool en(int x, int y) const { return oscuros.at(y * lado + x); }
	void fijar(int x, int y, bool oscuro)
	{
		if (x < 0 || y < 0 || x >= lado || y >= lado)
			return;
		oscuros[y * lado + x] = oscuro;
		fijos[y * lado + x] = true;
	}
};

// Los quince bits del formato: corrección M (00) y la máscara, con su corrección.
void ponerFormato(Rejilla &r, int mascara)
{
	const int datos = mascara;
	int resto = datos;
	for (int i = 0; i < 10; ++i)
		resto = (resto << 1) ^ ((resto >> 9) * 0x537);
	const int bits = ((datos << 10) | resto) ^ 0x5412;
	const auto bit = [bits](int i) { return ((bits >> i) & 1) != 0; };
	for (int i = 0; i <= 5; ++i)
		r.fijar(8, i, bit(i));
	r.fijar(8, 7, bit(6));
	r.fijar(8, 8, bit(7));
	r.fijar(7, 8, bit(8));
	for (int i = 9; i < 15; ++i)
		r.fijar(14 - i, 8, bit(i));
	for (int i = 0; i < 8; ++i)
		r.fijar(r.lado - 1 - i, 8, bit(i));
	for (int i = 8; i < 15; ++i)
		r.fijar(8, r.lado - 15 + i, bit(i));
	r.fijar(8, r.lado - 8, true);
}

void patronesFijos(Rejilla &r, int version)
{
	const int n = r.lado;
	for (int i = 0; i < n; ++i) {
		r.fijar(6, i, i % 2 == 0);
		r.fijar(i, 6, i % 2 == 0);
	}
	const auto buscador = [&r](int cx, int cy) {
		for (int dy = -4; dy <= 4; ++dy)
			for (int dx = -4; dx <= 4; ++dx) {
				const int d = std::max(std::abs(dx), std::abs(dy));
				r.fijar(cx + dx, cy + dy, d != 2 && d != 4);
			}
	};
	buscador(3, 3);
	buscador(n - 4, 3);
	buscador(3, n - 4);
	const int *p = alineacion[version - 1];
	const int cuantas = p[2] ? 3 : p[1] ? 2 : 0;
	for (int i = 0; i < cuantas; ++i)
		for (int j = 0; j < cuantas; ++j) {
			// Las tres esquinas que ya ocupan los buscadores.
			if ((i == 0 && j == 0) || (i == 0 && j == cuantas - 1) || (i == cuantas - 1 && j == 0))
				continue;
			for (int dy = -2; dy <= 2; ++dy)
				for (int dx = -2; dx <= 2; ++dx)
					r.fijar(p[i] + dx, p[j] + dy, std::max(std::abs(dx), std::abs(dy)) != 1);
		}
	ponerFormato(r, 0); // Reserva el sitio.
	if (version >= 7) {
		int resto = version;
		for (int i = 0; i < 12; ++i)
			resto = (resto << 1) ^ ((resto >> 11) * 0x1F25);
		const int bits = (version << 12) | resto;
		for (int i = 0; i < 18; ++i) {
			const bool oscuro = (bits >> i) & 1;
			r.fijar(n - 11 + i % 3, i / 3, oscuro);
			r.fijar(i / 3, n - 11 + i % 3, oscuro);
		}
	}
}

bool enmascarado(int mascara, int x, int y)
{
	switch (mascara) {
	case 0: return (x + y) % 2 == 0;
	case 1: return y % 2 == 0;
	case 2: return x % 3 == 0;
	case 3: return (x + y) % 3 == 0;
	case 4: return (x / 3 + y / 2) % 2 == 0;
	case 5: return x * y % 2 + x * y % 3 == 0;
	case 6: return (x * y % 2 + x * y % 3) % 2 == 0;
	default: return ((x + y) % 2 + x * y % 3) % 2 == 0;
	}
}

// Cuanto menor, más fácil de leer (las cuatro reglas de la norma).
int penalizacion(const Rejilla &r)
{
	const int n = r.lado;
	int total = 0, oscuros = 0;
	for (int vertical = 0; vertical < 2; ++vertical)
		for (int a = 0; a < n; ++a) {
			int seguidos = 0;
			bool color = false;
			quint32 ultimos = 0;
			for (int b = 0; b < n; ++b) {
				const bool m = vertical ? r.en(a, b) : r.en(b, a);
				if (b && m == color) {
					if (++seguidos == 5)
						total += 3;
					else if (seguidos > 5)
						++total;
				} else {
					color = m;
					seguidos = 1;
				}
				ultimos = ((ultimos << 1) | quint32(m)) & 0x7FF;
				if (b >= 10 && (ultimos == 0x5D0 || ultimos == 0x05D))
					total += 40;
			}
		}
	for (int y = 0; y < n; ++y)
		for (int x = 0; x < n; ++x) {
			oscuros += r.en(x, y);
			if (x + 1 < n && y + 1 < n && r.en(x, y) == r.en(x + 1, y) && r.en(x, y) == r.en(x, y + 1) &&
				r.en(x, y) == r.en(x + 1, y + 1))
				total += 3;
		}
	total += std::abs(oscuros * 20 - n * n * 10) / (n * n) * 10;
	return total;
}

} // namespace

QByteArray correccionQr(const QByteArray &datos, int cuantas)
{
	// El polinomio generador: (x - 1)(x - a)(x - a^2)…, sin el primer coeficiente.
	QByteArray generador(cuantas, 0);
	generador[cuantas - 1] = 1;
	quint8 raiz = 1;
	for (int i = 0; i < cuantas; ++i) {
		for (int j = 0; j < cuantas; ++j) {
			generador[j] = char(producto(quint8(generador[j]), raiz));
			if (j + 1 < cuantas)
				generador[j] = char(generador[j] ^ generador[j + 1]);
		}
		raiz = producto(raiz, 2);
	}
	QByteArray resto(cuantas, 0);
	for (const char byte : datos) {
		const quint8 factor = quint8(byte ^ resto[0]);
		resto.remove(0, 1);
		resto.append(char(0));
		for (int i = 0; i < cuantas; ++i)
			resto[i] = char(resto[i] ^ producto(quint8(generador[i]), factor));
	}
	return resto;
}

Qr codigoQr(const QByteArray &texto)
{
	int version = 0, datos = 0;
	for (int v = 1; v <= 10 && !version; ++v) {
		const Version &t = versiones[v - 1];
		const int caben = t.total - t.correccion * t.bloques;
		// Cuatro bits del modo y ocho o dieciséis de la cuenta.
		if (4 + (v < 10 ? 8 : 16) + texto.size() * 8 <= caben * 8) {
			version = v;
			datos = caben;
		}
	}
	if (!version)
		return {};

	QList<bool> bits;
	const auto poner = [&bits](int valor, int largo) {
		for (int i = largo - 1; i >= 0; --i)
			bits.append((valor >> i) & 1);
	};
	poner(4, 4);
	poner(int(texto.size()), version < 10 ? 8 : 16);
	for (const char c : texto)
		poner(quint8(c), 8);
	poner(0, std::min(4, datos * 8 - int(bits.size())));
	poner(0, (8 - int(bits.size()) % 8) % 8);
	for (int relleno = 0xEC; bits.size() < datos * 8; relleno ^= 0xEC ^ 0x11)
		poner(relleno, 8);
	QByteArray palabras(datos, 0);
	for (int i = 0; i < bits.size(); ++i)
		palabras[i / 8] = char(palabras[i / 8] | (int(bits[i]) << (7 - i % 8)));

	// Se reparte en bloques (los últimos tienen una más) y se entrelazan.
	const Version &t = versiones[version - 1];
	const int corta = datos / t.bloques, largas = datos % t.bloques;
	QList<QByteArray> bloques, correcciones;
	for (int i = 0, desde = 0; i < t.bloques; ++i) {
		const int largo = corta + (i >= t.bloques - largas ? 1 : 0);
		bloques.append(palabras.mid(desde, largo));
		correcciones.append(correccionQr(bloques.last(), t.correccion));
		desde += largo;
	}
	QByteArray final;
	for (int i = 0; i <= corta; ++i)
		for (const QByteArray &b : std::as_const(bloques))
			if (i < b.size())
				final.append(b[i]);
	for (int i = 0; i < t.correccion; ++i)
		for (const QByteArray &c : std::as_const(correcciones))
			final.append(c[i]);

	const int n = 17 + 4 * version;
	Rejilla base(n);
	patronesFijos(base, version);
	// De abajo arriba y de derecha a izquierda, en columnas de dos, saltando la de la
	// línea de sincronía.
	int i = 0;
	for (int derecha = n - 1; derecha >= 1; derecha -= 2) {
		if (derecha == 6)
			derecha = 5;
		for (int paso = 0; paso < n; ++paso)
			for (int j = 0; j < 2; ++j) {
				const int x = derecha - j;
				const bool sube = ((derecha + 1) & 2) == 0;
				const int y = sube ? n - 1 - paso : paso;
				if (!base.fijos[y * n + x] && i < final.size() * 8) {
					base.oscuros[y * n + x] = (quint8(final[i / 8]) >> (7 - i % 8)) & 1;
					++i;
				}
			}
	}

	Rejilla mejor(n);
	int menor = -1;
	for (int mascara = 0; mascara < 8; ++mascara) {
		Rejilla r = base;
		for (int y = 0; y < n; ++y)
			for (int x = 0; x < n; ++x)
				if (!r.fijos[y * n + x] && enmascarado(mascara, x, y))
					r.oscuros[y * n + x] = !r.oscuros[y * n + x];
		ponerFormato(r, mascara);
		const int p = penalizacion(r);
		if (menor < 0 || p < menor) {
			menor = p;
			mejor = r;
		}
	}
	return {n, mejor.oscuros};
}
