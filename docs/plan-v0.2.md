# Plan v0.2 – Emisores en el visor

Objetivo: que Gonzalo controle **por dónde sale el líquido, cuánto, de qué tamaño, en qué dirección y con qué
recorrido**, colocando emisores directamente en el visor, como se colocan objetos en Blender.

## 1. Modelo de datos

Sustituye a los parámetros globales `sources`, `direction`, `rate`, `dropSize`, `push` y `wander` de `FluidParams`.

```
struct Emitter {
    std::string name;          // "Emisor 1"…
    int type;                  // 0 Punto, 1 Línea
    glm::vec2 a, b;            // posición (0..1 del visor); b solo para Línea
    float angle;               // dirección de salida en grados (0 = derecha, 270 = abajo)
    float spread;              // apertura del chorro en grados
    float push;                // empuje inicial
    float rate;                // gotas por segundo
    float dropSize;            // tamaño de gota
    float sizeVariation;       // 0..1
    float wanderAmount, wanderSpeed; // recorrido: oscilación a lo largo de la línea o alrededor del punto
    ofFloatColor color;        // color de las gotas (si el estilo usa color por gota)
    bool enabled, solo;
    uint32_t seed;             // aleatorio propio: mover un emisor no cambia los demás
};
```

- Gravedad global: `gravityAngle` (grados) + `gravity` (fuerza). Se elimina el enum de dirección.
- Bordes de salida: se calculan a partir de la dirección de la gravedad (el líquido desaparece por el borde hacia el que cae).
- Proyecto: `kProjectFormat = 2`. Conversión desde formato 1: crear `sources` emisores tipo Punto repartidos por el
  borde según la antigua `direction`, con los valores globales antiguos.

## 2. Interacción en el visor (estilo Blender)

Dibujo con `ImDrawList` encima de la imagen del visor:

- Punto: círculo con el tamaño de gota; Línea: segmento con un tirador en cada extremo.
- Flecha de dirección: su ángulo es `angle` y su longitud representa `push`. Arrastrar la punta cambia ambos.
- Seleccionado = naranja; resto = blanco semitransparente.

| Acción | Atajo |
| --- | --- |
| Añadir emisor (menú Punto / Línea) en la posición del ratón | Shift+A (ratón sobre el visor) |
| Seleccionar | Clic |
| Mover | Arrastrar el emisor, o G como en Blender |
| Duplicar | Shift+D |
| Borrar | X o Supr |
| Ocultar / mostrar | H / Alt+H |
| Ocultar los gizmos para ver solo el resultado | botón «Overlays» del visor |

Todo con deshacer (Ctrl+Z / Ctrl+Mayús+Z): pila de estados del proyecto, guardando al soltar el ratón.

## 3. Panel de propiedades

- Lista de emisores (como el Outliner): nombre editable, ojo (enabled), solo.
- Debajo, las propiedades del emisor seleccionado con los nombres de arriba, en castellano y con tooltips.
- Sección «Gravedad»: ángulo (con dial) y fuerza.

## 4. Criterios de aceptación (prueba en el PC de Gonzalo)

1. Shift+A en el visor crea un emisor donde está el ratón y empieza a soltar líquido.
2. Arrastrarlo lo mueve en tiempo real; la flecha cambia dirección y fuerza.
3. Un emisor tipo Línea reparte las gotas a lo largo del segmento.
4. Tamaño, ritmo y recorrido cambian visiblemente el resultado.
5. Guardar, cerrar y abrir conserva todos los emisores; un proyecto de la 0.1.0 se abre y se convierte.
6. Ctrl+Z deshace mover, borrar y cambiar valores.
7. Exportar PNG 6K sigue funcionando y no muestra los gizmos.

## Después

Orden cambiado el 2026-12-03 tras ver el vídeo de referencia:

- v0.3: tinta y disparos (ver `plan-v0.3.md`).
- v0.4: editor de nodos; los emisores pasan a ser nodos, sin romper los proyectos de la v0.2.
- v0.5: línea de tiempo con keyframes (tecla I) sobre las propiedades de los emisores y del material.
