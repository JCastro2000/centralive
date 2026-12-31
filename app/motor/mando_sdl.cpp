// La lectura de los controles con SDL 3. Todo SDL se usa desde un solo hilo, el propio:
// sus cabeceras piden que se inicie, se bombee y se cierre desde el mismo («hilo
// principal» de SDL, que en Windows es el que lo inicia; aquí no se inicia el video). La
// detección de conexiones la hace SDL con su ventana de mensajes en otro hilo suyo.

#include "mando_lector.h"

#include <QCoreApplication>
#include <QDir>

#include <atomic>
#include <chrono>
#include <future>
#include <mutex>
#include <thread>

#ifdef MANDO_SDL
#define NOMINMAX
#include <windows.h>

#include <delayimp.h>

#include <SDL3/SDL.h>
#endif

using namespace Qt::StringLiterals;

qint64 relojMandos()
{
	using namespace std::chrono;
	return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

struct FuenteSdl::Compartido {
	Opciones opciones;
	std::mutex mutex;
	FotoMandos foto;
	QHash<quint64, quint32> toques;
	QJsonObject ensenados;
	int version = 1; // Cambia con «ensenados».
	std::atomic<bool> salir = false;
	std::atomic<int> colgarMs = 0;
	std::promise<void> fin;
	std::future<void> terminado;
	std::thread hilo;
};

#ifdef MANDO_SDL

namespace {

// Carga todo lo que se usa de la biblioteca de una vez: si falta o es otra, se sabe
// aquí y no en mitad del culto.
bool cargarImportaciones()
{
	__try {
		return SUCCEEDED(__HrLoadAllImportsForDll("SDL3.dll"));
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
}

bool cargarSdl(const QString &ruta)
{
	const std::wstring nativa = QDir::toNativeSeparators(ruta).toStdWString();
	return LoadLibraryExW(nativa.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH) && cargarImportaciones();
}

struct Abierto {
	SDL_Gamepad *mando = nullptr;
	SDL_Joystick *palanca = nullptr; // Siempre.
	MandoConectado datos;
	Mando::Crudo primero;
	QByteArray original; // La asignación que traía antes de enseñarle otra.
	bool ensenado = false;
};

double eje(Sint16 v)
{
	return std::clamp(v / 32767.0, -1.0, 1.0);
}

Mando::Tipo tipoDe(SDL_GamepadType t)
{
	switch (t) {
	case SDL_GAMEPAD_TYPE_XBOX360:
	case SDL_GAMEPAD_TYPE_XBOXONE: return Mando::Tipo::Xbox;
	case SDL_GAMEPAD_TYPE_PS3:
	case SDL_GAMEPAD_TYPE_PS4:
	case SDL_GAMEPAD_TYPE_PS5: return Mando::Tipo::PlayStation;
	case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO:
	case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
	case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
	case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR: return Mando::Tipo::Nintendo;
	default: return Mando::Tipo::Otro;
	}
}

Mando::Crudo crudoDe(SDL_Joystick *j)
{
	Mando::Crudo c;
	for (int i = 0, n = SDL_GetNumJoystickAxes(j); i < n; ++i)
		c.ejes.append(SDL_GetJoystickAxis(j, i));
	for (int i = 0, n = SDL_GetNumJoystickButtons(j); i < n; ++i)
		c.botones.append(SDL_GetJoystickButton(j, i));
	for (int i = 0, n = SDL_GetNumJoystickHats(j); i < n; ++i)
		c.sombreros.append(SDL_GetJoystickHat(j, i));
	return c;
}

QString guidDe(SDL_JoystickID id)
{
	char texto[64] = {};
	SDL_GUIDToString(SDL_GetJoystickGUIDForID(id), texto, sizeof(texto));
	return QString::fromLatin1(texto);
}

void cerrar(Abierto &a)
{
	if (a.mando)
		SDL_CloseGamepad(a.mando);
	else if (a.palanca)
		SDL_CloseJoystick(a.palanca);
	a.mando = nullptr;
	a.palanca = nullptr;
}

bool abrir(Abierto &a, SDL_JoystickID id)
{
	if (SDL_IsGamepad(id)) {
		a.mando = SDL_OpenGamepad(id);
		a.palanca = a.mando ? SDL_GetGamepadJoystick(a.mando) : nullptr;
	} else {
		a.palanca = SDL_OpenJoystick(id);
	}
	if (!a.palanca)
		return false;
	MandoConectado &d = a.datos;
	d.id = id;
	d.guid = guidDe(id);
	const char *serie = SDL_GetJoystickSerial(a.palanca);
	d.clave = serie && *serie ? d.guid + u':' + QString::fromUtf8(serie) : d.guid;
	const char *nombre = a.mando ? SDL_GetGamepadName(a.mando) : SDL_GetJoystickName(a.palanca);
	d.nombre = nombre && *nombre ? QString::fromUtf8(nombre) : u"Control sin nombre"_s;
	d.virtual_ = SDL_IsJoystickVirtual(id);
	// Una asignación vacía no sirve: hay que enseñarlo.
	d.reconocido = a.mando && (SDL_GamepadHasAxis(a.mando, SDL_GAMEPAD_AXIS_LEFTX) ||
							   SDL_GamepadHasButton(a.mando, SDL_GAMEPAD_BUTTON_SOUTH));
	d.tipo = a.mando ? tipoDe(SDL_GetGamepadType(a.mando)) : Mando::Tipo::Otro;
	a.primero = crudoDe(a.palanca);
	return true;
}

void actualizar(Abierto &a)
{
	MandoConectado &d = a.datos;
	d.crudo = crudoDe(a.palanca);
	d.conDatos = d.conDatos || d.crudo != a.primero;
	d.estado = {};
	if (a.mando && d.reconocido) {
		Mando::Estado &e = d.estado;
		const auto leer = [&a](SDL_GamepadAxis x) { return eje(SDL_GetGamepadAxis(a.mando, x)); };
		e.lx = leer(SDL_GAMEPAD_AXIS_LEFTX);
		e.ly = leer(SDL_GAMEPAD_AXIS_LEFTY);
		e.rx = leer(SDL_GAMEPAD_AXIS_RIGHTX);
		e.ry = leer(SDL_GAMEPAD_AXIS_RIGHTY);
		e.zi = std::max(0.0, leer(SDL_GAMEPAD_AXIS_LEFT_TRIGGER));
		e.zd = std::max(0.0, leer(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER));
		for (int b = 0; b < Mando::botones; ++b)
			if (SDL_GetGamepadButton(a.mando, SDL_GamepadButton(b)))
				e.pulsados |= 1u << b;
	}
	int porciento = -1;
	const SDL_PowerState energia = SDL_GetJoystickPowerInfo(a.palanca, &porciento);
	const bool conBateria = energia == SDL_POWERSTATE_ON_BATTERY || energia == SDL_POWERSTATE_CHARGING ||
							energia == SDL_POWERSTATE_CHARGED;
	d.bateria = conBateria ? porciento : -1;
	d.cargando = energia == SDL_POWERSTATE_CHARGING;
}

} // namespace

// Lo que hace el hilo, de principio a fin.
void FuenteSdl::leer(Compartido &c)
{
	const auto publicarError = [&c](const QString &texto) {
		std::lock_guard bloqueo(c.mutex);
		c.foto = {relojMandos(), true, texto, {}};
	};
	const QString ruta = !c.opciones.dll.isEmpty() ? c.opciones.dll
													: QCoreApplication::applicationDirPath() + u"/SDL3.dll"_s;
	if (!cargarSdl(ruta)) {
		publicarError(u"No se pudo cargar SDL3.dll: el control de juego no está disponible."_s);
		return;
	}
	SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
	// Los de SDL sin ventanas propias; con otra ventana delante decide el programa.
	SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
	SDL_SetHint(SDL_HINT_JOYSTICK_THREAD, "1");
	// Sin cambiar el modo de los controles de PlayStation: otros programas dejarían de verlos.
	SDL_SetHint(SDL_HINT_JOYSTICK_ENHANCED_REPORTS, "auto");
	if (c.opciones.soloVirtuales)
		for (const char *pista : {SDL_HINT_JOYSTICK_HIDAPI, SDL_HINT_JOYSTICK_RAWINPUT, SDL_HINT_XINPUT_ENABLED,
								  SDL_HINT_JOYSTICK_DIRECTINPUT, SDL_HINT_JOYSTICK_WGI, SDL_HINT_JOYSTICK_GAMEINPUT})
			SDL_SetHint(pista, "0");
	if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
		publicarError(u"No se pudo iniciar la lectura de controles: %1"_s.arg(QString::fromUtf8(SDL_GetError())));
		SDL_Quit();
		return;
	}

	QHash<SDL_JoystickID, Abierto> abiertos;
	QJsonObject ensenados;
	int version = 0;
	while (!c.salir) {
		if (const int ms = c.colgarMs.exchange(0))
			std::this_thread::sleep_for(std::chrono::milliseconds(ms));
		bool cambiaron = false;
		{
			std::lock_guard bloqueo(c.mutex);
			if (version != c.version) {
				version = c.version;
				ensenados = c.ensenados;
				cambiaron = true;
			}
		}
		if (cambiaron) {
			for (auto it = ensenados.constBegin(); it != ensenados.constEnd(); ++it)
				SDL_AddGamepadMapping(it.value().toString().toUtf8().constData());
			// Lo olvidado vuelve a como venía.
			for (Abierto &a : abiertos)
				if (a.ensenado && !ensenados.contains(a.datos.guid)) {
					SDL_SetGamepadMapping(SDL_JoystickID(a.datos.id),
										  a.original.isEmpty() ? nullptr : a.original.constData());
					a.ensenado = false;
				}
		}

		QHash<quint64, quint32> toques;
		SDL_PumpEvents();
		SDL_Event suceso;
		while (SDL_PollEvent(&suceso))
			if (suceso.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && suceso.gbutton.button < Mando::botones)
				toques[suceso.gbutton.which] |= 1u << suceso.gbutton.button;

		int cuantos = 0;
		SDL_JoystickID *ids = SDL_GetJoysticks(&cuantos);
		QList<SDL_JoystickID> hay;
		for (int i = 0; i < cuantos; ++i)
			if (!c.opciones.soloVirtuales || SDL_IsJoystickVirtual(ids[i]))
				hay.append(ids[i]);
		SDL_free(ids);
		abiertos.removeIf([&hay](auto it) {
			if (hay.contains(it.key()))
				return false;
			cerrar(it.value());
			return true;
		});
		QString error;
		for (const SDL_JoystickID id : std::as_const(hay)) {
			const QString guid = guidDe(id);
			const QByteArray ensenada = ensenados.value(guid).toString().toUtf8();
			auto it = abiertos.find(id);
			const bool nuevo = it == abiertos.end();
			// Con una asignación recién enseñada se abre otra vez, ya como mando.
			const bool porAplicar = !ensenada.isEmpty() && (nuevo || cambiaron);
			QByteArray original = nuevo ? QByteArray() : it->original;
			if (porAplicar) {
				if (nuevo || !it->ensenado)
					if (char *antes = SDL_GetGamepadMappingForID(id)) {
						original = antes;
						SDL_free(antes);
					}
				SDL_SetGamepadMapping(id, ensenada.constData());
			}
			if (!nuevo && (cambiaron || bool(it->mando) != SDL_IsGamepad(id))) {
				cerrar(*it);
				const bool estaba = it->ensenado;
				*it = {};
				it->ensenado = estaba;
			}
			if (it == abiertos.end())
				it = abiertos.insert(id, {});
			if (!it->palanca) {
				if (!abrir(*it, id)) {
					const char *nombre = SDL_GetJoystickNameForID(id);
					error = u"No se pudo abrir «%1»: %2"_s.arg(QString::fromUtf8(nombre ? nombre : "control"),
															  QString::fromUtf8(SDL_GetError()));
					abiertos.erase(it);
					continue;
				}
			}
			it->original = original;
			it->ensenado = !ensenada.isEmpty();
			actualizar(*it);
		}

		{
			std::lock_guard bloqueo(c.mutex);
			for (auto it = toques.constBegin(); it != toques.constEnd(); ++it)
				c.toques[it.key()] |= it.value();
			c.foto.cuando = relojMandos();
			c.foto.listo = true;
			c.foto.error = error;
			c.foto.mandos.clear();
			// En el orden en que se conectaron.
			QList<SDL_JoystickID> orden = abiertos.keys();
			std::ranges::sort(orden);
			for (const SDL_JoystickID id : std::as_const(orden))
				c.foto.mandos.append(abiertos[id].datos);
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(8));
	}
	for (Abierto &a : abiertos)
		cerrar(a);
	SDL_Quit();
}

#else

void FuenteSdl::leer(Compartido &c)
{
	std::lock_guard bloqueo(c.mutex);
	c.foto = {relojMandos(), true, u"Esta copia del programa se compiló sin el control de juego."_s, {}};
}

#endif

void FuenteSdl::correr(const std::shared_ptr<Compartido> &c)
{
	leer(*c);
	c->fin.set_value();
}

FuenteSdl::FuenteSdl(const Opciones &opciones) : c_(std::make_shared<Compartido>())
{
	c_->opciones = opciones;
	c_->terminado = c_->fin.get_future();
	c_->hilo = std::thread([c = c_] { correr(c); });
}

FuenteSdl::~FuenteSdl()
{
	c_->salir = true;
	// Si un controlador de Windows lo tiene atascado, el programa cierra igual.
	if (c_->terminado.wait_for(std::chrono::seconds(2)) == std::future_status::ready)
		c_->hilo.join();
	else
		c_->hilo.detach();
}

FotoMandos FuenteSdl::foto()
{
	std::lock_guard bloqueo(c_->mutex);
	FotoMandos f = c_->foto;
	for (MandoConectado &m : f.mandos)
		m.pulsados = c_->toques.value(m.id);
	c_->toques.clear();
	return f;
}

void FuenteSdl::ensenados(const QJsonObject &asignaciones)
{
	std::lock_guard bloqueo(c_->mutex);
	if (asignaciones == c_->ensenados)
		return;
	c_->ensenados = asignaciones;
	++c_->version;
}

void FuenteSdl::colgar(int ms)
{
	c_->colgarMs = ms;
}
