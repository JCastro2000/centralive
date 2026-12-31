#pragma once

#include <QPalette>
#include <QColor>
#include <QPushButton>
#include <QString>

class QWidget;

// Colores y formas del boceto aprobado (docs/bocetos/principal.png).
namespace Estilo {

inline const QColor previo(0xff, 0x9a, 0x1f);
inline const QColor youtube(0x23, 0x78, 0x4a);
inline const QColor sala(0x6d, 0xb3, 0xf2);

// Iconos de la fuente de Windows.
namespace Icono {
inline constexpr char16_t reproducir = 0xE768;
inline constexpr char16_t pausar = 0xE769;
inline constexpr char16_t sonido = 0xE767;
inline constexpr char16_t silencio = 0xE74F;
inline constexpr char16_t repetir = 0xE8EE;
inline constexpr char16_t ajustes = 0xE713;
inline constexpr char16_t quitar = 0xE711;
inline constexpr char16_t deshacer = 0xE7A7;
inline constexpr char16_t rehacer = 0xE7A6;
inline constexpr char16_t inicio = 0xE892;
inline constexpr char16_t atras = 0xEB9E;
inline constexpr char16_t adelante = 0xEB9D;
inline constexpr char16_t monitor = 0xE7F4;
inline constexpr char16_t audifonos = 0xE7F6;
inline constexpr char16_t mas = 0xE712;
inline constexpr char16_t guardar = 0xE74E;
inline constexpr char16_t telefono = 0xE8EA;
} // namespace Icono

QString hoja();
// Para lo que la hoja no dibuja, como las casillas: sin ella no se distingue la marca.
QPalette paleta();
// Botón sin foco de teclado; «clase» elige su aspecto en la hoja.
QPushButton *boton(const QString &texto, const char *clase = "", const QString &ayuda = {});
QPushButton *botonIcono(char16_t icono, const QString &ayuda, const char *clase = "icono");
// Cambia una propiedad que usa la hoja de estilo y vuelve a aplicarla.
void marcar(QWidget *widget, const char *propiedad, const QVariant &valor);
QString reloj(qint64 ms); // m:ss

} // namespace Estilo
