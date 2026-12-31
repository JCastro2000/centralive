#include "estilo.h"

#include <QPalette>
#include <QStyle>
#include <QVariant>

using namespace Qt::StringLiterals;

namespace Estilo {

QPalette paleta()
{
	QPalette p;
	p.setColor(QPalette::Window, QColor(0x17, 0x18, 0x1c));
	p.setColor(QPalette::WindowText, QColor(0xe9, 0xea, 0xec));
	p.setColor(QPalette::Base, QColor(0x10, 0x11, 0x15));
	p.setColor(QPalette::Text, QColor(0xff, 0xff, 0xff));
	p.setColor(QPalette::Button, QColor(0x2c, 0x2e, 0x34));
	p.setColor(QPalette::ButtonText, QColor(0xe9, 0xea, 0xec));
	p.setColor(QPalette::Highlight, QColor(0x2f, 0x6f, 0xc4));
	p.setColor(QPalette::HighlightedText, Qt::white);
	return p;
}

QString hoja()
{
	return uR"(
* { font-family: "IBM Plex Sans", "Segoe UI"; font-size: 13px; color: #e9eaec; }
QMainWindow, QDialog, #fondo { background: #17181c; }
#barra, #estado { background: #222328; }
#barra { border-bottom: 1px solid #383a41; }
#estado { border-top: 1px solid #383a41; }
#panel { background: #222328; border-radius: 6px; }
QLabel { background: transparent; }
QLabel[tenue="true"] { color: #a9acb3; }
QLabel#titulo { font-size: 15px; font-weight: 700; }

QPushButton { background: #2c2e34; border: 1px solid #43464e; border-radius: 5px;
	padding: 8px 14px; font-weight: 600; }
QPushButton:hover { background: #363941; }
QPushButton:disabled { color: #6d7077; border-color: #33353b; background: #26272c; }
QPushButton[clase="claro"] { background: #eff0f2; border-color: #eff0f2; color: #17181c; }
QPushButton[clase="claro"]:disabled { background: #6f7176; border-color: #6f7176; color: #222328; }
QPushButton[clase="rojo"] { background: #c8313b; border-color: #c8313b; color: white; }
QPushButton[clase="rojo"]:disabled { background: #4a292d; border-color: #4a292d; color: #9c8487; }
QPushButton[clase="icono"], QPushButton[clase="iconoClaro"] { font-family: "Segoe Fluent Icons", "Segoe MDL2 Assets";
	font-size: 14px; padding: 0; min-width: 32px; min-height: 30px; font-weight: 400; }
QPushButton[clase="iconoClaro"] { background: #eff0f2; color: #17181c; }
QPushButton[clase="previo"] { background: #f0b14f; border-color: #f0b14f; color: #17181c; }
QPushButton[activo="negro"] { background: #c8313b; border-color: #c8313b; color: white; }
#mezclador QPushButton[activo="si"] { background: #eff0f2; color: #17181c; }
#mezclador QPushButton { padding: 0; min-width: 26px; min-height: 22px; }
QFrame#tira { background: #20232b; border: 1px solid #2c303a; border-radius: 8px; }
QFrame#tira[puesta="si"] { border-color: #6db3f2; }
#alerta QPushButton { background: #8f1c25; border-color: #8f1c25; color: white; }
#alerta QPushButton[clase="claro"] { background: white; border-color: white; color: #8f1c25; }
#alerta[grave="no"] QPushButton { background: #5a3a0a; border-color: #5a3a0a; }
QPushButton[activo="sala"] { background: #6db3f2; border-color: #6db3f2; color: #10131a; }
QPushButton[clase="segmento"] { border-radius: 0; padding: 8px 12px; }
QPushButton[clase="cabecera"] { background: rgba(0, 0, 0, 90); border: none; color: white; padding: 3px 8px;
	font-size: 12px; }
QPushButton[clase="cabecera"][activo="negro"] { background: #c8313b; }
#alerta { background: #c8313b; }
#alerta[grave="no"] { background: #8a5a12; }
#alerta QLabel { color: white; }
#secciones QPushButton { text-align: left; border: none; background: transparent; padding: 8px 10px; }
#secciones QPushButton:checked { background: #eff0f2; color: #17181c; }
#bloqueo { border: 1px solid #ff9a1f; border-radius: 6px; padding: 10px; }
QCheckBox:disabled, QLabel:disabled { color: #6d7077; }

#cabecera { border-top-left-radius: 6px; border-top-right-radius: 6px; }
#cabecera QLabel { color: #10131a; }
#cabecera[salida="previo"] { background: #ff9a1f; }
#cabecera[salida="youtube"] { background: #23784a; }
#cabecera[salida="youtube"] QLabel { color: white; }
#cabecera[salida="sala"] { background: #6db3f2; }

QSlider::groove:horizontal { height: 8px; background: #101114; border-radius: 4px; }
QSlider::sub-page:horizontal { background: #eff0f2; border-radius: 4px; }
QSlider::handle:horizontal { width: 14px; margin: -3px 0; border-radius: 7px; background: #eff0f2; }

#recuadro { background: #2c2e34; border: 1px solid #43464e; border-radius: 6px; }
#recuadro[estado="previo"] { border-color: #ff9a1f; }
#recuadro[estado="youtube"] { border-color: #3fa66b; }
#recuadro[estado="sala"] { border-color: #6db3f2; }
#titular { background: #3d424c; border-top-left-radius: 5px; border-top-right-radius: 5px; }
#titular QLabel { font-weight: 700; }
#recuadro[estado="previo"] #titular { background: #ff9a1f; }
#recuadro[estado="previo"] #titular QLabel { color: #10131a; }
#recuadro[estado="youtube"] #titular { background: #23784a; }
#recuadro[estado="sala"] #titular { background: #6db3f2; }
#recuadro[estado="sala"] #titular QLabel { color: #10131a; }
#recuadro QPushButton { border-radius: 0; border: none; border-top: 1px solid #43464e;
	border-right: 1px solid #43464e; padding: 0; min-width: 0; min-height: 30px; }
#recuadro QPushButton[activo="youtube"] { background: #23784a; }
#recuadro QPushButton[activo="sala"] { background: #6db3f2; color: #10131a; }
#recuadro QPushButton[activo="si"] { background: #eff0f2; color: #17181c; }

QScrollArea, QScrollArea > QWidget > QWidget { background: transparent; border: none; }
QScrollBar:vertical { background: transparent; width: 10px; }
QScrollBar::handle:vertical { background: #43464e; border-radius: 5px; min-height: 30px; }
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
QMenu { background: #2c2e34; border: 1px solid #43464e; padding: 4px; }
QMenu::item { padding: 6px 24px; }
QMenu::item:selected { background: #43464e; }
QMenu::item:disabled { color: #6d7077; }
QLineEdit, QPlainTextEdit, QComboBox, QListWidget { background: #101114; border: 1px solid #43464e;
	border-radius: 4px; padding: 5px; }
QAbstractSpinBox { min-height: 30px; }
QComboBox QAbstractItemView { background: #2c2e34; }
QToolTip { background: #101114; color: #e9eaec; border: 1px solid #43464e; }
)"_s;
}

QPushButton *boton(const QString &texto, const char *clase, const QString &ayuda)
{
	auto *b = new QPushButton(texto);
	b->setProperty("clase", QString::fromLatin1(clase));
	b->setToolTip(ayuda);
	b->setFocusPolicy(Qt::NoFocus);
	return b;
}

QPushButton *botonIcono(char16_t icono, const QString &ayuda, const char *clase)
{
	return boton(QString(QChar(icono)), clase, ayuda);
}

void marcar(QWidget *widget, const char *propiedad, const QVariant &valor)
{
	if (widget->property(propiedad) == valor)
		return;
	widget->setProperty(propiedad, valor);
	widget->style()->unpolish(widget);
	widget->style()->polish(widget);
	// Las reglas de los hijos dependen de la propiedad del padre.
	for (QWidget *hijo : widget->findChildren<QWidget *>()) {
		hijo->style()->unpolish(hijo);
		hijo->style()->polish(hijo);
	}
}

QString reloj(qint64 ms)
{
	const qint64 s = ms / 1000;
	return u"%1:%2"_s.arg(s / 60).arg(s % 60, 2, 10, QChar(u'0'));
}

} // namespace Estilo
