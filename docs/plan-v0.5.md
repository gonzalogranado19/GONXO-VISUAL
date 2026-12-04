# Plan v0.5 – Línea de tiempo, zoom del visor y secuencia PNG

Objetivo: componer piezas en el tiempo. Una **línea de tiempo** como la de After Effects y Blender, con
keyframes en cualquier parámetro; **zoom** en el visor para mirar el detalle; y **exportar una secuencia PNG**
fotograma a fotograma en la carpeta que elija Gonzalo.

## 1. Línea de tiempo

- Panel **Línea de tiempo** acoplado abajo (al lado de Información).
- Cabecera: ir al inicio, fotograma anterior, reproducir/pausa, fotograma siguiente, ir al final; el fotograma
  actual (se puede escribir o arrastrar) y los segundos; a la derecha, **Inicio** y **Fin** del área de trabajo
  y el botón **Ajustes**.
- **Ajustes de la línea de tiempo** (Ctrl+K, como Ajustes de composición en After Effects): fotogramas por segundo
  (12, 15, 24, 25, 30, 48, 50, 60), duración en fotogramas (con los segundos al lado), área de trabajo y **Bucle**.
  Al cambiar los fps, los keyframes, la duración y el área de trabajo conservan sus segundos.
- Por defecto: 25 fps, 30 s (750 fotogramas, del 0 al 749), área de trabajo entera y bucle activado.
- Regla con los números de fotograma; arrastrar en ella mueve el cabezal (azul, como en Blender).
  Barra del área de trabajo con asas para arrastrar el inicio y el fin (B y N la ponen en el fotograma actual).
- Debajo, una fila por parámetro animado, agrupadas por dueño (Fluido, Emisor 1…), y una fila **Resumen** arriba.

## 2. Keyframes

- Cualquier parámetro que puede mover un nodo se puede animar (los del fluido y los de cada emisor).
- En Propiedades, cada parámetro animable tiene a su izquierda un **rombo** (como el punto de Blender):
  vacío = sin animar, hueco = animado, lleno = keyframe en este fotograma. Clic: añade o quita el keyframe.
  **I** con el ratón encima añade keyframe; **Alt+I** lo quita. Clic derecho: menú con «Borrar animación».
- Colores de Blender: verde = animado, amarillo = keyframe en este fotograma, morado = lo mueve un nodo.
- Como en After Effects, al cambiar un parámetro que ya está animado se crea o actualiza el keyframe del
  fotograma actual (también al mover un emisor animado en el visor). **I** en el visor anima la posición del
  emisor seleccionado.
- En la línea de tiempo: clic selecciona (Mayús añade), arrastrar mueve, rectángulo de selección,
  **X / Supr** borra, **F9** suavizado (Easy Ease), **Mayús+F9** suavizado de entrada, **Ctrl+Mayús+F9** de salida,
  **Ctrl+Alt+H** mantener (Hold). Clic derecho: menú de interpolación. La forma del keyframe dice cómo es:
  rombo = lineal, redondo = suavizado, cuadrado = mantener (cada mitad, la entrada y la salida, como en AE).
- Por defecto los keyframes son lineales, como en After Effects.

## 3. Reproducción determinista

- La simulación avanza fotograma a fotograma con pasos fijos (1/fps, en subpasos de 1/60 s como mucho).
  El mismo fotograma sale siempre igual: en el visor, al volver a él y en la exportación.
- **Espacio** reproduce o para; **← / →** fotograma anterior o siguiente; **↑ / ↓** keyframe siguiente o
  anterior (como en Blender; también **K / J**); **Mayús+← / Mayús+→** inicio o fin del área de trabajo;
  **R** vuelve al inicio (y, si ya está en él, reinicia la simulación).
- Menú **Reproducción** en la barra de arriba: reproducir/parar, ir al inicio, fotograma y keyframe anterior o
  siguiente, Ajustes de la línea de tiempo, Bucle y Nueva variación.
- Ir hacia atrás obliga a recalcular desde el fotograma 0: el visor muestra «Calculando…» mientras tanto.
- Si la tarjeta no llega, la reproducción va más lenta pero no se salta fotogramas.
- Al arrancar el programa se reproduce en bucle, como hasta ahora.

## 4. Zoom del visor

- Rueda: acercar o alejar hacia el ratón. Botón central: mover la imagen. **Inicio**: ajustar al panel.
- Lista en la cabecera del visor, como la ampliación de After Effects: Ajustar, 25 %, 50 %, 100 %, 200 %, 400 %
  (100 % = un píxel de la salida por píxel de pantalla). Se dibuja solo la parte visible: no pierde nitidez.

## 5. Exportar

- Sección **Exportar** en Propiedades:
  - **Carpeta** con botón **Elegir…** (ventana de Windows para elegir carpeta) y **Abrir carpeta** (en el Explorador).
  - **Nombre**: los archivos salen como `nombre_0000.png`, con el número de fotograma.
  - **Rango**: área de trabajo o toda la línea de tiempo; se ve cuántas imágenes y cuántos segundos son.
  - **Exportar secuencia PNG** (Ctrl+F12, como Blender) y **Exportar fotograma actual** (F12), que lo guarda
    con el nombre que tendría en la secuencia (y sale idéntico).
  - Si la carpeta no existe, se crea. Las rutas con tildes y «ñ» funcionan.
- La exportación recalcula desde el fotograma 0 y guarda cada fotograma a la resolución de salida.
  Ventana con barra de progreso, tiempo restante y **Cancelar** (Esc). Los PNG se comprimen en paralelo.
- Los archivos con el mismo nombre se sustituyen.

## 6. Proyecto

- Formato 5: `timeline` (fps, duración, área de trabajo, bucle), `animation` (keyframes) y `export`
  (carpeta, nombre, rango). Los proyectos antiguos se abren con los valores por defecto y sin animación.

## Fuera de esta versión

Editor de gráficas, expresiones, capas, marcadores, keyframes en los nodos de control, audio y vídeo (MP4/HAP).

## Criterios de aceptación

1. Un keyframe en Resplandor › Intensidad en el fotograma 0 y otro en el 50: el resplandor sube al reproducir.
2. Volver al fotograma 30 después de reproducir da la misma imagen que la primera vez.
3. Una secuencia del 0 al 49 en una carpeta elegida: 50 PNG a la resolución de salida, `nombre_0000.png`…
4. El zoom al 400 % se ve nítido y los emisores se siguen pudiendo mover.
5. Los proyectos de las versiones 0.1–0.4 se abren igual que antes.
