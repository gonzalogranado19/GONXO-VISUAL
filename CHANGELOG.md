# Historial de cambios

Formato: cada versión lista lo añadido, cambiado y corregido. Las versiones siguen
[versionado semántico](https://semver.org/lang/es/): 0.X.0 añade funciones, 0.X.Y corrige errores.

## [Sin publicar]

### Añadido
- Nueva sección **Efectos** en el menú Añadir del panel Nodos, con dos nodos:
- **Explosión**: conecta su salida a la Apertura de un Emisor (sección Chorro) y cada disparo, gota o chorro sale
  en muchos rayos a la vez, en todas las direcciones (Apertura 360°) o en abanico. Ajustes: Rayos (3 a 48),
  Apertura, Onda expansiva (el empujón hacia fuera que aparta el líquido de alrededor) e Irregularidad (cada rayo
  con su dirección, su fuerza y su largo). Con Disparo único es una sola explosión en su Momento; con Disparos, una
  cada Separación; con Gotas, un anillo de gotas; con Chorro continuo, un aspersor de chorros finos. Con color Al
  azar cada rayo tiene su color y con Rueda los rayos dan la vuelta a la rueda. En el visor, el emisor enseña sus
  rayos, y en Propiedades se avisa de cuántos salen. La Cometa no explota.
- **Colisión**: el líquido de lo que conectes choca en vez de atravesarse: se frena, se aparta y se abre de lado.
  Conecta dos o más Emisores a «Emisores» (aunque estén en Fluidos distintos) o la Imagen de dos o más Fluidos a
  «Fluidos» (choca todo su líquido). Fuerza: 0 = se atraviesan, 1 = chocan, más = además se apartan con más fuerza.
  Hasta 4 nodos Colisión por composición y 4 emisores que chocan por Fluido. El resultado es el mismo en cada
  fotograma, también al exportar.
- Explosión y Colisión tienen una salida verde **Imagen** para llevarlas a la Salida (o a Mezclar imágenes), como
  en Blender: deja pasar la imagen de los Fluidos del efecto (el Fluido donde explota el emisor; los Fluidos que
  chocan, uno encima de otro). Silenciado (M), el efecto se apaga pero la imagen sigue pasando.
- **Keyframes en los nodos**: las entradas de cualquier nodo (Frecuencia, Fase, Mínimo y Máximo del Oscilador; las
  del Aleatorio, el Valor, la Explosión, la Colisión, Mezclar imágenes…) se animan como el resto: rombo en
  Propiedades, o I con el ratón encima del valor en el propio nodo (Alt+I lo quita). El valor se tiñe de verde si
  está animado y de amarillo con keyframe en este fotograma, y aparece en la línea de tiempo como «Oscilador /
  Frecuencia» («Oscilador 2» si hay varios). Al cambiar la Frecuencia del Oscilador con keyframes la onda acelera o
  frena suave, sin saltos. Duplicar, copiar y pegar un nodo se lleva sus keyframes.
- Nueva sección **Animación** en el menú Añadir del panel Nodos, con el nodo **Recorrido pluma**: un trazo que se
  dibuja en el visor como con la Pluma de After Effects (clic pone un punto, arrastrar lo curva, clic en la curva
  añade uno en medio, Alt+clic esquina o suave, clic en el primero lo cierra, X borra el punto, Esc termina) y un
  punto que lo recorre. Sus salidas Posición X / Y (y Dirección) se conectan a las de un Emisor para que vaya por el
  trazo. Su Progreso (0 a 100 %) sale ya animado del principio al final del área de trabajo; «Velocidad constante»
  lo recorre siempre igual de rápido. En Propiedades, cuántos puntos tiene y «Borrar el trazo».
- **Editor de gráficas** en la línea de tiempo, como el de After Effects y Blender: clic derecho sobre los
  keyframes › Editor de gráficas (o Mayús+F3, o el botón «Gráficas»). Enseña la curva de cada parámetro animado con
  el valor en vertical; los keyframes seleccionados enseñan sus asas, que se arrastran para cambiar cómo acelera y
  frena la animación (con Alt, cada asa por separado). Los keyframes se mueven en el tiempo y en el valor (Mayús:
  solo en una dirección). A la izquierda se elige qué curvas se ven. F9, Lineal y los demás suavizados devuelven las
  asas a como eran. Los keyframes con la curva cambiada se dibujan como suavizados.
- Formato de proyecto 10 (el trazo del Recorrido pluma y las asas de los keyframes). Los proyectos anteriores se
  abren igual.

### Cambiado
- **Propiedades enseña solo lo seleccionado**, como el panel N de Blender: el nodo activo del panel Nodos (o el
  emisor elegido en el visor) y debajo lo de toda la composición (Composición, Emisores, Salida, Exportar y
  Simulación). Fluido: estilo, gravedad, movimiento, superficie y resplandor; Emisor: todos sus ajustes; Salida:
  Fondo y tipo de salida (y la Esfera si es equirectangular); cualquier otro nodo: sus opciones, sus entradas con
  keyframes y lo que da ahora. Sin nada seleccionado, un aviso. La lista de emisores (Añadir, Duplicar, Borrar)
  está en la sección plegable **Emisores**.
- **Ángulos con vueltas**, como la Rotación de After Effects: la Dirección de un emisor (y los demás ángulos:
  los del Fluido, la Esfera y las entradas de los nodos) ya no se queda en 0–360°. Se escribe en dos casillas,
  vueltas y grados, «1x +90°» = 450°: con un keyframe en 90° y otro en «1x +90°» el emisor da una vuelta entera en
  el mismo sentido. Girar la flecha del emisor en el visor o el dial de Propiedades suma las vueltas sin saltar; la
  línea de tiempo y el nodo Emisor enseñan el valor igual. Los proyectos guardados se abren igual.

### Corregido
- Panel Nodos: al añadir un nodo con el ratón fuera de la ventana (Intro en el buscador), el nodo se quedaba en un
  sitio no válido, invisible, y así se guardaba en el proyecto. Ahora aparece en el centro del panel.

## [0.9.0] - 2026-12-07

Salida equirectangular para pantallas esféricas, vídeos 360° y cúpulas, con vista de la esfera en 3D en el visor.

### Añadido
- **Salida equirectangular** (formato de proyecto 9): en el panel Nodos, el menú Añadir tiene la sección
  «Opciones de salida» con «Salida» y «Salida equirectangular». Elegir una sustituye a la otra con sus cables
  (también en Propiedades › Composición › Salida). La equirectangular pone la composición en una esfera y exporta
  la imagen 2:1 que usan las pantallas esféricas, los vídeos 360° y las cúpulas. Tres formas: **Envolver 360°**
  (Giro, Latitud, Alto), **Plano en la esfera** (Giro, Latitud, Ancho, Rotación) y **Domo** (Giro, Inclinación,
  Apertura). Sus ajustes llevan keyframes y se pueden mover con cables. Resolución de 2048 x 1024 a 8192 x 4096.
- **Vista** del visor con Salida equirectangular: Plano (la composición tal cual), Equirectangular (la imagen que
  se exporta) o Esfera (en 3D). En la Esfera: botón central gira, rueda acerca, Inicio vuelve y «Desde dentro» la
  enseña como un vídeo 360° o una cúpula. Los emisores se seleccionan, se mueven (arrastrar o G), se añaden
  (Mayús+A), se borran y llevan keyframes (I) también encima de la esfera, con su trayectoria.
- **Unir bordes** (Fluido › Gravedad): lo que sale por un lado entra por el otro, sin costura. Se activa solo al
  pasar a la Salida equirectangular con Envolver 360°, y los emisores pueden cruzar la costura de atrás.
- Composición general: **Proyección** Plana o Equirectangular, con su Resolución. Cada capa va en la esfera con la
  forma de la Salida equirectangular de su composición.
- Exportar con Salida equirectangular guarda la imagen 2:1 a la Resolución elegida.

## [0.8.0] - 2026-12-07

Reúne todo lo hecho desde la 0.1.0: emisores en el visor (v0.2), tinta y disparos (v0.3), editor de nodos (v0.4),
línea de tiempo (v0.5), tipos de emisor (v0.6), paneles, composiciones (v0.7), copiar y pegar nodos y la Cometa.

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
- Línea de tiempo (v0.5), como la de After Effects y Blender, en un panel abajo: reproducir/parar, fotograma a
  fotograma, ir al inicio o al final, fotograma actual y segundos, regla con cabezal azul y área de trabajo
  (Inicio y Fin, con asas; B y N la ponen en el fotograma actual).
- Ajustes de la línea de tiempo (Ctrl+K, como Ajustes de composición): fotogramas por segundo (12 a 60),
  duración en fotogramas o segundos, área de trabajo y Bucle. Al cambiar los fps, todo conserva sus segundos.
  Por defecto: 25 fps y 30 segundos.
- Keyframes en cualquier parámetro del fluido o de un emisor: rombo a la izquierda de cada parámetro en
  Propiedades (clic o I añade, Alt+I quita, clic derecho: menú). Verde = animado, amarillo = keyframe aquí.
  Como en After Effects, cambiar un parámetro animado crea o actualiza su keyframe. I en el visor anima la
  posición del emisor seleccionado.
- En la línea de tiempo: una fila por parámetro animado, agrupadas (Fluido, Emisor 1…) y con Resumen; clic y
  rectángulo para seleccionar, arrastrar para mover, X/Supr borrar, F9 suavizado (Easy Ease), Mayús+F9 y
  Ctrl+Mayús+F9 de entrada y de salida, Ctrl+Alt+H mantener (Hold), menú con clic derecho. La forma del
  keyframe dice cómo es (rombo lineal, redondo suavizado, cuadrado mantener). Rueda: zoom en el tiempo.
- Atajos de reproducción: Espacio, ← / →, ↑ / ↓ (o K / J) keyframe siguiente o anterior, Mayús+← / → inicio o
  fin del área de trabajo, R inicio. Nuevo menú Reproducción.
- Reproducción determinista: el mismo fotograma sale siempre igual, en el visor, al volver a él y al exportar.
  Ir hacia atrás recalcula desde el principio («Calculando…»).
- Zoom del visor: rueda hacia el ratón, botón central para mover, Inicio para ajustar, y lista Ajustar / 25 % /
  50 % / 100 % / 200 % / 400 %. Con zoom se dibuja a la resolución de la pantalla: no pierde nitidez.
- Sección Exportar en Propiedades: carpeta (Elegir… con la ventana de Windows, o escribiéndola; se crea si no
  existe; admite tildes y «ñ»), Abrir carpeta, nombre y rango (área de trabajo o todo). Exportar secuencia PNG
  (Ctrl+F12) con barra de progreso, tiempo restante y Cancelar (Esc); los PNG se guardan en paralelo.
- Cuatro tipos de emisor (v0.6), como los tipos de luz de Blender: Gotas, **Chorro continuo**, Disparos y
  **Disparo único**. Se elige en «Tipo» (Propiedades o en su nodo); cambiarlo conserva posición, color, keyframes y
  cables. Cada tipo enseña solo sus ajustes, con su nombre (Caudal, Separación, Momento, Fuerza…), igual en
  Propiedades, en Nodos y en la línea de tiempo.
- Chorro continuo: sale sin parar, como una manguera, desde «Empieza a los» durante «Duración» segundos
  (0 = sin fin), con Caudal y Grosor. En Línea sale por toda la línea a la vez, como una cortina; la Apertura lo
  mece suavemente y con Rueda el color gira (Paso de color = grados por segundo).
- Disparos: «Separación» en segundos entre un disparo y el siguiente, e «Irregularidad» (0 = exacta,
  1 = al azar entre la mitad y vez y media).
- Disparo único: un solo golpe de líquido en su «Momento», con Fuerza, Duración y Grosor.
- Los menús Añadir (Mayús+A en el visor y en Nodos, y el botón «+ Añadir» de la lista de emisores) tienen Gotas,
  Gotas en línea, Chorro continuo, Disparos y Disparo único, cada uno con valores pensados para su tipo.
- Ctrl+Espacio, como en Blender: el panel que está bajo el ratón (Visor, Nodos, Propiedades, Línea de tiempo o
  Información) ocupa toda la ventana; otra vez Ctrl+Espacio y todos vuelven a su sitio y a su tamaño.
- Menú Ventana: poner cualquier panel a pantalla completa, volver a todos y «Restablecer distribución» (los
  paneles como al principio).
- Composiciones (v0.7), como en After Effects. Panel **Proyecto** (encima de Propiedades) con la Composición
  general y la lista de composiciones de nodos: doble clic abre, **Nueva** (vacía o desde el ejemplo «Tinta y
  disparos»), **Importar…** y, con clic derecho, Abrir, Añadir a la composición general, Cambiar nombre, Duplicar,
  Guardar como archivo… y Borrar. Cada composición tiene sus Fluidos, emisores, nodos, keyframes, fondo, duración
  y cabezal. La lista de la cabecera del visor y el menú Composición también cambian lo que se ve.
- Composición general, hecha de capas: arrastra una composición desde el panel Proyecto hasta la línea de tiempo o
  el visor y entra como capa en ese fotograma, encima de las demás.
- Capas en la línea de tiempo: arrastrar la barra la mueve (con sus keyframes), los bordes recortan el principio y
  el final, ojo (visible), solo, orden (Ctrl+] / Ctrl+[; en teclado español, Ctrl++ y Ctrl+`), doble clic abre
  su composición, clic derecho: menú.
  X/Supr borra la capa seleccionada si no hay keyframes seleccionados.
- Propiedades de la capa: Opacidad (con keyframes), Fusión (Normal, Añadir, Pantalla, Multiplicar, Aclarar),
  Visible, Solo, Empieza en, Inicio, Fin, Subir, Bajar y Borrar capa.
- Archivos de composición `.gonxocomp`: guarda una composición y úsala en otro proyecto con Importar….
- Varios Fluidos en una composición: «+» junto al Fluido en Propiedades añade otro (copia del que se edita), con su
  propio estilo, viscosidad, gravedad y resplandor. Se pone encima del anterior con un nodo **Mezclar imágenes**
  (Normal, Añadir, Pantalla, Multiplicar, Aclarar y Opacidad). Cada emisor elige su Fluido en Propiedades
  («Fluido») o con el cable en Nodos; la lista de emisores dice a cuál va cada uno.
- Exportar guarda lo que está abierto: la composición general con todas sus capas, o una composición sola.
- Copiar y pegar nodos, como en Blender: Ctrl+C copia los nodos seleccionados y Ctrl+V los pega donde está el
  ratón, en la misma composición o en otra (ábrela en el panel Proyecto); también en el menú Nodo. Un emisor o un
  Fluido se pega con todos sus ajustes y sus keyframes; los cables entre los nodos copiados se conservan. Un emisor
  pegado sin su Fluido suelta líquido en el Fluido que se edita, y un Fluido pegado se pone encima de lo que ya se
  veía. La Salida no se copia.
- Emisor **Cometa**, el quinto tipo (Mayús+A → Cometa, «+ Añadir», Tipo o el nodo Emisor): una bola que se mueve y
  deja una estela según lo rápido que va. Se anima con keyframes de posición (I en el visor; F9 frena la bola y la
  estela se afina), con un Oscilador en Posición X / Y o con el Recorrido, que la lleva y la trae en su Dirección
  (una Cometa nueva ya viene con Recorrido). Ajustes de la **Bola** (Tamaño, Intensidad, Arrastre: cuánto se lleva
  el líquido que toca) y de la **Estela** (cantidad, Ancho, Velocidad mínima y máxima); despacio no deja estela y,
  cuanto más rápido, más tinta y más ancha. La bola toma la textura del estilo (una gota con relieve en Metal
  líquido, una luz en Tinta luminosa). Modo de color nuevo «Según velocidad»: del Color, despacio, al Color rápido.
  Todo se puede animar con keyframes y mover con nodos.
- Trayectoria en el visor, como el trazado de movimiento de After Effects: el emisor seleccionado que se mueve
  (keyframes, nodos o el Recorrido de una Cometa) enseña su recorrido por el área de trabajo, con un punto por
  fotograma (más separados = más rápido) y un cuadrado en cada keyframe de posición.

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
- Formato de proyecto 5: guarda la línea de tiempo, los keyframes y los ajustes de exportación. Los proyectos
  de formato 1 a 4 se abren con 25 fps, 30 segundos y sin animación.
- El tiempo de la escena es ahora el del fotograma actual (fotograma ÷ fps): el panel Información muestra
  «fotograma N (segundos)». Espacio reproduce o para la línea de tiempo en vez de pausar la simulación.
- Exportar fotograma actual (F12) pasa de la sección Salida a la sección Exportar y guarda en la carpeta elegida
  con el nombre que tendría en la secuencia (nombre_0042.png). La simulación se recalcula desde el fotograma 0,
  así que sale idéntico al de la secuencia.
- Formato de proyecto 6: tipos de emisor y Separación, Irregularidad y Duración del chorro. En los proyectos
  de formato 1 a 5, los emisores de Disparos pasan de «Disparos por segundo» a la misma Separación media con
  Irregularidad 1, y salen igual que antes; sus keyframes pasan a Separación. Un cable que movía «Disparos por
  segundo» pasa a mover «Separación» (revisa su rango: ahora son segundos).
- En la lista de emisores, «+ Punto» y «+ Línea» pasan a ser un solo botón «+ Añadir» con todos los tipos.
  En Propiedades, el antiguo «Tipo» (Punto / Línea) se llama ahora «Forma», y los ajustes van en grupos
  (Tiempo, Lugar, Color).
- La línea entre dos paneles es más ancha (5 píxeles en vez de 2) y oscura, y se ilumina al pasar el ratón: es
  fácil agarrarla y arrastrarla para hacer un panel más grande o más pequeño. El tamaño se recuerda.
- Los estilos ya no cambian los colores: el color lo pone siempre cada emisor y el estilo solo cambia la textura
  (brillo, relieve, metal, tinta). El fondo es de la composición (sección Composición o nodo Salida) y elegir un
  estilo no lo toca.
- Formato de proyecto 7: composiciones, capas y composición general. Los proyectos de formato 1 a 6 se abren como
  «Composición 1» más una composición general con esa composición como única capa, y se ven igual que antes. Si
  el estilo pintaba los emisores con el «color principal», ese color pasa a cada emisor (también sus keyframes y
  cables).
- Los fps son de todo el proyecto (Ctrl+K); cada composición tiene su duración, su área de trabajo y su cabezal.
- Formato de proyecto 8: guarda la Cometa y el modo de color «Según velocidad». Los proyectos de formato 1 a 7 se
  abren igual que antes, sin convertir nada.

### Corregido
- En el buscador de Mayús+A del panel Nodos, el nombre y la categoría ya no se pegan.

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
