# El control de juego que mueve la cámara PTZ. SDL (scripts/descargar_mando.ps1) no va en
# Git; sin él todo compila igual y el programa dice que no está incluido. SDL3.dll se carga
# al usarla: si falta o falla, el programa abre igual, sin control.
set(MANDO_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../recursos/mando" CACHE PATH "Lo que baja scripts/descargar_mando.ps1")
set(sdl "${MANDO_DIR}/SDL3-3.4.22")

target_sources(motor PRIVATE motor/mando_sdl.cpp)
target_sources(interfaz PRIVATE ventana/mando_control.cpp ventana/mando_pagina.cpp)

if(EXISTS "${sdl}/lib/x64/SDL3.lib" AND EXISTS "${sdl}/include/SDL3/SDL.h")
  target_compile_definitions(motor PUBLIC MANDO_SDL)
  target_include_directories(motor SYSTEM PUBLIC "${sdl}/include")
  target_link_libraries(motor PUBLIC "${sdl}/lib/x64/SDL3.lib" delayimp)
  target_link_options(motor PUBLIC /DELAYLOAD:SDL3.dll /IGNORE:4199)
  add_custom_command(TARGET copiar_motor POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${sdl}/lib/x64/SDL3.dll" "${programa}/bin/64bit"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${sdl}/LICENSE.txt"
      "${programa}/bin/64bit/SDL3-LICENSE.txt"
    VERBATIM)
  # Unido al programa, con mandos virtuales de SDL y la cámara inventada. Nunca se leen los
  # controles de este PC.
  add_executable(pruebas_mando pruebas/pruebas_mando.cpp)
  target_link_libraries(pruebas_mando PRIVATE interfaz)
  target_compile_definitions(pruebas_mando PRIVATE FFMPEG="${MOTOR_DEPS}/bin/ffmpeg.exe")
  add_dependencies(pruebas_mando centralive)
  set_target_properties(pruebas_mando PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${bin}")
  add_test(NAME pruebas_mando COMMAND lanzador $<TARGET_FILE:pruebas_mando>)
  set_tests_properties(pruebas_mando PROPERTIES TIMEOUT 120 RESOURCE_LOCK grafica)
else()
  message(STATUS "Control de juego: sin SDL en ${sdl}; el programa sale sin él")
endif()
