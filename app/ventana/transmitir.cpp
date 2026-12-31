#include "transmitir.h"

#include "estilo.h"

#include <QCheckBox>
#include <QDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QPointer>
#include <QScrollArea>
#include <QVBoxLayout>

#include <memory>

using namespace Qt::StringLiterals;

bool antesDeTransmitir(QWidget *parent, const std::function<QList<Comprobacion>()> &comprobar,
					   const QString &accion, bool &grabar)
{
	QDialog dialogo(parent);
	dialogo.setObjectName(u"antesDeTransmitir"_s);
	dialogo.setWindowTitle(u"Antes de transmitir"_s);
	dialogo.resize(560, 700);
	auto *todo = new QVBoxLayout(&dialogo);
	todo->setContentsMargins(16, 16, 16, 16);
	auto *titulo = new QLabel(u"Antes de transmitir"_s);
	titulo->setStyleSheet(u"font-size: 18px; font-weight: 700;"_s);
	todo->addWidget(titulo);
	auto *zona = new QScrollArea;
	zona->setWidgetResizable(true);
	todo->addWidget(zona, 1);

	auto *casilla = new QCheckBox(u"Grabar también en este PC"_s);
	casilla->setObjectName(u"grabarTambien"_s);
	casilla->setChecked(grabar);
	todo->addWidget(casilla);

	auto *botones = new QHBoxLayout;
	auto *cancelar = Estilo::boton(u"Cancelar"_s);
	auto *otra = Estilo::boton(u"Probar de nuevo"_s);
	auto *empezar = Estilo::boton(accion, "rojo");
	empezar->setObjectName(u"empezar"_s);
	botones->addWidget(cancelar);
	botones->addStretch();
	botones->addWidget(otra);
	botones->addWidget(empezar);
	todo->addLayout(botones);

	std::function<void()> despues;
	// Cambia en cada vuelta: las respuestas de la anterior ya no valen.
	auto vuelta = std::make_shared<int>(0);
	const auto rellenar = [&] {
		auto *lista = new QWidget;
		auto *filas = new QVBoxLayout(lista);
		filas->setContentsMargins(0, 0, 0, 0);
		const int esta = ++*vuelta;
		auto pendientes = std::make_shared<int>(0);
		auto puede = std::make_shared<bool>(true);
		QList<std::function<void()>> pruebas;
		for (const Comprobacion &c : comprobar()) {
			auto *marco = new QFrame;
			marco->setObjectName(u"comprobacion"_s);
			auto *fila = new QHBoxLayout(marco);
			auto *punto = new QLabel(u"●"_s);
			fila->addWidget(punto);
			auto *textos = new QVBoxLayout;
			auto *nombre = new QLabel(c.titulo);
			nombre->setStyleSheet(u"font-weight: 700;"_s);
			auto *detalle = new QLabel;
			detalle->setProperty("tenue", true);
			detalle->setWordWrap(true);
			textos->addWidget(nombre);
			textos->addWidget(detalle);
			fila->addLayout(textos, 1);
			QPushButton *ir = nullptr;
			if (!c.boton.isEmpty()) {
				ir = Estilo::boton(c.boton);
				ir->setObjectName(c.titulo);
				QObject::connect(ir, &QPushButton::clicked, &dialogo, [&, accionIr = c.ir] {
					despues = accionIr;
					dialogo.reject();
				});
				fila->addWidget(ir);
			}
			marco->setProperty("titulo", c.titulo);
			filas->addWidget(marco);
			const auto pintar = [marco, punto, detalle, ir, opcional = c.opcional](bool bien, const QString &texto) {
				marco->setStyleSheet(
					u"#comprobacion { background: #2c2e34; border: 1px solid %1; border-radius: 5px; }"_s.arg(
						bien ? u"#43464e"_s : u"#ff9a1f"_s));
				punto->setStyleSheet(u"color: %1;"_s.arg(bien ? u"#5ec28a"_s : u"#ff9a1f"_s));
				detalle->setText(texto);
				marco->setProperty("bien", bien);
				if (ir)
					ir->setVisible(!bien || opcional);
			};
			if (!c.probar) {
				pintar(c.bien, c.detalle);
				*puede &= c.bien || !c.imprescindible;
				continue;
			}
			pintar(true, u"Comprobando…"_s);
			++*pendientes;
			const bool imprescindible = c.imprescindible;
			pruebas.append([=, probar = c.probar, viva = QPointer<QFrame>(marco)] {
				probar([=, guardada = std::weak_ptr<int>(vuelta)](bool bien, const QString &texto) {
					const auto actual = guardada.lock();
					if (!actual || *actual != esta || !viva)
						return;
					pintar(bien, texto);
					*puede &= bien || !imprescindible;
					if (--*pendientes == 0)
						empezar->setEnabled(*puede);
				});
			});
		}
		filas->addStretch();
		zona->setWidget(lista);
		empezar->setEnabled(*pendientes == 0 && *puede);
		for (const auto &probar : pruebas)
			probar();
	};
	QObject::connect(cancelar, &QPushButton::clicked, &dialogo, &QDialog::reject);
	QObject::connect(otra, &QPushButton::clicked, &dialogo, rellenar);
	QObject::connect(empezar, &QPushButton::clicked, &dialogo, &QDialog::accept);
	rellenar();

	const bool aceptado = dialogo.exec() == QDialog::Accepted;
	grabar = casilla->isChecked();
	if (despues)
		despues();
	return aceptado;
}
