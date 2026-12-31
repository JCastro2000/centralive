#include "pantallas.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <graphics/graphics.h>
#include <graphics/math-defs.h>
#include <obs-module.h>
#include <util/platform.h>

extern "C" {
#include "cursor-capture.h"
}

#include <QDir>
#include <QFileInfo>

#include <atomic>
#include <memory>
#include <mutex>
#include <thread>
#include <type_traits>
#include <vector>

using namespace Qt::StringLiterals;

namespace {

std::atomic<int> vivas = 0;
std::atomic<int> fueraDeHilo = 0;

// libobs-winrt y el duplicador solo se pueden tocar desde el hilo de gráficos.
void exigirHiloDeGraficos()
{
	if (!obs_in_task_thread(OBS_TASK_GRAPHICS))
		++fueraDeHilo;
}

// libobs-winrt: la captura de ventanas de Windows 10 en adelante.
struct Winrt {
	void *modulo = os_dlopen("libobs-winrt");
	BOOL (*sirve)() = nullptr;
	struct winrt_capture *(*iniciar)(BOOL, HWND, BOOL, BOOL) = nullptr;
	void (*liberar)(struct winrt_capture *) = nullptr;
	void (*dibujar)(struct winrt_capture *) = nullptr;
	struct winrt_capture *(*iniciarPantalla)(BOOL, HMONITOR, BOOL) = nullptr;
	BOOL (*activa)(const struct winrt_capture *) = nullptr;
	BOOL (*puntero)(struct winrt_capture *, BOOL) = nullptr;
	uint32_t (*ancho)(const struct winrt_capture *) = nullptr;
	uint32_t (*alto)(const struct winrt_capture *) = nullptr;

	Winrt()
	{
		if (!modulo)
			return;
		const auto traer = [this](auto &funcion, const char *nombre) {
			funcion = reinterpret_cast<std::remove_reference_t<decltype(funcion)>>(os_dlsym(modulo, nombre));
		};
		traer(sirve, "winrt_capture_supported");
		traer(iniciar, "winrt_capture_init_window");
		traer(liberar, "winrt_capture_free");
		traer(dibujar, "winrt_capture_render");
		traer(ancho, "winrt_capture_width");
		traer(alto, "winrt_capture_height");
		traer(iniciarPantalla, "winrt_capture_init_monitor");
		traer(activa, "winrt_capture_active");
		traer(puntero, "winrt_capture_show_cursor");
	}
	bool lista() const
	{
		return sirve && iniciar && iniciarPantalla && liberar && dibujar && activa && puntero && ancho && alto &&
			   sirve();
	}
};

Winrt &winrt()
{
	static Winrt w;
	return w;
}

struct Monitor {
	HMONITOR identificador;
	MONITORINFOEXW datos;
};

std::vector<Monitor> monitores()
{
	std::vector<Monitor> lista;
	EnumDisplayMonitors(
		nullptr, nullptr,
		[](HMONITOR h, HDC, LPRECT, LPARAM p) -> BOOL {
			Monitor m{h, {}};
			m.datos.cbSize = sizeof m.datos;
			if (GetMonitorInfoW(h, &m.datos))
				reinterpret_cast<std::vector<Monitor> *>(p)->push_back(m);
			return TRUE;
		},
		reinterpret_cast<LPARAM>(&lista));
	return lista;
}

// El identificador del monitor como aparato: no cambia al reiniciar, como sí puede \\.\DISPLAY1.
QString aparatoDe(const Monitor &m)
{
	DISPLAY_DEVICEW d = {};
	d.cb = sizeof d;
	if (EnumDisplayDevicesW(m.datos.szDevice, 0, &d, EDD_GET_DEVICE_INTERFACE_NAME) && d.DeviceID[0])
		return QString::fromWCharArray(d.DeviceID);
	return QString::fromWCharArray(m.datos.szDevice);
}

bool esLaPantalla(const Monitor &m, const QString &id)
{
	return aparatoDe(m) == id || QString::fromWCharArray(m.datos.szDevice) == id;
}

QString programaDe(HWND ventana)
{
	DWORD proceso = 0;
	GetWindowThreadProcessId(ventana, &proceso);
	const HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, proceso);
	if (!h)
		return {};
	wchar_t ruta[MAX_PATH];
	DWORD largo = MAX_PATH;
	const bool bien = QueryFullProcessImageNameW(h, 0, ruta, &largo);
	CloseHandle(h);
	return bien ? QFileInfo(QString::fromWCharArray(ruta, int(largo))).fileName() : QString();
}

struct Ventana {
	HWND h;
	QString titulo, clase, programa;
	QString id() const { return titulo + u'\n' + clase + u'\n' + programa; }
};

// EnumWindows solo ve las del escritorio de este hilo.
std::vector<Ventana> ventanasVisibles()
{
	std::vector<Ventana> lista;
	EnumWindows(
		[](HWND h, LPARAM p) -> BOOL {
			wchar_t titulo[512], clase[256];
			if (!IsWindowVisible(h) || (GetWindowLongW(h, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) ||
				!InternalGetWindowText(h, titulo, 512) || !GetClassNameW(h, clase, 256))
				return TRUE;
			reinterpret_cast<std::vector<Ventana> *>(p)->push_back(
				{h, QString::fromWCharArray(titulo), QString::fromWCharArray(clase), programaDe(h)});
			return TRUE;
		},
		reinterpret_cast<LPARAM>(&lista));
	return lista;
}

// La misma ventana; si cambió de título, otra del mismo programa y clase.
// Recorre todas las ventanas y abre sus procesos: nunca desde el hilo de gráficos.
HWND buscarVentana(const QString &id)
{
	const QStringList partes = id.split(u'\n');
	if (partes.size() != 3)
		return nullptr;
	struct Busqueda {
		const QStringList &partes;
		HWND exacta = nullptr, parecida = nullptr;
	} busqueda{partes};
	EnumWindows(
		[](HWND h, LPARAM p) -> BOOL {
			auto *b = reinterpret_cast<Busqueda *>(p);
			wchar_t titulo[512], clase[256];
			if (!IsWindowVisible(h) || (GetWindowLongW(h, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) ||
				!GetClassNameW(h, clase, 256) || QString::fromWCharArray(clase) != b->partes.at(1) ||
				!InternalGetWindowText(h, titulo, 512) || programaDe(h) != b->partes.at(2))
				return TRUE;
			if (QString::fromWCharArray(titulo) == b->partes.at(0)) {
				b->exacta = h;
				return FALSE;
			}
			// Las aplicaciones de la Tienda comparten programa y clase: solo vale la exacta.
			if (!b->parecida && b->partes.at(1) != u"ApplicationFrameWindow"_s)
				b->parecida = h;
			return TRUE;
		},
		reinterpret_cast<LPARAM>(&busqueda));
	return busqueda.exacta ? busqueda.exacta : busqueda.parecida;
}

struct Buscando {
	std::atomic<bool> lista = false;
	HWND ventana = nullptr;
};

} // namespace

void dibujarCaptura(gs_texture_t *textura, int grados, bool hdr)
{
	const float ancho = float(gs_texture_get_width(textura));
	const float alto = float(gs_texture_get_height(textura));
	const bool antes = gs_framebuffer_srgb_enabled();
	gs_enable_framebuffer_srgb(true);
	gs_enable_blending(false);
	// El duplicador da la imagen como la tiene el monitor: una pantalla girada hay que girarla.
	if (grados) {
		gs_matrix_push();
		gs_matrix_translate3f(grados == 90 ? alto : grados == 180 ? ancho : 0.0f,
							  grados == 180 ? alto : grados == 270 ? ancho : 0.0f, 0.0f);
		gs_matrix_rotaa4f(0.0f, 0.0f, 1.0f, RAD(float(grados)));
	}
	gs_effect_t *efecto = obs_get_base_effect(OBS_EFFECT_OPAQUE);
	// Una pantalla en HDR se baja a lo normal.
	gs_effect_set_float(gs_effect_get_param_by_name(efecto, "multiplier"),
						hdr ? 80.0f / obs_get_video_sdr_white_level() : 1.0f);
	gs_effect_set_texture_srgb(gs_effect_get_param_by_name(efecto, "image"), textura);
	while (gs_effect_loop(efecto, hdr ? "DrawMultiplyTonemap" : "Draw"))
		gs_draw_sprite(textura, 0, 0, 0);
	if (grados)
		gs_matrix_pop();
	gs_enable_blending(true);
	gs_enable_framebuffer_srgb(antes);
}

namespace {

// ---------------------------------------------------------------- Pantalla

// Todo lo de dentro se crea, se usa y se libera en el hilo de gráficos.
struct Pantalla {
	obs_source_t *fuente;
	QString id;
	bool cursor = true;
	bool reiniciar = false;
	gs_duplicator_t *duplicador = nullptr;
	struct winrt_capture *moderna = nullptr;
	cursor_data puntero = {};
	long x = 0, y = 0;
	int grados = 0;
	uint32_t ancho = 0, alto = 0;
	int indice = -1;
	float espera = 0;

	void soltar()
	{
		if (!duplicador && !moderna)
			return;
		exigirHiloDeGraficos();
		obs_enter_graphics();
		if (moderna)
			winrt().liberar(moderna);
		if (duplicador)
			gs_duplicator_destroy(duplicador);
		obs_leave_graphics();
		moderna = nullptr;
		duplicador = nullptr;
		ancho = alto = 0;
	}
};

void pantallaActualizar(void *datos, obs_data_t *ajustes)
{
	auto *p = static_cast<Pantalla *>(datos);
	const QString id = QString::fromUtf8(obs_data_get_string(ajustes, "id"));
	const bool cursor = obs_data_get_bool(ajustes, "cursor");
	p->reiniciar |= id != p->id || cursor != p->cursor;
	p->id = id;
	p->cursor = cursor;
}

// Como OBS: en los portátiles con dos tarjetas el duplicador suele fallar.
bool mejorModerna(int indice)
{
	if (indice < 0)
		return true;
	SYSTEM_POWER_STATUS energia;
	return GetSystemPowerStatus(&energia) && energia.BatteryFlag < 128 && gs_get_adapter_count() >= 2;
}

void abrirPantalla(Pantalla *p)
{
	for (const Monitor &m : monitores()) {
		if (!esLaPantalla(m, p->id))
			continue;
		obs_enter_graphics();
		p->indice = gs_duplicator_get_monitor_index(m.identificador);
		if (winrt().lista() && mejorModerna(p->indice))
			p->moderna = winrt().iniciarPantalla(p->cursor, m.identificador, FALSE);
		if (!p->moderna && p->indice >= 0)
			p->duplicador = gs_duplicator_create(p->indice);
		obs_leave_graphics();
		return;
	}
}

void pantallaCuadro(void *datos, float segundos)
{
	auto *p = static_cast<Pantalla *>(datos);
	// Solo se captura mientras se está enseñando.
	if (!obs_source_showing(p->fuente) || p->reiniciar) {
		p->soltar();
		if (p->reiniciar)
			p->espera = 0;
		p->reiniciar = false;
		if (!obs_source_showing(p->fuente))
			return;
	}
	if (p->moderna) {
		p->ancho = winrt().ancho(p->moderna);
		p->alto = winrt().alto(p->moderna);
		return;
	}
	if (!p->duplicador) {
		p->espera -= segundos;
		if (p->espera > 0)
			return;
		p->espera = 1;
		abrirPantalla(p);
		if (!p->duplicador)
			return;
	}
	obs_enter_graphics();
	const bool sigue = gs_duplicator_update_frame(p->duplicador);
	gs_texture_t *textura = sigue ? gs_duplicator_get_texture(p->duplicador) : nullptr;
	gs_monitor_info monitor = {};
	if (textura && gs_get_duplicator_monitor_info(p->indice, &monitor)) {
		p->grados = monitor.rotation_degrees;
		p->x = monitor.x;
		p->y = monitor.y;
		const bool de_lado = p->grados % 180 != 0;
		p->ancho = de_lado ? gs_texture_get_height(textura) : gs_texture_get_width(textura);
		p->alto = de_lado ? gs_texture_get_width(textura) : gs_texture_get_height(textura);
	}
	if (p->cursor)
		cursor_capture(&p->puntero);
	obs_leave_graphics();
	if (!sigue)
		p->soltar();
}

void pantallaDibujar(void *datos, gs_effect_t *)
{
	auto *p = static_cast<Pantalla *>(datos);
	if (p->moderna) {
		if (winrt().activa(p->moderna))
			winrt().dibujar(p->moderna);
		else
			p->soltar();
		return;
	}
	gs_texture_t *textura = p->duplicador ? gs_duplicator_get_texture(p->duplicador) : nullptr;
	if (!textura)
		return;
	dibujarCaptura(textura, p->grados, gs_duplicator_get_color_space(p->duplicador) == GS_CS_709_SCRGB);
	if (p->cursor) {
		gs_effect_t *efecto = obs_get_base_effect(OBS_EFFECT_DEFAULT);
		while (gs_effect_loop(efecto, "Draw"))
			cursor_draw(&p->puntero, -p->x, -p->y, long(p->ancho), long(p->alto));
	}
}

// ---------------------------------------------------------------- Ventana

// Copia por GDI, en un hilo aparte: una ventana colgada no puede detener el dibujo.
struct Gdi {
	std::atomic<bool> parar = false;
	std::mutex mutex;
	std::vector<uint8_t> pixeles;
	int ancho = 0, alto = 0;
	bool nuevo = false;
};

// Como OBS: el puntero no se enseña si se está trabajando en otro programa.
bool punteroOculto(HWND ventana)
{
	DWORD delante = 0, suyo = 0;
	if (const HWND frente = GetForegroundWindow())
		GetWindowThreadProcessId(frente, &delante);
	GetWindowThreadProcessId(ventana, &suyo);
	return delante && suyo && delante != suyo;
}

void dibujarPuntero(HDC en, HWND ventana, int ancho, int alto)
{
	CURSORINFO puntero = {sizeof(CURSORINFO)};
	POINT origen = {};
	if (punteroOculto(ventana) || !GetCursorInfo(&puntero) || !(puntero.flags & CURSOR_SHOWING) ||
		!ClientToScreen(ventana, &origen))
		return;
	const int x = puntero.ptScreenPos.x - origen.x;
	const int y = puntero.ptScreenPos.y - origen.y;
	ICONINFO icono;
	if (x < 0 || x >= ancho || y < 0 || y >= alto || !GetIconInfo(puntero.hCursor, &icono))
		return;
	DrawIconEx(en, x - int(icono.xHotspot), y - int(icono.yHotspot), puntero.hCursor, 0, 0, 0, nullptr, DI_NORMAL);
	DeleteObject(icono.hbmColor);
	DeleteObject(icono.hbmMask);
}

void copiarConGdi(std::shared_ptr<Gdi> g, HWND ventana, bool cursor)
{
	// Medir y copiar en la escala de la ventana: si no, una sin escalado sale recortada.
	SetThreadDpiAwarenessContext(GetWindowDpiAwarenessContext(ventana));
	HDC pantalla = GetDC(nullptr);
	HDC memoria = CreateCompatibleDC(pantalla);
	HBITMAP mapa = nullptr;
	HGDIOBJ anterior = nullptr;
	void *bits = nullptr;
	int ancho = 0, alto = 0;
	while (!g->parar && IsWindow(ventana)) {
		RECT r = {};
		GetClientRect(ventana, &r);
		if (r.right > 0 && r.bottom > 0) {
			if (r.right != ancho || r.bottom != alto) {
				ancho = r.right;
				alto = r.bottom;
				BITMAPINFO info = {};
				info.bmiHeader = {sizeof(BITMAPINFOHEADER), ancho, -alto, 1, 32, BI_RGB};
				HBITMAP nuevo = CreateDIBSection(pantalla, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
				const HGDIOBJ antes = SelectObject(memoria, nuevo);
				if (mapa)
					DeleteObject(mapa);
				else
					anterior = antes;
				mapa = nuevo;
			}
			// 2: PW_RENDERFULLCONTENT, para las ventanas que dibuja la tarjeta gráfica.
			if (bits && (PrintWindow(ventana, memoria, PW_CLIENTONLY | 2) ||
						 PrintWindow(ventana, memoria, PW_CLIENTONLY))) {
				if (cursor)
					dibujarPuntero(memoria, ventana, ancho, alto);
				GdiFlush();
				const std::lock_guard bloqueo(g->mutex);
				const auto *de = static_cast<const uint8_t *>(bits);
				g->pixeles.assign(de, de + size_t(ancho) * size_t(alto) * 4);
				g->ancho = ancho;
				g->alto = alto;
				g->nuevo = true;
			}
		}
		Sleep(33);
	}
	if (mapa) {
		SelectObject(memoria, anterior);
		DeleteObject(mapa);
	}
	DeleteDC(memoria);
	ReleaseDC(nullptr, pantalla);
}

struct DeVentana {
	obs_source_t *fuente;
	QString id;
	bool cursor = true;
	bool compatible = false;
	bool reiniciar = false;
	HWND ventana = nullptr;
	std::shared_ptr<Buscando> buscando;
	struct winrt_capture *moderna = nullptr;
	bool conImagen = false;
	std::shared_ptr<Gdi> gdi;
	gs_texture_t *textura = nullptr;
	uint32_t ancho = 0, alto = 0;
	float espera = 0;
	float sinImagen = 0;
	float revisarPuntero = 0;

	void soltarModerna()
	{
		if (!moderna)
			return;
		exigirHiloDeGraficos();
		obs_enter_graphics();
		winrt().liberar(moderna);
		obs_leave_graphics();
		moderna = nullptr;
	}

	void soltar()
	{
		if (gdi)
			gdi->parar = true;
		gdi.reset();
		soltarModerna();
		if (textura) {
			exigirHiloDeGraficos();
			obs_enter_graphics();
			gs_texture_destroy(textura);
			obs_leave_graphics();
			textura = nullptr;
		}
		ventana = nullptr;
		conImagen = false;
		ancho = alto = 0;
		sinImagen = 0;
	}
};

void ventanaActualizar(void *datos, obs_data_t *ajustes)
{
	auto *v = static_cast<DeVentana *>(datos);
	v->id = QString::fromUtf8(obs_data_get_string(ajustes, "ventana"));
	v->cursor = obs_data_get_bool(ajustes, "cursor");
	v->compatible = obs_data_get_bool(ajustes, "compatible");
	v->reiniciar = true;
}

// Devuelve true cuando ya hay ventana que capturar.
bool encontrar(DeVentana *v, float segundos)
{
	if (v->buscando) {
		if (!v->buscando->lista)
			return false;
		const HWND hallada = v->buscando->ventana;
		v->buscando.reset();
		if (!hallada || !IsWindow(hallada))
			return false;
		v->ventana = hallada;
		if (!v->compatible && winrt().lista()) {
			obs_enter_graphics();
			v->moderna = winrt().iniciar(v->cursor, v->ventana, TRUE, FALSE);
			obs_leave_graphics();
			blog(LOG_INFO, "Captura de ventana: método moderno %s", v->moderna ? "iniciado" : "no disponible");
		}
		return true;
	}
	v->espera -= segundos;
	if (v->espera > 0)
		return false;
	v->espera = 1;
	v->buscando = std::make_shared<Buscando>();
	std::thread([b = v->buscando, id = v->id] {
		b->ventana = buscarVentana(id);
		b->lista = true;
	}).detach();
	return false;
}

void ventanaCuadro(void *datos, float segundos)
{
	auto *v = static_cast<DeVentana *>(datos);
	if (v->reiniciar) {
		v->reiniciar = false;
		v->soltar();
		v->buscando.reset();
		v->espera = 0;
	}
	if (!obs_source_showing(v->fuente)) {
		v->soltar();
		v->buscando.reset();
		return;
	}
	if (v->ventana && !IsWindow(v->ventana)) {
		v->soltar();
		v->espera = 1;
	}
	if (!v->ventana && !encontrar(v, segundos))
		return;
	// Minimizada no hay nada que copiar, y la captura moderna no puede empezar.
	if (IsIconic(v->ventana) || !IsWindowVisible(v->ventana))
		return;
	if (v->moderna) {
		v->revisarPuntero += segundos;
		if (v->revisarPuntero >= 0.2f) {
			v->revisarPuntero = 0;
			if (v->cursor && !winrt().puntero(v->moderna, !punteroOculto(v->ventana))) {
				v->soltar();
				return;
			}
		}
		v->ancho = winrt().ancho(v->moderna);
		v->alto = winrt().alto(v->moderna);
		if (v->ancho && v->alto) {
			if (!v->conImagen)
				blog(LOG_INFO, "Captura de ventana: el método moderno da imagen de %ux%u", v->ancho, v->alto);
			v->conImagen = true;
			return;
		}
		// Si la captura moderna no da imagen, se prueba la antigua.
		v->sinImagen += segundos;
		if (v->sinImagen < 2)
			return;
		blog(LOG_INFO, "Captura de ventana: el método moderno no da imagen; se usa el antiguo");
		v->soltarModerna();
	}
	if (!v->gdi) {
		v->gdi = std::make_shared<Gdi>();
		std::thread(copiarConGdi, v->gdi, v->ventana, v->cursor).detach();
	}
	const std::lock_guard bloqueo(v->gdi->mutex);
	if (!v->gdi->nuevo)
		return;
	v->gdi->nuevo = false;
	const uint8_t *bits = v->gdi->pixeles.data();
	obs_enter_graphics();
	if (!v->textura || gs_texture_get_width(v->textura) != uint32_t(v->gdi->ancho) ||
		gs_texture_get_height(v->textura) != uint32_t(v->gdi->alto)) {
		gs_texture_destroy(v->textura);
		v->textura = gs_texture_create(uint32_t(v->gdi->ancho), uint32_t(v->gdi->alto), GS_BGRA, 1, nullptr,
									   GS_DYNAMIC);
	}
	if (v->textura)
		gs_texture_set_image(v->textura, bits, uint32_t(v->gdi->ancho) * 4, false);
	obs_leave_graphics();
	v->ancho = uint32_t(v->gdi->ancho);
	v->alto = uint32_t(v->gdi->alto);
}

void ventanaDibujar(void *datos, gs_effect_t *)
{
	auto *v = static_cast<DeVentana *>(datos);
	if (!v->ventana || IsIconic(v->ventana))
		return;
	if (v->moderna) {
		if (winrt().activa(v->moderna)) {
			winrt().dibujar(v->moderna);
		} else {
			// Windows la dio por terminada: se libera y se vuelve a intentar.
			v->soltar();
			v->espera = 1;
		}
	} else if (v->textura) {
		dibujarCaptura(v->textura, 0, false);
	}
}

// Liberar va al hilo de gráficos, como en OBS: allí vive la lista de libobs-winrt.
template<typename T> void destruirEnGraficos(void *datos)
{
	obs_queue_task(
		OBS_TASK_GRAPHICS,
		[](void *d) {
			auto *captura = static_cast<T *>(d);
			captura->soltar();
			if constexpr (std::is_same_v<T, Pantalla>) {
				obs_enter_graphics();
				cursor_data_free(&captura->puntero);
				obs_leave_graphics();
			}
			delete captura;
			--vivas;
		},
		datos, false);
}

} // namespace

void registrarCapturas()
{
	static obs_source_info pantalla = {};
	pantalla.id = tipoFuentePantalla;
	pantalla.type = OBS_SOURCE_TYPE_INPUT;
	pantalla.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW | OBS_SOURCE_DO_NOT_DUPLICATE |
						   OBS_SOURCE_SRGB;
	pantalla.get_name = [](void *) { return "Pantalla"; };
	pantalla.create = [](obs_data_t *ajustes, obs_source_t *fuente) -> void * {
		auto *p = new Pantalla{fuente};
		++vivas;
		pantallaActualizar(p, ajustes);
		return p;
	};
	pantalla.destroy = destruirEnGraficos<Pantalla>;
	pantalla.update = pantallaActualizar;
	pantalla.get_defaults = [](obs_data_t *a) { obs_data_set_default_bool(a, "cursor", true); };
	pantalla.video_tick = pantallaCuadro;
	pantalla.video_render = pantallaDibujar;
	pantalla.get_width = [](void *d) { return static_cast<Pantalla *>(d)->ancho; };
	pantalla.get_height = [](void *d) { return static_cast<Pantalla *>(d)->alto; };
	obs_register_source(&pantalla);

	static obs_source_info ventana = {};
	ventana.id = tipoFuenteVentana;
	ventana.type = OBS_SOURCE_TYPE_INPUT;
	ventana.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW | OBS_SOURCE_SRGB;
	ventana.get_name = [](void *) { return "Ventana"; };
	ventana.create = [](obs_data_t *ajustes, obs_source_t *fuente) -> void * {
		auto *v = new DeVentana{fuente};
		++vivas;
		ventanaActualizar(v, ajustes);
		return v;
	};
	ventana.destroy = destruirEnGraficos<DeVentana>;
	ventana.update = ventanaActualizar;
	ventana.get_defaults = [](obs_data_t *a) { obs_data_set_default_bool(a, "cursor", true); };
	ventana.video_tick = ventanaCuadro;
	ventana.video_render = ventanaDibujar;
	ventana.get_width = [](void *d) { return static_cast<DeVentana *>(d)->ancho; };
	ventana.get_height = [](void *d) { return static_cast<DeVentana *>(d)->alto; };
	obs_register_source(&ventana);
}

QList<Dispositivo> pantallasDelPc()
{
	QList<Dispositivo> lista;
	for (const Monitor &m : monitores()) {
		const RECT &r = m.datos.rcMonitor;
		const bool principal = m.datos.dwFlags & MONITORINFOF_PRIMARY;
		lista.append({u"Pantalla %1 (%2x%3)%4"_s.arg(lista.size() + 1)
						  .arg(r.right - r.left)
						  .arg(r.bottom - r.top)
						  .arg(principal ? u", principal"_s : QString()),
					  aparatoDe(m)});
	}
	return lista;
}

QList<Dispositivo> ventanasAbiertas()
{
	QList<Dispositivo> lista;
	for (const Ventana &v : ventanasVisibles()) {
		DWORD proceso = 0;
		GetWindowThreadProcessId(v.h, &proceso);
		if (proceso != GetCurrentProcessId())
			lista.append({u"%1 (%2)"_s.arg(v.titulo, v.programa), v.id()});
	}
	return lista;
}

bool hayPantalla(const QString &id)
{
	for (const Monitor &m : monitores())
		if (esLaPantalla(m, id))
			return true;
	return false;
}

bool hayVentana(const QString &id)
{
	return buscarVentana(id) != nullptr;
}

int capturasVivas()
{
	return vivas;
}

int capturasLiberadasFueraDeHilo()
{
	return fueraDeHilo;
}

double milisegundosEnBuscar(const QString &id)
{
	LARGE_INTEGER frecuencia, antes, despues;
	QueryPerformanceFrequency(&frecuencia);
	QueryPerformanceCounter(&antes);
	buscarVentana(id);
	QueryPerformanceCounter(&despues);
	return double(despues.QuadPart - antes.QuadPart) * 1000.0 / double(frecuencia.QuadPart);
}
