# Biblioteca del motor, ventana y pruebas que necesitan libobs.

file(GLOB deps_obs LIST_DIRECTORIES true "${MOTOR_DIR}/.deps/obs-deps-2*-x64")
file(GLOB deps_qt LIST_DIRECTORIES true "${MOTOR_DIR}/.deps/obs-deps-qt6-*-x64")
set(MOTOR_DEPS "${deps_obs}" CACHE PATH "Dependencias de OBS")
set(MOTOR_DEPS_QT "${deps_qt}" CACHE PATH "Qt de las dependencias de OBS")
set(rundir "${MOTOR_COMPILACION}/rundir/${MOTOR_CONFIG}")

list(APPEND CMAKE_PREFIX_PATH "${MOTOR_DEPS}" "${MOTOR_DEPS_QT}")
list(APPEND CMAKE_MODULE_PATH "${MOTOR_DIR}/cmake/finders")
set(libobs_DIR "${MOTOR_COMPILACION}/libobs" CACHE PATH "" FORCE)
set(w32-pthreads_DIR "${MOTOR_COMPILACION}/deps/w32-pthreads" CACHE PATH "" FORCE)
find_package(libobs REQUIRED)
find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Network)

# El programa queda con la misma disposición que OBS: bin/64bit, core y data. El motor
# busca sus módulos, sus datos y sus programas auxiliares a partir de ahí.
set(programa "${CMAKE_BINARY_DIR}/programa")
set(bin "${programa}/bin/64bit$<0:>")

# Cada .exe y .dll solo dice el nombre de su .pdb, no la carpeta de este PC.
add_link_options(/PDBALTPATH:%_PDB%)
# C++/WinRT anotaría en cada error la ruta del archivo en este PC.
add_compile_definitions(WINRT_NO_SOURCE_LOCATION)

add_custom_target(copiar_motor
  COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different "${rundir}/bin/64bit" "${programa}/bin/64bit"
  COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different "${rundir}/data/libobs" "${programa}/data/libobs"
  VERBATIM)
foreach(modulo image-source obs-text obs-ffmpeg win-dshow win-wasapi obs-filters obs-transitions
    obs-x264 obs-nvenc obs-outputs obs-browser)
  add_custom_command(TARGET copiar_motor POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different "${rundir}/core/${modulo}" "${programa}/core/${modulo}"
    VERBATIM)
endforeach()

enable_language(C)
add_library(motor STATIC motor/aviso.cpp motor/clave.cpp motor/emision.cpp motor/extras.cpp motor/foto.cpp motor/motor.cpp motor/pantallas.cpp motor/pdf.cpp motor/rotulo.cpp motor/sonido.cpp
  motor/vigia_imagen.cpp
  "${MOTOR_DIR}/plugins/win-capture/cursor-capture.c")
target_include_directories(motor PRIVATE "${MOTOR_DIR}/plugins/win-capture")
target_include_directories(motor PUBLIC motor)
target_link_libraries(motor PUBLIC nucleo OBS::libobs Qt6::Core Qt6::Gui PRIVATE crypt32 ole32 avrt)
add_executable(convertir_pdf motor/convertir_pdf.cpp)
target_link_libraries(convertir_pdf PRIVATE windowsapp)
add_dependencies(motor convertir_pdf)
add_executable(convertir_oficina motor/convertir_oficina.cpp)
target_link_libraries(convertir_oficina PRIVATE ole32 oleaut32)
add_dependencies(motor convertir_oficina)
# La lectura de fotos, con lo que trae Windows, en su propio proceso.
add_executable(leer_foto motor/leer_foto.cpp)
target_link_libraries(leer_foto PRIVATE windowsapp)
add_dependencies(motor leer_foto)
# Las cabeceras de libobs tienen avisos que no son nuestros.
target_compile_options(motor PUBLIC /external:anglebrackets /external:W0)
add_dependencies(motor copiar_motor)

# El servidor de los teléfonos y las descargas: sin ventana ni motor, para probarlos aparte.
add_library(red STATIC red/direcciones.cpp red/imagen.cpp red/servidor.cpp red/proxy.cpp red/descargador.cpp
  red/herramientas.cpp web/pagina.qrc
  red/youtube.cpp red/canal_youtube.cpp red/miniatura.cpp)
set_target_properties(red PROPERTIES AUTORCC ON)
target_include_directories(red PUBLIC red)
target_link_libraries(red PUBLIC nucleo Qt6::Core Qt6::Gui Qt6::Network PRIVATE windowscodecs ole32)

# yt-dlp usa ffmpeg para unir imagen y sonido; Qt, sus complementos para HTTPS y para JPG.
add_custom_command(TARGET copiar_motor POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${MOTOR_DEPS}/bin/ffmpeg.exe" "${MOTOR_DEPS}/bin/ffprobe.exe"
    "${programa}/bin/64bit"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${programa}/bin/64bit/tls"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${MOTOR_DEPS_QT}/plugins/tls/qschannelbackend.dll"
    "${programa}/bin/64bit/tls"
  VERBATIM)

# El control de la cámara PTZ por la red. No usa libobs.
add_library(camara STATIC motor/camara.cpp motor/enlace_ptz.cpp)
target_include_directories(camara PUBLIC motor)
target_link_libraries(camara PUBLIC nucleo Qt6::Network PRIVATE ws2_32)
# Para la cámara si el programa muere de golpe mientras la mueve. Sin ventana ni libobs.
add_executable(guardian_ptz WIN32 motor/guardian_ptz.cpp motor/enlace_ptz.cpp)
target_link_libraries(guardian_ptz PRIVATE nucleo Qt6::Network ws2_32)
add_dependencies(camara guardian_ptz)

# Todo lo de la ventana menos su arranque, para poder probarlo.
add_library(interfaz STATIC
  ventana/boveda.cpp
  ventana/culto_panel.cpp ventana/culto_dialogos.cpp
  ventana/camara_control.cpp ventana/camara_alternar.cpp
  ventana/camara_pagina.cpp ventana/cierres.cpp
  ventana/mezclador.cpp
  ventana/configurar.cpp
  ventana/dialogos.cpp
  ventana/editor.cpp
  ventana/ejemplo.cpp
  ventana/espanol.cpp
  ventana/extras.cpp
  ventana/estilo.cpp
  ventana/filtros.cpp
  ventana/instancia.cpp ventana/nombre.cpp
  ventana/monitor.cpp ventana/letra_panel.cpp ventana/biblia_panel.cpp ventana/patente.cpp ventana/teclado.cpp
  ventana/nuevos.cpp
  ventana/propiedades.cpp
  ventana/sala.cpp ventana/sala_ventana.cpp
  ventana/telefonos.cpp
  ventana/telefonos_dialogos.cpp
  ventana/transmitir.cpp
  ventana/preparacion.cpp ventana/canal_pagina.cpp ventana/canal_dialogos.cpp ventana/canal_guia.qrc
  ventana/actualizador.cpp ventana/firma.cpp ventana/asistente.cpp ventana/midi_entrada.cpp ventana/vista.cpp
  ventana/ventana.cpp ventana/web_aviso.cpp ventana/retorno.cpp)
set_target_properties(interfaz PROPERTIES AUTORCC ON)
target_include_directories(interfaz PUBLIC ventana)
target_compile_definitions(interfaz PRIVATE VERSION_PROGRAMA="${PROJECT_VERSION}")
target_link_libraries(interfaz PUBLIC motor camara red Qt6::Widgets Qt6::Network PRIVATE winmm bcrypt dwmapi)
# Solo para «--ejemplo»: en un archivo aparte, para que el programa no lleve rutas de este PC.
file(WRITE "${programa}/bin/64bit/ffmpeg_ejemplo.txt" "${MOTOR_DEPS}/bin/ffmpeg.exe")

add_executable(centralive WIN32 ventana/main.cpp)
target_link_libraries(centralive PRIVATE interfaz psapi)

add_executable(pruebas_inicio pruebas/pruebas_inicio.cpp)
target_link_libraries(pruebas_inicio PRIVATE interfaz bcrypt)
# Para probar que lo que firma el script lo acepta el programa.
target_compile_definitions(pruebas_inicio PRIVATE PROYECTO="${CMAKE_CURRENT_SOURCE_DIR}/..")
target_compile_definitions(pruebas_inicio PRIVATE FFMPEG="${MOTOR_DEPS}/bin/ffmpeg.exe")
add_dependencies(pruebas_inicio centralive)
set_target_properties(pruebas_inicio PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${bin}")

add_executable(pruebas_ventana pruebas/pruebas_ventana.cpp)
target_link_libraries(pruebas_ventana PRIVATE interfaz)
target_compile_definitions(pruebas_ventana PRIVATE FFMPEG="${MOTOR_DEPS}/bin/ffmpeg.exe")
add_dependencies(pruebas_ventana centralive)

add_executable(pruebas_transmision pruebas/pruebas_transmision.cpp)
target_link_libraries(pruebas_transmision PRIVATE interfaz)
target_compile_definitions(pruebas_transmision PRIVATE
  FFMPEG="${MOTOR_DEPS}/bin/ffmpeg.exe" FFPROBE="${MOTOR_DEPS}/bin/ffprobe.exe")
add_dependencies(pruebas_transmision centralive)

add_executable(pruebas_retorno pruebas/pruebas_retorno.cpp)
target_link_libraries(pruebas_retorno PRIVATE interfaz pdh)
target_compile_definitions(pruebas_retorno PRIVATE FFMPEG="${MOTOR_DEPS}/bin/ffmpeg.exe")
add_dependencies(pruebas_retorno centralive)

add_executable(pruebas_editor pruebas/pruebas_editor.cpp)
target_link_libraries(pruebas_editor PRIVATE interfaz)
target_compile_definitions(pruebas_editor PRIVATE FFMPEG="${MOTOR_DEPS}/bin/ffmpeg.exe")
add_dependencies(pruebas_editor centralive)

add_executable(pruebas_tipos pruebas/pruebas_tipos.cpp)
target_link_libraries(pruebas_tipos PRIVATE interfaz)
target_compile_definitions(pruebas_tipos PRIVATE FFMPEG="${MOTOR_DEPS}/bin/ffmpeg.exe")
add_dependencies(pruebas_tipos centralive)

add_executable(pruebas_cambios pruebas/pruebas_cambios.cpp)
target_link_libraries(pruebas_cambios PRIVATE interfaz)
target_compile_definitions(pruebas_cambios PRIVATE FFMPEG="${MOTOR_DEPS}/bin/ffmpeg.exe")
add_dependencies(pruebas_cambios centralive)

add_executable(pruebas_apoyo pruebas/pruebas_apoyo.cpp)
target_link_libraries(pruebas_apoyo PRIVATE interfaz)
target_compile_definitions(pruebas_apoyo PRIVATE FFMPEG="${MOTOR_DEPS}/bin/ffmpeg.exe")
add_dependencies(pruebas_apoyo centralive)

add_executable(pruebas_himnos pruebas/pruebas_himnos.cpp)
target_link_libraries(pruebas_himnos PRIVATE interfaz psapi)
# El himnario de verdad, si está: fuera de Git.
target_compile_definitions(pruebas_himnos PRIVATE FFMPEG="${MOTOR_DEPS}/bin/ffmpeg.exe"
  HIMNARIO="${CMAKE_CURRENT_SOURCE_DIR}/../recursos/himnario/himnos.json")
add_dependencies(pruebas_himnos centralive)

add_executable(pruebas_camara pruebas/pruebas_camara.cpp)
target_link_libraries(pruebas_camara PRIVATE interfaz)
target_compile_definitions(pruebas_camara PRIVATE FFMPEG="${MOTOR_DEPS}/bin/ffmpeg.exe")
add_dependencies(pruebas_camara centralive)

add_executable(pruebas_fuentes pruebas/pruebas_fuentes.cpp)
target_link_libraries(pruebas_fuentes PRIVATE interfaz Qt6::Network)
target_compile_definitions(pruebas_fuentes PRIVATE FFMPEG="${MOTOR_DEPS}/bin/ffmpeg.exe")
add_dependencies(pruebas_fuentes centralive)

add_executable(pruebas_audio pruebas/pruebas_audio.cpp)
target_link_libraries(pruebas_audio PRIVATE interfaz)
target_compile_definitions(pruebas_audio PRIVATE FFMPEG="${MOTOR_DEPS}/bin/ffmpeg.exe")
add_dependencies(pruebas_audio centralive)

add_executable(pruebas_extras pruebas/pruebas_extras.cpp)
target_link_libraries(pruebas_extras PRIVATE interfaz Qt6::Network psapi)
target_compile_definitions(pruebas_extras PRIVATE
  FFMPEG="${MOTOR_DEPS}/bin/ffmpeg.exe" FFPROBE="${MOTOR_DEPS}/bin/ffprobe.exe")
add_dependencies(pruebas_extras centralive)
add_executable(pruebas_culto pruebas/pruebas_culto.cpp)
target_link_libraries(pruebas_culto PRIVATE interfaz)
target_compile_definitions(pruebas_culto PRIVATE FFMPEG="${MOTOR_DEPS}/bin/ffmpeg.exe")
add_dependencies(pruebas_culto centralive)

add_executable(pruebas_telefonos pruebas/pruebas_telefonos.cpp)
target_link_libraries(pruebas_telefonos PRIVATE interfaz)
target_compile_definitions(pruebas_telefonos PRIVATE FFMPEG="${MOTOR_DEPS}/bin/ffmpeg.exe")
add_dependencies(pruebas_telefonos centralive ytdlp_falso leer_foto)

# El servidor y las descargas, sin ventanas, motor ni internet.
add_executable(pruebas_red pruebas/pruebas_red.cpp)
target_link_libraries(pruebas_red PRIVATE red)
add_executable(ytdlp_falso pruebas/ytdlp_falso.cpp)
target_link_libraries(ytdlp_falso PRIVATE Qt6::Core)
add_dependencies(pruebas_red copiar_motor ytdlp_falso)

# El canal de YouTube contra uno fingido en 127.0.0.1: sin ventanas ni motor.
add_executable(pruebas_canal pruebas/pruebas_canal.cpp motor/clave.cpp)
target_link_libraries(pruebas_canal PRIVATE red crypt32)
target_include_directories(pruebas_canal PRIVATE motor)
add_dependencies(pruebas_canal copiar_motor)
set_target_properties(pruebas_canal PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${bin}")
add_test(NAME pruebas_canal COMMAND pruebas_canal)
set_tests_properties(pruebas_canal PROPERTIES TIMEOUT 120)

add_executable(pruebas_preparacion pruebas/pruebas_preparacion.cpp)
target_link_libraries(pruebas_preparacion PRIVATE interfaz)
target_compile_definitions(pruebas_preparacion PRIVATE FFMPEG="${MOTOR_DEPS}/bin/ffmpeg.exe")
add_dependencies(pruebas_preparacion centralive lanzador)
set_target_properties(pruebas_preparacion PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${bin}")

# Larga: se corre a mano, no con CTest.
add_executable(resistencia pruebas/resistencia.cpp)
target_link_libraries(resistencia PRIVATE interfaz psapi)
target_compile_definitions(resistencia PRIVATE FFMPEG="${MOTOR_DEPS}/bin/ffmpeg.exe")
add_dependencies(resistencia centralive)

add_executable(medir_arrastre pruebas/medir_arrastre.cpp)
target_link_libraries(medir_arrastre PRIVATE interfaz)
add_dependencies(medir_arrastre centralive)

# Las pruebas que abren ventanas van en un escritorio aparte que no se ve.
add_executable(lanzador pruebas/lanzador.cpp)
# Deja constancia de los cierres de golpe del programa: su depurador, sin ventana.
add_executable(vigilante WIN32 motor/vigilante.cpp)
target_link_libraries(vigilante PRIVATE shell32)
# Ver motor/salida_navegador.cpp.
add_library(salida_navegador SHARED motor/salida_navegador.cpp)
set_target_properties(salida_navegador vigilante PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${bin}")
add_dependencies(motor salida_navegador)
add_executable(pruebas_escritorio pruebas/pruebas_escritorio.cpp)
target_include_directories(pruebas_escritorio PRIVATE ventana)

add_executable(pruebas_motor pruebas/pruebas_motor.cpp)
target_link_libraries(pruebas_motor PRIVATE motor)
target_include_directories(pruebas_motor PRIVATE ventana)
target_compile_definitions(pruebas_motor PRIVATE
  FFMPEG="${MOTOR_DEPS}/bin/ffmpeg.exe" FFPROBE="${MOTOR_DEPS}/bin/ffprobe.exe")

set_target_properties(centralive convertir_pdf convertir_oficina pruebas_extras leer_foto guardian_ptz pruebas_culto medir_arrastre pruebas_editor pruebas_tipos pruebas_cambios pruebas_apoyo pruebas_himnos pruebas_camara pruebas_fuentes pruebas_red pruebas_telefonos ytdlp_falso pruebas_retorno pruebas_audio pruebas_motor pruebas_transmision pruebas_ventana resistencia lanzador pruebas_escritorio PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${bin}")

add_test(NAME pruebas_red COMMAND pruebas_red)
set_tests_properties(pruebas_red PROPERTIES TIMEOUT 150)
# Sin ventanas: comprueba los volcados del programa (no pasa por lanzador, que ya depura).
# La segunda hace caer el programa entero, por eso sí va en el escritorio aparte.
add_executable(pruebas_cierres pruebas/pruebas_cierres.cpp ventana/cierres.cpp)
target_link_libraries(pruebas_cierres PRIVATE nucleo)
target_include_directories(pruebas_cierres PRIVATE ventana)
add_dependencies(pruebas_cierres vigilante)
set_target_properties(pruebas_cierres PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${bin}")
add_test(NAME pruebas_cierres COMMAND pruebas_cierres)
set_tests_properties(pruebas_cierres PROPERTIES TIMEOUT 90)
add_test(NAME pruebas_cierre_programa
  COMMAND lanzador $<TARGET_FILE:pruebas_cierres> --programa $<TARGET_FILE:centralive>)
# Sin reservar la tarjeta gráfica: corre a la vez que las largas y no alarga CTest.
set_tests_properties(pruebas_cierre_programa PROPERTIES TIMEOUT 200)
add_test(NAME escritorio_visible COMMAND pruebas_escritorio visible)
add_test(NAME escritorio_aparte COMMAND lanzador $<TARGET_FILE:pruebas_escritorio> aparte)
add_test(NAME pruebas_motor COMMAND lanzador $<TARGET_FILE:pruebas_motor>)
add_test(NAME pruebas_ventana COMMAND lanzador $<TARGET_FILE:pruebas_ventana>)
add_test(NAME pruebas_editor COMMAND lanzador $<TARGET_FILE:pruebas_editor>)
# Las largas, a la vez: cada una con su carpeta y su escritorio.
add_test(NAME pruebas_en_paralelo COMMAND lanzador --juntos
  $<TARGET_FILE:pruebas_transmision> $<TARGET_FILE:pruebas_cambios> $<TARGET_FILE:pruebas_fuentes>
  $<TARGET_FILE:pruebas_tipos> $<TARGET_FILE:pruebas_audio> $<TARGET_FILE:pruebas_apoyo>
  $<TARGET_FILE:pruebas_himnos> $<TARGET_FILE:pruebas_extras> $<TARGET_FILE:pruebas_telefonos> $<TARGET_FILE:pruebas_camara> $<TARGET_FILE:pruebas_culto>
  $<TARGET_FILE:pruebas_inicio> $<TARGET_FILE:pruebas_preparacion> $<TARGET_FILE:pruebas_retorno>)
# Las que usan la tarjeta gráfica: no a la vez.
set_tests_properties(pruebas_motor pruebas_en_paralelo pruebas_ventana pruebas_editor PROPERTIES TIMEOUT 240 RESOURCE_LOCK grafica)

