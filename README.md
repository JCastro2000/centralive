# Centralive

Programa para transmitir en vivo y proyectar en la sala desde un solo PC, con cámaras, videos, letras, audio y YouTube en una misma ventana. Pensado para iglesias, sobre el motor de [OBS Studio](https://github.com/obsproject/obs-studio) sin modificar.

- **Versión base:** OBS Studio 33.0.3
- **Plataforma:** Windows x64
- **Estado:** en desarrollo, todavía sin versión para descargar. Las funciones pedidas están hechas, salvo el canal de YouTube con su lista de preparación, que está en marcha. Probado dentro del PC con aparatos simulados; falta la prueba en la iglesia con cámaras, mesa, proyector, teléfonos y YouTube reales

## Carpetas

| Carpeta | Contenido |
|---|---|
| `obs-studio/` | Motor de OBS, sin modificar. |
| `app/` | El programa: ventana propia, bóveda, salidas, himnos, avisos y audio. |
| `ayudantes/` | Procesos separados: el que detecta personas para el seguimiento. |
| `plugins/` | Fuentes o filtros propios, si hacen falta. |
| `recursos/` | Iconos y logos. Los himnarios y Biblias los carga cada persona. |
| `scripts/` | Automatización: compilar, empaquetar, publicar. |
| `instalador/` | Configuración del instalador y de las actualizaciones. |
| `pruebas/` | Comprobaciones para la iglesia y simuladores. |
| `docs/` | Requisitos, arquitectura, plan, bocetos y compilación. |

## Por dónde empezar

1. Lee qué hará el programa en [docs/REQUISITOS.md](docs/REQUISITOS.md), [docs/SEGUIMIENTO_CAMARA.md](docs/SEGUIMIENTO_CAMARA.md) y [docs/AUDIO.md](docs/AUDIO.md).
2. Mira cómo está hecho en [docs/ARQUITECTURA.md](docs/ARQUITECTURA.md) y el orden de trabajo en [docs/PLAN.md](docs/PLAN.md).
3. Prepara el equipo con [docs/COMPILAR.md](docs/COMPILAR.md).
4. Mira cómo llegarán las versiones a cada PC en [docs/ACTUALIZACIONES.md](docs/ACTUALIZACIONES.md).

Los cambios de cada versión se anotan en [CHANGELOG.md](CHANGELOG.md).

## Licencia

OBS Studio se distribuye bajo GPL v2 o posterior, y este programa también. Si entregas el programa a otras personas, debes ofrecerles el código fuente. Este proyecto no es oficial ni está respaldado por OBS Project.
