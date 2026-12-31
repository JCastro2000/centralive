# Instalador y distribución

- `armar.ps1`: arma la carpeta que se reparte y el ZIP para USB, sin pruebas, `.pdb`,
  himnario, Biblias ni claves; incluye las bibliotecas de Visual C++ y falla si alguna
  importación de un `.exe` o `.dll` no está en el paquete ni en Windows, o si queda una
  ruta de este PC.
- `transmision.iss`: instalador para Inno Setup (atajo, desinstalar sin borrar los datos
  salvo que se pida, no instala con el programa abierto). **Todavía no se ha compilado**:
  Inno Setup no está instalado.
- `programas.txt`: qué ejecutables van. Uno que no esté declarado, o uno obligatorio que
  falte, detiene el armado.
- `probar-paquete.ps1` (`turno.ps1 <rama> paquete`): abre el ZIP desde otra carpeta, con
  un PATH mínimo, y comprueba de dónde se carga cada biblioteca.
- `LEEME.txt` y `TERCEROS.txt`: van dentro del paquete.

Las actualizaciones las busca el programa en la dirección puesta en Configuración,
Actualizaciones (vacía: no consulta nada). Allí se publica `version.json` junto al
instalador; lo escribe `armar.ps1 -Instalador <exe>`. Ver
[docs/ACTUALIZACIONES.md](../docs/ACTUALIZACIONES.md).

Los instaladores generados no se guardan aquí.
