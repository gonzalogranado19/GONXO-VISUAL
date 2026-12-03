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

### Cambiado
- Los emisores sustituyen a «Fuentes de líquido» (número de fuentes, dirección, ritmo, tamaño, empuje y
  recorrido globales).
- Formato de proyecto 2. Los proyectos de la 0.1.0 se abren y se convierten solos: cada fuente pasa a ser
  un emisor Punto en el mismo borde y la dirección pasa a ser el ángulo de la gravedad.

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
