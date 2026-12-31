#pragma once

// La clave pública con la que se comprueba la firma de version.json: la escribe
// «scripts/firmar-actualizacion.ps1 -CrearClaves» (ver docs/ACTUALIZACIONES.md). Vacía:
// esta copia del programa no descarga ni instala actualizaciones. La clave privada no va
// nunca en el proyecto.
inline constexpr const char *clavePublicaActualizaciones = "";
