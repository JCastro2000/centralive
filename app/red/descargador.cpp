#include "descargador.h"

#include "direcciones.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStorageInfo>

#include <windows.h>

using namespace Qt::StringLiterals;

Descargador::Descargador(const QString &carpeta) : carpeta_(QDir::cleanPath(carpeta))
{
	discoLibre = [](const QString &c) { return QStorageInfo(c).bytesAvailable(); };
}

Descargador::~Descargador()
{
	alCambiar = nullptr;
	alTerminar = nullptr;
	matar();
}

const Descarga *Descargador::buscar(const QUuid &id) const
{
	for (const Descarga &d : lista_)
		if (d.id == id)
			return &d;
	return nullptr;
}

Descarga *Descargador::editable(const QUuid &id)
{
	return const_cast<Descarga *>(buscar(id));
}

void Descargador::cambio()
{
	if (alCambiar)
		alCambiar();
}

QString Descargador::agregar(const QUuid &id, const QString &enlace)
{
	if (const QString motivo = motivoDeEnlace(enlace); !motivo.isEmpty())
		return motivo;
	if (buscar(id))
		return {};
	Descarga d;
	d.id = id;
	d.enlace = enlace;
	lista_.append(d);
	cambio();
	seguir();
	return {};
}

void Descargador::seguir()
{
	while (!proceso_) {
		Descarga *siguiente = nullptr;
		for (Descarga &d : lista_)
			if (d.estado == Descarga::Estado::EnCola) {
				siguiente = &d;
				break;
			}
		if (!siguiente)
			return;
		empezar(*siguiente);
	}
}

void Descargador::empezar(Descarga &d)
{
	const auto falla = [this, &d](const QString &motivo) {
		d.estado = Descarga::Estado::Fallo;
		d.error = motivo;
		cambio();
	};
	const RutasDescarga r = rutas ? rutas() : RutasDescarga{};
	if (r.ytdlp.isEmpty() || !QFileInfo::exists(r.ytdlp)) {
		falla(u"Falta la herramienta de descarga. Instálala en «Teléfonos», «Instalar o actualizar»."_s);
		return;
	}
	QDir().mkpath(carpeta_);
	const qint64 libre = discoLibre(carpeta_);
	if (libre >= 0 && libre < discoMinimo) {
		falla(u"Queda poco espacio en el disco (menos de 3 GB). Libera espacio y vuelve a intentarlo."_s);
		return;
	}
	PedidoDescarga pedido;
	pedido.enlace = d.enlace;
	pedido.carpeta = QDir::toNativeSeparators(carpeta_);
	prefijo_ = u"video-"_s + QUuid::createUuid().toString(QUuid::Id128).left(12);
	pedido.nombre = prefijo_;
	pedido.calidad = calidad;
	pedido.deno = r.deno;
	pedido.ffmpeg = r.ffmpeg;
	if (conProxy) {
		if (!proxy_)
			proxy_ = std::make_unique<ProxyFiltro>();
		if (proxy_->direccion().isEmpty()) {
			falla(u"No se pudo preparar la descarga en este PC."_s);
			return;
		}
		pedido.proxy = proxy_->direccion();
	}
	actual_ = d.id;
	d.estado = Descarga::Estado::Bajando;
	d.avance = {};
	d.error.clear();
	d.archivo.clear();
	sobrante_.clear();
	errores_.clear();

	proceso_ = new QProcess(this);
	QProcessEnvironment entorno = QProcessEnvironment::systemEnvironment();
	// Ni carpetas personales de ajustes ni otro intermediario que el nuestro.
	for (const char *v : {"HTTP_PROXY", "HTTPS_PROXY", "ALL_PROXY", "NO_PROXY", "YTDLP_CONFIG"})
		entorno.remove(QString::fromLatin1(v));
	entorno.insert(u"DENO_DIR"_s, QDir::toNativeSeparators(carpeta_ + u"/.deno"_s));
	entorno.insert(u"DENO_NO_UPDATE_CHECK"_s, u"1"_s);
	proceso_->setProcessEnvironment(entorno);
	proceso_->setProcessChannelMode(QProcess::MergedChannels);
	proceso_->setWorkingDirectory(carpeta_);
	// Ni una ventana negra delante de nadie.
	proceso_->setCreateProcessArgumentsModifier(
		[](QProcess::CreateProcessArguments *a) { a->flags |= CREATE_NO_WINDOW; });
	connect(proceso_, &QProcess::started, this, [this] {
		grupo_ = CreateJobObjectW(nullptr, nullptr);
		JOBOBJECT_EXTENDED_LIMIT_INFORMATION limite{};
		limite.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
		SetInformationJobObject(grupo_, JobObjectExtendedLimitInformation, &limite, sizeof(limite));
		if (HANDLE h = OpenProcess(PROCESS_SET_QUOTA | PROCESS_TERMINATE, FALSE, DWORD(proceso_->processId()))) {
			AssignProcessToJobObject(grupo_, h);
			CloseHandle(h);
		}
	});
	connect(proceso_, &QProcess::readyRead, this, [this] { leer(); });
	connect(proceso_, &QProcess::finished, this, &Descargador::terminar);
	connect(proceso_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
		if (e == QProcess::FailedToStart)
			terminar(-1, QProcess::CrashExit);
	});
	cambio();
	proceso_->start(r.ytdlp, argumentosDeDescarga(pedido));
}

void Descargador::leer()
{
	sobrante_ += proceso_->readAll();
	Descarga *d = editable(actual_);
	bool cambiado = false;
	for (int fin; (fin = int(sobrante_.indexOf('\n'))) >= 0;) {
		const QString linea = QString::fromUtf8(sobrante_.left(fin)).trimmed();
		sobrante_.remove(0, fin + 1);
		if (!d)
			continue;
		if (const auto avance = leerAvance(linea)) {
			d->avance = *avance;
			d->estado = Descarga::Estado::Bajando;
			cambiado = true;
		} else if (const auto titulo = leerTitulo(linea)) {
			d->titulo = titulo->left(120);
			cambiado = true;
		} else if (const auto archivo = leerArchivo(linea)) {
			d->archivo = QDir::fromNativeSeparators(*archivo);
		} else if (linea.startsWith(u"[Merger]"_s)) {
			d->estado = Descarga::Estado::Uniendo;
			cambiado = true;
		} else if (linea.startsWith(u"ERROR:"_s) || linea.startsWith(u"WARNING:"_s) ||
				   linea.contains(u"File is larger than"_s)) {
			errores_ = (errores_ + linea + u'\n').right(4000);
		}
	}
	// Una línea sin fin no puede crecer sin límite.
	if (sobrante_.size() > 65536)
		sobrante_.clear();
	if (cambiado)
		cambio();
}

void Descargador::terminar(int codigo, QProcess::ExitStatus estado)
{
	if (!proceso_)
		return;
	leer();
	proceso_->disconnect(this);
	proceso_->deleteLater();
	proceso_ = nullptr;
	if (grupo_)
		CloseHandle(std::exchange(grupo_, nullptr));
	Descarga *d = editable(actual_);
	std::optional<Descarga> lista;
	if (d) {
		// Solo vale un archivo con nuestro nombre y en nuestra carpeta.
		const QFileInfo f(d->archivo);
		const bool nuestro = !d->archivo.isEmpty() && f.exists() && f.fileName().startsWith(prefijo_) &&
							 QDir::cleanPath(f.absolutePath()).compare(carpeta_, Qt::CaseInsensitive) == 0;
		if (estado == QProcess::NormalExit && codigo == 0 && nuestro) {
			d->estado = Descarga::Estado::Lista;
			lista = *d;
		} else {
			d->estado = Descarga::Estado::Fallo;
			d->error = explicarError(errores_);
			d->archivo.clear();
			limpiar();
		}
	}
	cambio();
	if (lista && alTerminar)
		alTerminar(*lista);
	seguir();
}

void Descargador::matar()
{
	if (!proceso_)
		return;
	proceso_->disconnect(this);
	if (grupo_) {
		TerminateJobObject(grupo_, 1);
		CloseHandle(std::exchange(grupo_, nullptr));
	}
	proceso_->kill();
	proceso_->waitForFinished(3000);
	proceso_->deleteLater();
	proceso_ = nullptr;
	limpiar();
}

// Los trozos que deja una descarga sin terminar.
void Descargador::limpiar()
{
	if (prefijo_.isEmpty())
		return;
	QDir d(carpeta_);
	for (const QString &nombre : d.entryList({prefijo_ + u"*"_s}, QDir::Files))
		d.remove(nombre);
}

void Descargador::cancelar(const QUuid &id)
{
	Descarga *d = editable(id);
	if (!d || d->estado == Descarga::Estado::Lista || d->estado == Descarga::Estado::Cancelada)
		return;
	if (id == actual_ && proceso_)
		matar();
	d->estado = Descarga::Estado::Cancelada;
	cambio();
	seguir();
}

void Descargador::reintentar(const QUuid &id)
{
	Descarga *d = editable(id);
	if (!d || (d->estado != Descarga::Estado::Fallo && d->estado != Descarga::Estado::Cancelada))
		return;
	d->estado = Descarga::Estado::EnCola;
	d->error.clear();
	cambio();
	seguir();
}

void Descargador::quitar(const QUuid &id)
{
	if (id == actual_ && proceso_)
		matar();
	lista_.removeIf([&id](const Descarga &d) { return d.id == id; });
	cambio();
	seguir();
}
