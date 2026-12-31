# Actualizaciones

El programa ya sabe actualizarse. El repositorio donde se publica es <https://github.com/JCastro2000/centralive>, público. Falta compilar el instalador con Inno Setup y publicar la primera versión.

## Lo que ya hace el programa

- La dirección se pone en Configuración, Actualizaciones. Vacía (como viene), no consulta nada. Solo `https`.
- Allí se publica `version.json` (`version`, `url`, `sha256`, `tamano`, `notas`) junto al instalador; lo escribe `instalador/armar.ps1 -Instalador <exe>`.
- Solo ofrece versiones más nuevas. Comprueba tamaño y SHA-256 al descargar y otra vez antes de ejecutar; lo alterado o cortado se borra.
- Se instala al cerrar el programa, nunca mientras transmite o graba. Los instaladores anteriores se guardan en `%APPDATA%\Centralive\actualizaciones` para poder volver.

## Firma de las versiones

Además del SHA-256, `version.json` va firmado (ECDSA P-256, con lo que trae Windows) y el programa lleva dentro la clave pública. Así, quien se apodere del repositorio no puede publicar una versión que el programa acepte.

**La clave pública viene vacía** (`app/ventana/clave_actualizaciones.h`): mientras siga así, el programa no descarga ni instala nada. Para activarlo, una sola vez:

1. `scripts\firmar-actualizacion.ps1 -CrearClaves`. La privada queda en `%USERPROFILE%\Centralive-claves`, fuera del proyecto. Guarda una copia segura: si se pierde, habrá que reinstalar a mano en cada PC.
2. Copia la línea `PUBLICA=…` en `clave_actualizaciones.h`, compila e instala esa versión a mano.

En cada publicación:

1. `instalador\armar.ps1 -Instalador <exe>` escribe `version.json`.
2. `scripts\firmar-actualizacion.ps1 -Firmar <version.json>` escribe `version.json.firma`.
3. Se suben los tres archivos juntos.

Para volver a la versión anterior, el instalador guardado se comprueba contra la huella (`.sha256`) anotada al descargarlo o al instalarlo a mano. Esa nota y el instalador están en la misma carpeta del usuario: detecta archivos dañados o cambiados por error, no a alguien que ya controle el PC.

## De este proyecto a mis PC

1. Los cambios se suben a <https://github.com/JCastro2000/centralive>.
2. Se marca una versión (por ejemplo `v1.0.0`) y GitHub Actions compila el instalador.
3. El instalador se publica en GitHub Releases.
4. El programa de cada PC consulta si hay una versión nueva y la ofrece.

El actualizador original de OBS pertenece a su ventana, que aquí no se usa, así que no puede instalar el OBS oficial encima.

El repositorio es público: los PC descargan sin ninguna credencial.

### Qué no se sube

Himnos, Biblias, claves, ajustes de cada PC y la clave privada de las actualizaciones. Guarda aparte una copia de `recursos/himnario/`, porque no está en GitHub.

## Del motor de OBS a este proyecto

`obs-studio/` es el código oficial sin modificar, fijado en una versión. Para actualizarlo se cambia a la nueva versión estable, se compila, se repiten las pruebas de [PLAN.md](PLAN.md) y recién entonces se publica. Al no haber cambios propios dentro, no hace falta un fork ni fusionar nada.
