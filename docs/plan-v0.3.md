# Plan v0.3 – Tinta y disparos

Objetivo: acercarse al vídeo de referencia de Gonzalo («Fluid Sim Hue Test», carpeta Zenit Ambilight):
tinta de colores puros que brilla sobre negro, un chorro de color nuevo más o menos cada segundo y el color
acumulado en los bordes del cuadro (bueno para el ambilight). Acordado con Gonzalo: primero el efecto, después
el editor de nodos (v0.4) y luego la línea de tiempo (v0.5).

## 1. Estilo «Tinta luminosa»

- Nuevo estilo en la lista: el color de cada gota se ve tal cual, los colores se mezclan al cruzarse y el fondo es negro.
- Superficie propia del estilo: **Intensidad** (cuánto brilla la tinta) y **Relieve** (sombreado suave).
- Sección **Resplandor** para todos los estilos, con los nombres del Glow de After Effects: **Intensidad**,
  **Radio** y **Umbral**. Se calcula a la resolución de la tinta, así que el visor y el PNG 6K se ven igual.

## 2. Emisores en modo «Disparos»

- `mode`: Gotas (lo de la v0.2) o Disparos.
- Disparo: durante **Duración** segundos el emisor lanza un chorro que avanza como un cometa;
  **Disparos por segundo** usa el mismo ritmo que las gotas (con variación al azar).
- **Zona** (0–1): de dónde sale cada gota o disparo; 0 = del emisor, 1 = de cualquier sitio de la imagen.
- **Apertura** hasta 360° (360 = cualquier dirección).
- **Modo de color**: Fijo (el color del emisor), Al azar (tono nuevo en cada disparo o gota) o Rueda (el tono avanza
  un **Paso de color** cada vez). El color del emisor sigue marcando la saturación y el brillo.
- Menú Añadir: **Emisor de disparos** (ya preparado como en el vídeo).

## 3. Paredes y detalle

- **Paredes cerradas** (sección Gravedad): el líquido no sale; choca, resbala por los bordes y se desvanece.
- Calidad **Ultra** (más resolución de simulación) para remolinos más finos.

## 4. Proyecto

- `kProjectFormat = 3`. Los proyectos de formato 1 y 2 se abren con los valores nuevos por defecto (nada cambia).
- Archivo → **Nuevo desde ejemplo → Tinta y disparos**: un proyecto listo parecido al vídeo.

## 5. Criterios de aceptación (prueba en el PC de Gonzalo)

1. El ejemplo «Tinta y disparos» se parece al vídeo: colores puros, disparos de colores distintos, color en los bordes.
2. Un emisor en modo Disparos lanza chorros en forma de cometa; Duración, Zona y Apertura cambian el resultado.
3. Con Paredes cerradas el líquido no sale por ningún borde.
4. El Resplandor se ve igual en el visor y en el PNG exportado.
5. Los proyectos de la v0.1 y la v0.2 se abren igual que antes.
