# Historial de cambios

Formato: cada versión lista lo añadido, cambiado y corregido. Las versiones siguen
[versionado semántico](https://semver.org/lang/es/): 0.X.0 añade funciones, 0.X.Y corrige errores.

## [Sin publicar]

### Añadido
- Emisores en el visor (v0.2): cada emisor es un Punto o una Línea que se coloca y se mueve en la imagen,
  como un objeto en Blender. Mayús+A añade, clic selecciona, arrastrar o G mueve, Mayús+D duplica,
  X/Supr borra, H/Alt+H oculta y muestra.
- Cada emisor tiene su dirección, apertura, empuje, gotas por segundo, tamaño de gota, variación de tamaño,
  recorrido, velocidad del recorrido y color. La flecha del visor marca dirección y empuje y se puede arrastrar.
- Lista de emisores en el panel Propiedades, como el Outliner: nombre (doble clic para renombrar),
  ojo de visibilidad y solo.
- Gravedad con dial de ángulo y fuerza: el líquido sale por el borde hacia el que cae.
- Deshacer y rehacer (Ctrl+Z / Ctrl+Mayús+Z) y menú Editar.
- Botón «Overlays» en el visor (Mayús+Alt+Z) para ver el resultado sin los gizmos.
  Los gizmos nunca salen en el PNG exportado.
- Estilo «Tinta luminosa» (v0.3): el color de cada gota brilla tal cual sobre negro y los colores se mezclan;
  superficie con Intensidad y Relieve.
- Resplandor para todos los estilos, con Intensidad, Radio y Umbral como el Glow de After Effects.
  Se ve igual en el visor y en el PNG.
- Emisores en modo «Disparos»: chorros rápidos que avanzan como un cometa, con Duración y Disparos por segundo.
- Para todos los emisores: Zona (de dónde sale cada gota o disparo, óvalo en el visor), Apertura hasta 360° y
  Modo de color: Fijo, Al azar o Rueda (con Paso de color).
- «Emisor de disparos» en el menú Añadir (Mayús+A) y ejemplo Archivo → Nuevo desde ejemplo → Tinta y disparos,
  parecido al vídeo de referencia.
- Paredes cerradas (sección Gravedad): el líquido no sale de la imagen y se acumula en los bordes.
- Calidad «Ultra»: más resolución de simulación para remolinos más finos.
- Panel «Nodos» (v0.4), como el editor de nodos de Blender, debajo del visor. Cada proyecto tiene un nodo
  Fluido, un nodo Salida y un nodo Emisor por cada emisor, ya conectados. Los parámetros van en secciones
  plegables (Estilo, Gravedad, Movimiento, Superficie, Resplandor; Lugar, Chorro, Color).
- Nodos para mover parámetros: Oscilador (seno, triángulo, sierra, cuadrada, ruido suave), Aleatorio, Tiempo,
  Valor, Matemáticas, Mapear rango, Color, Combinar HSV y Mezclar color. Un cable desde su salida mueve cualquier
  parámetro del fluido o de un emisor.
- Atajos de Blender en el panel Nodos: Mayús+A (o clic derecho) añadir con buscador, arrastrar un conector para
  unir, arrastrar desde una entrada para soltar el cable, Ctrl+clic derecho corta cables, G mover, Mayús+D
  duplicar, X/Supr borrar, M silenciar, H plegar, A / Alt+A seleccionar todo / nada, rueda zoom, botón central
  mover la vista, Inicio encuadrar.
- Al arrastrar un cable sobre una sección plegada, se abre sola para poder soltarlo dentro.
- Lo que mueve un nodo se ve en morado en Propiedades, con el valor de cada momento; el gizmo del visor se
  mueve con él. Para editarlo a mano, quita el cable.
- Un emisor sin cable al nodo Fluido no suelta líquido: sale atenuado en el visor y «(sin conectar)» en la lista.
- Desde el panel Nodos también se añaden, duplican y borran emisores; todo se puede deshacer.
- El tiempo de la escena (panel Información) empieza en 0 al reiniciar la simulación (R), para que los
  osciladores vuelvan a empezar igual.
- Emisores de disparos: «Número de disparos» (0 = sin fin; 1 = un único disparo) y «Empieza a los» (segundo
  del primer disparo, contando desde que empieza la simulación). Al reiniciar con R salen igual.

### Cambiado
- Los emisores sustituyen a «Fuentes de líquido» (número de fuentes, dirección, ritmo, tamaño, empuje y
  recorrido globales).
- Formato de proyecto 2. Los proyectos de la 0.1.0 se abren y se convierten solos: cada fuente pasa a ser
  un emisor Punto en el mismo borde y la dirección pasa a ser el ángulo de la gravedad.
- Formato de proyecto 3 (tinta, resplandor, disparos, paredes). Los proyectos de formato 1 y 2 se abren igual
  que antes.
- Formato de proyecto 4: guarda los nodos y los cables. Los proyectos de formato 1, 2 y 3 se abren con los
  nodos básicos ya creados y todo conectado, así que se ven igual que antes. También guarda el número de
  disparos y cuándo empiezan; sin ellos, los emisores disparan sin fin desde el principio, como antes.

## [0.1.0] - 2026-12-02

### Añadido
- Ventana con paneles acoplables: Visor, Propiedades e Información.
- Simulación de fluidos en la tarjeta gráfica con material líquido (brillo, relieve, metalizado, sombra).
- Seis estilos: Oro líquido, Mercurio, Miel, Iridiscente, Lava y Perla.
- Fuentes automáticas de líquido en cuatro direcciones.
- Resolución de salida libre (incluido 6K) y exportación de un fotograma PNG a esa resolución.
- Proyectos `.gonxo` (guardar, abrir, nuevo) con número de formato para futuras versiones.
- Registro de errores en `bin/data/gonxovisual.log`.
- Compilación automática en GitHub Actions y script `scripts/compilar.bat`.
