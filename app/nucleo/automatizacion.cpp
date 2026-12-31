#include "automatizacion.h"

#include <algorithm>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

constexpr int hondoMaximo = 8;
constexpr int pasosMaximos = 200;

bool agregar(const Culto &culto, const QUuid &id, QList<QUuid> &pila, QList<Paso> &salida, QString *motivo)
{
	const Automatizacion *a = culto.automatizacion(id);
	if (!a) {
		*motivo = u"Falta una automatización que se usa como paso."_s;
		return false;
	}
	if (pila.contains(id) || pila.size() >= hondoMaximo) {
		*motivo = u"«%1» acaba llamándose a sí misma."_s.arg(a->nombre);
		return false;
	}
	pila.append(id);
	for (const Paso &p : a->pasos) {
		if (p.tipo == TipoPaso::Automatizacion) {
			if (!agregar(culto, p.automatizacion, pila, salida, motivo))
				return false;
		} else {
			salida.append(p);
		}
		if (salida.size() > pasosMaximos) {
			*motivo = u"Son demasiados pasos."_s;
			return false;
		}
	}
	pila.removeLast();
	return true;
}

} // namespace

QString noDisponible(const Mandos &mandos, const Paso &paso)
{
	if (paso.tipo == TipoPaso::Ptz && (!mandos.irAPosicion || !mandos.camaraQuieta))
		return u"el control de la cámara PTZ no está conectado"_s;
	if (paso.tipo == TipoPaso::EsperarCamara && !mandos.camaraQuieta)
		return u"el control de la cámara PTZ no está conectado"_s;
	if ((paso.tipo == TipoPaso::Ptz || paso.tipo == TipoPaso::EsperarCamara) && mandos.camaraAusente)
		if (const QString motivo = mandos.camaraAusente(); !motivo.isEmpty())
			return motivo;
	if (paso.tipo == TipoPaso::Seguimiento && !mandos.seguimiento)
		return u"el seguimiento no está conectado"_s;
	return {};
}

bool lanzaPtz(const Paso &paso)
{
	return paso.tipo == TipoPaso::Lanzar && paso.rol == Rol::Ptz;
}

QList<Paso> pasosSeguidos(const Culto &culto, const QUuid &id, QString *motivo)
{
	QList<QUuid> pila;
	QList<Paso> salida;
	if (!agregar(culto, id, pila, salida, motivo))
		return {};
	return salida;
}

Ejecutor::Ejecutor(Mandos &mandos, std::function<qint64()> reloj) : mandos_(mandos), reloj_(std::move(reloj)) {}

QString Ejecutor::empezar(const Culto &culto, const QUuid &id)
{
	if (corriendo_)
		return u"Ya hay una automatización en marcha: espera o detenla."_s;
	QString motivo;
	const QList<Paso> pasos = pasosSeguidos(culto, id, &motivo);
	if (!motivo.isEmpty())
		return motivo;
	if (pasos.isEmpty())
		return u"No tiene ningún paso."_s;
	// Todo se mira antes: mejor no empezar que quedarse a medias.
	// Primero lo que no está conectado: no depende de cómo esté nada.
	for (int i = 0; i < pasos.size(); ++i)
		if (const QString falta = noDisponible(mandos_, pasos.at(i)); !falta.isEmpty())
			return u"Paso %1: %2"_s.arg(i + 1).arg(falta);
	for (int i = 0; i < pasos.size(); ++i)
		if (const QString falta = mandos_.revisar(pasos.at(i)); !falta.isEmpty())
			return u"Paso %1: %2"_s.arg(i + 1).arg(falta);
	pasos_ = pasos;
	usaCamara_ = std::ranges::any_of(pasos_, [this](const Paso &p) {
		return p.tipo == TipoPaso::Ptz || p.tipo == TipoPaso::EsperarCamara || p.tipo == TipoPaso::Seguimiento ||
			   p.tipo == TipoPaso::Alternar ||
			   lanzaPtz(p) || mandos_.muestraPtz(p);
	});
	nombre_ = culto.automatizacion(id)->nombre;
	indice_ = 0;
	desde_ = enviada_ = -1;
	corriendo_ = true;
	huella_ = mandos_.alAire();
	if (usaCamara_ && mandos_.tomarCamara)
		mandos_.tomarCamara();
	seguir();
	return {};
}

void Ejecutor::pulso()
{
	if (corriendo_)
		seguir();
}

void Ejecutor::cancelar()
{
	if (!corriendo_)
		return;
	// No se toca nada de lo que hay al aire.
	corriendo_ = false;
	if (alCambiar)
		alCambiar();
}

void Ejecutor::interrumpir(const QString &motivo)
{
	if (!corriendo_)
		return;
	corriendo_ = false;
	terminar(u"«%1» se detuvo: %2"_s.arg(nombre_, motivo));
}

void Ejecutor::ajeno(const std::function<void()> &cambio)
{
	const bool igual = corriendo_ && mandos_.alAire() == huella_;
	cambio();
	if (igual)
		huella_ = mandos_.alAire();
}

bool Ejecutor::camaraLlego(qint64 ahora) const
{
	if (enviada_ >= 0 && ahora - enviada_ < arranqueCamaraMs)
		return false;
	return mandos_.camaraQuieta && mandos_.camaraQuieta();
}

void Ejecutor::seguir()
{
	// Un paso puede hacer que se vuelva a preguntar mientras se hace.
	if (dentro_)
		return;
	dentro_ = true;
	while (corriendo_) {
		if (mandos_.alAire() != huella_) {
			corriendo_ = false;
			terminar(u"«%1» se detuvo: cambiaste lo que está al aire."_s.arg(nombre_));
			break;
		}
		if (indice_ >= pasos_.size()) {
			corriendo_ = false;
			terminar({});
			break;
		}
		const Paso paso = pasos_.at(indice_);
		const qint64 ahora = reloj_();
		const bool ensena = lanzaPtz(paso) || mandos_.muestraPtz(paso);
		// La cámara mandada respondió mal: el paso no se da por hecho.
		if (enviada_ >= 0 && mandos_.falloCamara)
			if (const QString motivo = mandos_.falloCamara(); !motivo.isEmpty()) {
				fallar(motivo);
				break;
			}
		if (paso.tipo == TipoPaso::Esperar) {
			if (desde_ < 0) {
				desde_ = ahora;
				if (alCambiar)
					alCambiar();
			}
			if (ahora - desde_ < paso.ms)
				break;
		} else if (paso.tipo == TipoPaso::EsperarCamara ||
				   (ensena && (enviada_ >= 0 || (mandos_.camaraQuieta && !mandos_.camaraQuieta())))) {
			// La PTZ no se enseña mientras va de camino, se haya puesto la espera o no.
			if (desde_ < 0) {
				desde_ = ahora;
				if (alCambiar)
					alCambiar();
			}
			if (mandos_.falloCamara)
				if (const QString motivo = mandos_.falloCamara(); !motivo.isEmpty()) {
					fallar(motivo);
					break;
				}
			if (!camaraLlego(ahora)) {
				if (ahora - desde_ >= std::max(topeCamaraMs, mandos_.topeCamara ? mandos_.topeCamara() : 0))
					fallar(u"la cámara no llegó a la posición."_s);
				break;
			}
			enviada_ = -1;
			if (paso.tipo != TipoPaso::EsperarCamara) {
				desde_ = -1;
				continue; // Ahora sí se lanza.
			}
		} else if (paso.tipo == TipoPaso::Ptz) {
			QString motivo;
			if (mandos_.ptzAlAire()) {
				motivo = mandos_.taparPtz();
				huella_ = mandos_.alAire();
			}
			if (motivo.isEmpty())
				motivo = mandos_.irAPosicion(paso.texto);
			if (!motivo.isEmpty()) {
				fallar(motivo);
				break;
			}
			enviada_ = ahora;
		} else if (paso.tipo == TipoPaso::Seguimiento) {
			if (const QString motivo = mandos_.seguimiento(paso.activar); !motivo.isEmpty()) {
				fallar(motivo);
				break;
			}
		} else {
			const QString motivo = mandos_.hacer(paso);
			huella_ = mandos_.alAire();
			if (!motivo.isEmpty()) {
				fallar(motivo);
				break;
			}
		}
		desde_ = -1;
		++indice_;
		if (alCambiar)
			alCambiar();
	}
	dentro_ = false;
}

void Ejecutor::fallar(const QString &motivo)
{
	corriendo_ = false;
	QString texto = u"«%1» se detuvo en el paso %2: %3"_s.arg(nombre_).arg(indice_ + 1).arg(motivo);
	if (enviada_ >= 0 && mandos_.ptzAlAire())
		if (const QString otro = mandos_.taparPtz(); !otro.isEmpty())
			texto += u" "_s + otro;
	terminar(texto);
}

void Ejecutor::terminar(const QString &motivo)
{
	if (alCambiar)
		alCambiar();
	if (alTerminar)
		alTerminar(motivo);
}
