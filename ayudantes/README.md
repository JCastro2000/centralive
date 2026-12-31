# Ayudantes

Procesos separados del programa principal: seguimiento de cámara, página web para teléfonos y descargas. 
## Seguimiento de cámara (`seguimiento/`)

Recibe cuadros reducidos por memoria compartida, detecta personas con YOLOX sobre ONNX Runtime (DirectML; si no, el procesador con dos hilos) y devuelve sus recuadros con un número estable y el color de la ropa. No abre la cámara ni la mueve: el programa vigila que siga vivo, para la cámara si tarda o falla y lo reinicia con espera creciente. Se cierra solo si muere el programa.

La lógica está en `app/nucleo` (`seguimiento`, `rastreador`, `enlace`, `seguidor`) y la parte de la ventana en `app/ventana/seguimiento_panel.*`.

Del resto de los ayudantes todavía no hay código.
