cmake_minimum_required(VERSION 3.28)
project(app VERSION 0.5.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Sin el motor solo se compilan el núcleo y sus pruebas.
set(MOTOR_DIR "" CACHE PATH "Copia del motor de OBS ya compilado")
set(MOTOR_COMPILACION "${MOTOR_DIR}/build_x64" CACHE PATH "Carpeta de compilación del motor")
set(MOTOR_CONFIG RelWithDebInfo CACHE STRING "Configuración con la que se compiló el motor")

find_package(Qt6 REQUIRED COMPONENTS Core)

if(MSVC)
  add_compile_options(/utf-8 /W4 /permissive-)
endif()

# Para buscar memoria dañada: turno.ps1 <rama>_asan (carpeta aparte).
option(ASAN "Compilar con AddressSanitizer" OFF)
if(ASAN AND MSVC)
  add_compile_options(/fsanitize=address /Zi)
  add_link_options(/INCREMENTAL:NO)
endif()

add_library(nucleo STATIC
  nucleo/anteriores.cpp
  nucleo/almacen.cpp
  nucleo/configuracion.cpp
  nucleo/encajar.cpp
  nucleo/historial.cpp
  nucleo/himnos.cpp
  nucleo/letras.cpp
  nucleo/lienzo.cpp
  nucleo/proyecto.cpp
  nucleo/audio.cpp
  nucleo/atajos.cpp
  nucleo/accesos.cpp
  nucleo/descarga.cpp
  nucleo/qr.cpp
  nucleo/recibidos.cpp
  nucleo/biblia.cpp
  nucleo/biblia_sqlite.cpp
  nucleo/web.cpp
  terceros/sqlite/sqlite3.c
  nucleo/culto.cpp
  nucleo/automatizacion.cpp
  nucleo/lectura_programa.cpp
  nucleo/informe.cpp
  nucleo/sesion.cpp
  nucleo/enlace.cpp
  nucleo/rastreador.cpp
  nucleo/seguidor.cpp
  nucleo/seguimiento.cpp
  nucleo/actualizacion.cpp nucleo/ambiente.cpp nucleo/midi.cpp
  nucleo/tipos.cpp
  nucleo/visca.cpp
  nucleo/canal.cpp nucleo/imagen_camara.cpp
  nucleo/mando.cpp nucleo/mando_ensenar.cpp)
target_include_directories(nucleo PUBLIC nucleo)
target_link_libraries(nucleo PUBLIC Qt6::Core)
# SQLite (amalgama oficial, dominio público): solo para leer Biblias de otros programas.
target_include_directories(nucleo PRIVATE terceros/sqlite)
set_source_files_properties(terceros/sqlite/sqlite3.c PROPERTIES
  COMPILE_OPTIONS "/W0"
  COMPILE_DEFINITIONS "SQLITE_DQS=0;SQLITE_DEFAULT_MEMSTATUS=0;SQLITE_OMIT_LOAD_EXTENSION;SQLITE_OMIT_DEPRECATED;SQLITE_OMIT_SHARED_CACHE")

enable_testing()
add_executable(pruebas_nucleo
  pruebas/pruebas_anteriores.cpp
  pruebas/pruebas_biblia_sqlite.cpp
  pruebas/pruebas_edicion.cpp
  pruebas/pruebas_guardado.cpp
  pruebas/pruebas_letras.cpp
  pruebas/pruebas_lienzo.cpp
  pruebas/pruebas_nucleo.cpp
  pruebas/pruebas_reproduccion.cpp
  pruebas/pruebas_retorno_nucleo.cpp
  pruebas/pruebas_visca.cpp)
target_link_libraries(pruebas_nucleo PRIVATE nucleo)
target_include_directories(pruebas_nucleo PRIVATE terceros/sqlite)
add_test(NAME pruebas_nucleo COMMAND pruebas_nucleo)
set_tests_properties(pruebas_nucleo PROPERTIES
  ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")

add_executable(pruebas_culto_nucleo pruebas/pruebas_culto_nucleo.cpp)
target_link_libraries(pruebas_culto_nucleo PRIVATE nucleo)
add_test(NAME pruebas_culto_nucleo COMMAND pruebas_culto_nucleo)
set_tests_properties(pruebas_culto_nucleo PROPERTIES
  ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")

add_executable(pruebas_mando_nucleo pruebas/pruebas_mando_nucleo.cpp)
target_link_libraries(pruebas_mando_nucleo PRIVATE nucleo)
add_test(NAME pruebas_mando_nucleo COMMAND pruebas_mando_nucleo)
set_tests_properties(pruebas_mando_nucleo PROPERTIES
  ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")

if(MOTOR_DIR)
  include(cmake/motor.cmake)
  include(cmake/seguimiento.cmake)
  include(cmake/mando.cmake)
  include(cmake/nombre.cmake)
endif()
