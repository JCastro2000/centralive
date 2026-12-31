# Seguimiento de cámara: la captura de cuadros, su parte de la ventana, el ayudante que
# analiza la imagen y sus pruebas. Lo descargado (scripts/descargar_seguimiento.ps1) no va
# en Git; sin ello todo compila igual y el programa dice que no está instalado.
set(ayudante_dir "${CMAKE_CURRENT_SOURCE_DIR}/../ayudantes/seguimiento")
set(SEGUIMIENTO_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../recursos/seguimiento" CACHE PATH
    "ONNX Runtime y el modelo del seguimiento")

target_sources(motor PRIVATE motor/cuadros.cpp)
target_sources(interfaz PRIVATE ventana/seguimiento_panel.cpp)

# Un ayudante sin detector, para probar la vigilancia y el enlace.
add_executable(seguimiento_falso pruebas/seguimiento_falso.cpp)
target_link_libraries(seguimiento_falso PRIVATE nucleo)

add_executable(pruebas_seguimiento pruebas/pruebas_seguimiento.cpp)
target_link_libraries(pruebas_seguimiento PRIVATE nucleo)
add_dependencies(pruebas_seguimiento seguimiento_falso)

add_executable(pruebas_seguimiento_ventana pruebas/pruebas_seguimiento_ventana.cpp)
target_link_libraries(pruebas_seguimiento_ventana PRIVATE interfaz)
add_dependencies(pruebas_seguimiento_ventana transmision seguimiento_falso)

# Unido al programa: la ventana, la cámara inventada y el ayudante sin detector.
add_executable(pruebas_seguimiento_camara pruebas/pruebas_seguimiento_camara.cpp)
target_link_libraries(pruebas_seguimiento_camara PRIVATE interfaz)
target_compile_definitions(pruebas_seguimiento_camara PRIVATE FFMPEG="${MOTOR_DEPS}/bin/ffmpeg.exe")
add_dependencies(pruebas_seguimiento_camara transmision seguimiento_falso)
# Prueba todos los atajos, también el de seguir.
add_dependencies(pruebas_apoyo seguimiento_falso)
set_target_properties(seguimiento_falso pruebas_seguimiento pruebas_seguimiento_ventana
  pruebas_seguimiento_camara PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${bin}")
add_test(NAME pruebas_seguimiento COMMAND pruebas_seguimiento)
add_test(NAME pruebas_seguimiento_ventana COMMAND lanzador $<TARGET_FILE:pruebas_seguimiento_ventana>)
set_tests_properties(pruebas_seguimiento PROPERTIES TIMEOUT 120
  ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
set_tests_properties(pruebas_seguimiento_ventana PROPERTIES TIMEOUT 120 RESOURCE_LOCK grafica)

add_test(NAME pruebas_seguimiento_camara COMMAND lanzador $<TARGET_FILE:pruebas_seguimiento_camara>)
set_tests_properties(pruebas_seguimiento_camara PROPERTIES TIMEOUT 150 RESOURCE_LOCK grafica)

set(ort "${SEGUIMIENTO_DIR}/onnxruntime")
if(EXISTS "${ort}/runtimes/win-x64/native/onnxruntime.lib" AND EXISTS "${SEGUIMIENTO_DIR}/yolox_tiny.onnx")
  add_library(detector STATIC "${ayudante_dir}/detector.cpp")
  target_include_directories(detector PUBLIC "${ayudante_dir}" PRIVATE "${ort}/build/native/include")
  target_compile_options(detector PRIVATE /external:anglebrackets /external:W0)
  target_link_libraries(detector PUBLIC nucleo PRIVATE "${ort}/runtimes/win-x64/native/onnxruntime.lib")

  add_executable(seguimiento "${ayudante_dir}/main.cpp")
  target_link_libraries(seguimiento PRIVATE detector)
  set_target_properties(seguimiento PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${bin}")
  add_custom_command(TARGET seguimiento POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${ort}/runtimes/win-x64/native/onnxruntime.dll"
      "${ort}/runtimes/win-x64/native/onnxruntime_providers_shared.dll" "${bin}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${SEGUIMIENTO_DIR}/yolox_tiny.onnx" "${bin}/seguimiento_tiny.onnx"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${ort}/LICENSE" "${bin}/onnxruntime-LICENSE.txt"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${ort}/ThirdPartyNotices.txt" "${bin}/onnxruntime-avisos.txt"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${ayudante_dir}/LICENCIA-YOLOX.txt" "${bin}/seguimiento-LICENCIA-YOLOX.txt"
    VERBATIM)
  add_dependencies(transmision seguimiento)

  # El detector de verdad, con una foto si se descargó (-ConFotoDePrueba).
  add_executable(pruebas_detector pruebas/pruebas_detector.cpp)
  target_link_libraries(pruebas_detector PRIVATE detector Qt6::Gui)
  target_compile_definitions(pruebas_detector PRIVATE
    MODELOS="${SEGUIMIENTO_DIR}" FOTO="${SEGUIMIENTO_DIR}/demo.png")
  set_target_properties(pruebas_detector PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${bin}")
  # Un DirectML.dll propio y vacío, apartado: la prueba lo copia a una carpeta temporal.
  add_library(directml_vacio SHARED pruebas/directml_vacio.cpp)
  set_target_properties(directml_vacio PROPERTIES OUTPUT_NAME DirectML
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/directml_vacio/$<CONFIG>"
    ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/directml_vacio/$<CONFIG>")
  target_compile_definitions(pruebas_detector PRIVATE DIRECTML_VACIO="$<TARGET_FILE:directml_vacio>")
  add_dependencies(pruebas_detector seguimiento directml_vacio)
  add_test(NAME pruebas_detector COMMAND pruebas_detector)
  set_tests_properties(pruebas_detector PROPERTIES TIMEOUT 120 RESOURCE_LOCK grafica SKIP_RETURN_CODE 4
    ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
else()
  message(STATUS "Seguimiento: sin ONNX Runtime ni modelo en ${SEGUIMIENTO_DIR}; no se compila el ayudante")
endif()
