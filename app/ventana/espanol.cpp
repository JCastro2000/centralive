#include "espanol.h"

#include <QCoreApplication>
#include <QHash>
#include <QTranslator>

using namespace Qt::StringLiterals;

namespace {

class Espanol : public QTranslator {
public:
	using QTranslator::QTranslator;
	bool isEmpty() const override { return false; }

	QString translate(const char *contexto, const char *texto, const char *, int) const override
	{
		static const QHash<QByteArray, QString> textos{
			// Botones estándar.
			{"OK", u"Aceptar"_s},
			{"&OK", u"&Aceptar"_s},
			{"Save", u"Guardar"_s},
			{"&Save", u"&Guardar"_s},
			{"Save All", u"Guardar todo"_s},
			{"Open", u"Abrir"_s},
			{"&Open", u"&Abrir"_s},
			{"Yes", u"Sí"_s},
			{"&Yes", u"&Sí"_s},
			{"Yes to &All", u"Sí a &todo"_s},
			{"No", u"No"_s},
			{"&No", u"&No"_s},
			{"N&o to All", u"N&o a todo"_s},
			{"Abort", u"Anular"_s},
			{"Retry", u"Reintentar"_s},
			{"Ignore", u"Ignorar"_s},
			{"Close", u"Cerrar"_s},
			{"&Close", u"&Cerrar"_s},
			{"Cancel", u"Cancelar"_s},
			{"&Cancel", u"&Cancelar"_s},
			{"Discard", u"Descartar"_s},
			{"Help", u"Ayuda"_s},
			{"Apply", u"Aplicar"_s},
			{"Reset", u"Restablecer"_s},
			{"Restore Defaults", u"Valores predeterminados"_s},
			{"Don't Save", u"No guardar"_s},
			{"Show Details...", u"Ver detalles…"_s},
			{"Hide Details...", u"Ocultar detalles…"_s},
			// El menú de los campos de texto y de números.
			{"&Undo", u"&Deshacer"_s},
			{"&Redo", u"&Rehacer"_s},
			{"Cu&t", u"Cor&tar"_s},
			{"&Copy", u"&Copiar"_s},
			{"&Paste", u"&Pegar"_s},
			{"Delete", u"Eliminar"_s},
			{"Select All", u"Seleccionar todo"_s},
			{"&Select All", u"&Seleccionar todo"_s},
			{"Copy &Link Location", u"Copiar el en&lace"_s},
			{"&Step up", u"&Subir"_s},
			{"Step &down", u"&Bajar"_s},
			// Barras de desplazamiento.
			{"Scroll here", u"Ir aquí"_s},
			{"Top", u"Arriba del todo"_s},
			{"Bottom", u"Abajo del todo"_s},
			{"Left edge", u"Borde izquierdo"_s},
			{"Right edge", u"Borde derecho"_s},
			{"Page up", u"Una página arriba"_s},
			{"Page down", u"Una página abajo"_s},
			{"Page left", u"Una página a la izquierda"_s},
			{"Page right", u"Una página a la derecha"_s},
			{"Scroll up", u"Subir"_s},
			{"Scroll down", u"Bajar"_s},
			{"Scroll left", u"A la izquierda"_s},
			{"Scroll right", u"A la derecha"_s},
			// Selector de color.
			{"Select Color", u"Elegir color"_s},
			{"&Basic colors", u"Colores &básicos"_s},
			{"&Custom colors", u"Colores &propios"_s},
			{"&Add to Custom Colors", u"&Añadir a los propios"_s},
			{"&Pick Screen Color", u"&Tomar de la pantalla"_s},
			{"Hu&e:", u"&Tono:"_s},
			{"&Sat:", u"&Saturación:"_s},
			{"&Val:", u"&Valor:"_s},
			{"&Red:", u"&Rojo:"_s},
			{"&Green:", u"V&erde:"_s},
			{"Bl&ue:", u"A&zul:"_s},
			{"A&lpha channel:", u"&Opacidad:"_s},
			{"&HTML:", u"&HTML:"_s},
			{"Cursor at %1, %2\nPress ESC to cancel", u"Puntero en %1, %2\nEsc para cancelar"_s},
			// Campo de teclas.
			{"Press shortcut", u"Pulsa las teclas"_s},
			{"%1, ...", u"%1, …"_s},
		};
		// Los del programa no pasan por aquí: ya están en español.
		if (!contexto || *contexto != 'Q')
			return {};
		return textos.value(QByteArray::fromRawData(texto, qstrlen(texto)));
	}
};

} // namespace

void ponerQtEnEspanol(QCoreApplication &aplicacion)
{
	aplicacion.installTranslator(new Espanol(&aplicacion));
}
