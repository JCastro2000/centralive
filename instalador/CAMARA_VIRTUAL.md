# Registro de la cámara virtual

El programa usa la cámara virtual del motor (`win-dshow`). Registrarla pide permisos de administrador; el programa nunca lo hace. El instalador actual (`transmision.iss`) se instala sin administrador y **todavía no la registra**: funciona si el PC ya tiene la de OBS, o registrándola a mano con las órdenes de abajo.

Archivos, dentro de la carpeta instalada:

- `core\win-dshow\data\obs-virtualcam-module64.dll` (programas de 64 bits)
- `core\win-dshow\data\obs-virtualcam-module32.dll` (programas de 32 bits)

## No chocar con un OBS instalado

El motor se compiló con el mismo identificador que OBS Studio (`{A3FCE0F5-3493-419F-958A-ABA1250EC20B}`). Registrar el nuestro encima quitaría la cámara al OBS del usuario. Por eso se mira cada arquitectura por separado antes de registrar:

| Arquitectura | Clave |
|---|---|
| 64 bits | `HKLM\SOFTWARE\Classes\CLSID\{A3FCE0F5-3493-419F-958A-ABA1250EC20B}\InprocServer32` |
| 32 bits | `HKLM\SOFTWARE\Classes\WOW6432Node\CLSID\{A3FCE0F5-3493-419F-958A-ABA1250EC20B}\InprocServer32` |

Si la clave ya existe y el archivo al que apunta está en disco, no se registra: el programa funciona con la de OBS, que habla igual.

## Registrar (instalación)

Solo para la arquitectura sin clave:

    "%SystemRoot%\System32\regsvr32.exe" /i /s "{app}\core\win-dshow\data\obs-virtualcam-module64.dll"
    "%SystemRoot%\SysWOW64\regsvr32.exe" /i /s "{app}\core\win-dshow\data\obs-virtualcam-module32.dll"

## Retirar (desinstalación)

Solo si `InprocServer32` de esa arquitectura apunta a un archivo dentro de `{app}`; si apunta a otra carpeta, no se toca:

    "%SystemRoot%\System32\regsvr32.exe" /u /s "{app}\core\win-dshow\data\obs-virtualcam-module64.dll"
    "%SystemRoot%\SysWOW64\regsvr32.exe" /u /s "{app}\core\win-dshow\data\obs-virtualcam-module32.dll"

## Límite conocido

Si OBS se desinstala después de instalar este programa, retira el registro y la cámara virtual deja de estar disponible: hay que reinstalar este programa. Si OBS se instala después, su instalador registra la suya encima y el programa sigue funcionando.
