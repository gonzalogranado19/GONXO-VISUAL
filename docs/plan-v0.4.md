# Plan v0.4 – Editor de nodos

Objetivo: el panel **Nodos**, como el editor de nodos de Blender, para que cualquier parámetro del fluido o de un
emisor se pueda mover con otro nodo (un oscilador que hace respirar el resplandor, un aleatorio que cambia la
gravedad cada pocos segundos…). Gonzalo eligió hacer los nodos antes que la línea de tiempo (v0.5).

## 1. Qué se ve

- Panel **Nodos** acoplado debajo del Visor (se puede mover como los demás).
- Al abrir cualquier proyecto ya hay tres tipos de nodo:
  - **Fluido**: la simulación. Entrada **Emisores** (admite varios cables) y una entrada por cada parámetro,
    agrupadas en secciones plegables: Estilo, Gravedad, Movimiento, Superficie y Resplandor. Salida **Imagen**.
  - **Emisor**: uno por cada emisor del visor, con su nombre. Sus entradas son los parámetros del emisor
    (posición X/Y, dirección, zona, recorrido, apertura, empuje, ritmo, tamaño, duración, color…). Salida **Emisor**.
  - **Salida**: lo que se ve en el visor y lo que se exporta. Entrada **Imagen**.
- Un emisor solo suelta líquido si su nodo está conectado a **Fluido › Emisores**. Si no, se ve apagado en el visor.
- Los emisores nuevos (Mayús+A en el visor o en Nodos) se conectan solos. Borrar el nodo Emisor borra el emisor.

## 2. Nodos de control (Mayús+A)

Todos dependen solo del tiempo y de la semilla del proyecto: el mismo instante da siempre el mismo valor
(preparado para la línea de tiempo y el render fotograma a fotograma).

| Nodo | Categoría | Qué hace |
| --- | --- | --- |
| Valor | Entrada | Un número fijo |
| Tiempo | Entrada | Segundos desde que empezó la simulación |
| Color | Entrada | Un color fijo |
| Oscilador | Control | Seno, Triángulo, Sierra, Cuadrada o Ruido suave entre Mínimo y Máximo, con Frecuencia y Fase |
| Aleatorio | Control | Un valor al azar nuevo cada X segundos, con Suavizado y Semilla |
| Matemáticas | Conversor | Sumar, Restar, Multiplicar, Dividir, Potencia, Mínimo, Máximo, Módulo, Absoluto, Seno, Coseno, Redondear, Mayor que, Menor que (y Limitar 0–1), como en Blender |
| Mapear rango | Conversor | Pasa un valor de un rango a otro, como el Map Range de Blender |
| Combinar HSV | Conversor | Tono, Saturación y Valor → Color |
| Mezclar color | Color | Mezcla dos colores con un Factor (Mezclar, Sumar, Multiplicar, Trama) |

Tipos de conector con los colores de Blender: número gris, color amarillo, imagen verde y emisor turquesa.
Un número se convierte en gris al llegar a un color; un color en su luminosidad al llegar a un número.

## 3. Manejo (como Blender)

| Acción | Cómo |
| --- | --- |
| Añadir nodo | Mayús+A (menú por categorías con buscador) o clic derecho |
| Conectar | Arrastrar de un conector a otro. Arrastrar desde una entrada conectada suelta el cable |
| Cortar cables | Ctrl + arrastrar con el botón derecho |
| Seleccionar | Clic, Mayús+clic suma, arrastrar en vacío selecciona con rectángulo, A todo, Alt+A nada |
| Mover | Arrastrar o G (clic o Intro confirma, clic derecho o Esc cancela) |
| Duplicar / borrar | Mayús+D / X o Supr (Fluido y Salida no se borran) |
| Silenciar / plegar | M / H |
| Moverse / zoom | Botón central / rueda. Inicio encuadra todo |

## 4. Propiedades y visor

- Un parámetro con cable se ve **morado** en Propiedades, con el valor de cada momento, y no se edita a mano
  (como un driver de Blender). Igual en el panel del emisor.
- Los gizmos del visor se dibujan donde está el emisor en cada momento (si un oscilador lo mueve, el gizmo también).

## 5. Proyecto

- `kProjectFormat = 4`: el proyecto guarda los nodos (`graph`: nodos, cables y valores).
- Los proyectos de formato 1, 2 y 3 se abren con los nodos básicos ya creados y todo conectado: se ven igual que antes.
- Deshacer y rehacer funcionan también en los nodos.

## 6. Criterios de aceptación (prueba en el PC de Gonzalo)

1. Un proyecto antiguo se abre y se ve igual; el panel Nodos muestra Fluido, Salida y un Emisor por emisor.
2. Oscilador → Fluido › Resplandor › Intensidad hace respirar el resplandor; Propiedades lo muestra en morado.
3. Oscilador → Emisor › Posición X mueve el emisor y su gizmo de lado a lado.
4. Quitar el cable de un Emisor lo apaga; volver a conectarlo lo enciende.
5. Mayús+A, G, X, Mayús+D, M, H, Ctrl+clic derecho y el zoom funcionan como en Blender.
6. Guardar, cerrar y abrir deja los nodos igual. Ctrl+Z deshace cambios de nodos.

## Después

v0.5 línea de tiempo con keyframes (I sobre cualquier parámetro, también en los nodos), y render de secuencia/vídeo 6K.
Rampa de color, grupos de nodos (Ctrl+G) y nodo Audio quedan para más adelante.
