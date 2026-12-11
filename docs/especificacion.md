# GonxoVisual – Especificación v1

Copia de trabajo de la especificación. La versión viva (con diagramas) está en
https://claude.ai/artifact/DZY2bjoFgfzHLWEAiDvrp9 · última sincronización: 2026-12-02.

## Qué es GonxoVisual

Herramienta propia para Windows que genera contenido visual: se construye con nodos al estilo Blender y se
anima con una línea de tiempo al estilo After Effects. La versión 1 tiene un objetivo: una pieza de fluidos para
una pantalla LED en 6K y un ambilight sincronizado con ella.

- **Para quién:** Gonzalo, animador que viene de Blender y After Effects. No necesita programar para usarla.
- **Qué hereda de Oceanode:** nodos conectados que se modulan entre sí, presets y salida en directo. No su código.
- **Cómo crece:** cada proyecto nuevo añade un módulo (fluidos, ambilight, partículas, texto…). La base no se rehace.

## Principios de diseño

Si algo existe en Blender o After Effects, en GonxoVisual se llama igual, está en el mismo sitio y usa el mismo atajo.

| Concepto | Viene de | En GonxoVisual |
| --- | --- | --- |
| Editor de nodos | Blender (Shader / Geometry Nodes) | Construir el efecto: fluido, color, máscaras, salidas |
| Grupos de nodos | Blender (Ctrl+G) y macros de Oceanode | Reutilizar un efecto entero como un solo nodo |
| Keyframes con la tecla I | Blender | Animar cualquier parámetro desde el panel o el nodo |
| Capas y modos de fusión | After Effects | Combinar efectos o vídeos en la línea de tiempo |
| Editor de gráficas | After Effects y Blender | Suavizar animaciones con curvas de easing |
| Expresiones | After Effects | Animar sin keyframes: `wiggle`, `time`, `loopOut` |
| Panel Output y Render animación | Blender | Resolución, fotogramas, formato y exportación |
| Cola de render | After Effects | Varias exportaciones seguidas (LED, vertical, redes) |
| Presets y salida en directo | Oceanode | Guardar estados y mostrarlos a pantalla completa |

- **Determinista:** misma escena y semilla = mismo resultado; render 6K, audio y ambilight coinciden fotograma a fotograma.
- **Nada se pierde:** deshacer ilimitado (Ctrl+Z) y autoguardado.
- **Archivos legibles:** el proyecto es un archivo de texto (JSON) que se puede copiar y versionar.

## Interfaz

Una ventana con paneles acoplables como Blender: **Visor** (resultado final, con la proporción de la salida),
**Editor de nodos** (Shift+A añadir, Ctrl+G agrupar), **Propiedades (N)** (parámetros, keyframes con I,
expresiones, pestaña Output, cola de render) y **Línea de tiempo** (capas, keyframes, gráficas, marcadores).

**Estado:** los paneles cambian de tamaño arrastrando la línea que los separa, se acoplan donde se quiera y la
distribución se recuerda. Ctrl+Espacio pone el panel bajo el ratón a pantalla completa, como en Blender; el menú
Ventana hace lo mismo y restablece la distribución inicial. Desde la v0.7 hay un panel **Proyecto** (encima de
Propiedades) con las composiciones, como el panel Proyecto de After Effects.

## Editor de nodos

Entradas a la izquierda, salidas a la derecha y parámetros dentro. Cualquier parámetro puede recibir un cable de
otro nodo (un oscilador mueve un color o un tamaño). La escena se evalúa una vez por fotograma.

| Atajo | Acción |
| --- | --- |
| Shift+A | Añadir nodo (menú con buscador) |
| Ctrl+G / Tab | Agrupar nodos / entrar y salir del grupo |
| Ctrl+C / Ctrl+V | Copiar y pegar nodos, también de una composición a otra (hecho) |
| M | Silenciar nodo (bypass) |
| N | Panel de propiedades del nodo seleccionado |
| I | Insertar keyframe en el parámetro bajo el ratón |
| Ctrl+Mayús+clic | Ver la salida de ese nodo en el visor |
| Ctrl+Z / Ctrl+Mayús+Z | Deshacer / rehacer |

| Nodo | Categoría | Qué hace |
| --- | --- | --- |
| Fluido | Generador | Simulación de líquido con emisores, gravedad y viscosidad |
| Emisor | Generador | Punto, línea o forma por donde entra el líquido |
| Imagen / Vídeo | Entrada | PNG, secuencias o vídeo (por ejemplo, desde After Effects) |
| Audio | Entrada | Archivo o sonido en directo: volumen, bandas, golpes y BPM |
| Máscara | Entrada | Imagen como zona donde el líquido entra o choca |
| Oscilador (LFO) | Control | Seno, sierra, ruido; mueve cualquier parámetro |
| Valor / Mapear | Control | Número fijo y conversión de rangos |
| Material líquido | Aspecto | Brillo, relieve, metalizado, color, sombra |
| Rampa de color | Aspecto | Degradado como el ColorRamp de Blender |
| Mezclar | Composición | Une dos imágenes con modos de fusión |
| Desenfoque / Glow | Efecto | Postprocesado básico |
| Explosión | Efectos | En la Apertura de un Emisor: cada disparo sale en muchos rayos a la vez (hecho) |
| Colisión | Efectos | El líquido de los Emisores o Fluidos conectados choca en vez de atravesarse (hecho) |
| Salida | Opciones de salida | Lo que se ve en el visor y lo que se renderiza |
| Salida equirectangular | Opciones de salida | La composición puesta en una esfera: imagen 2:1 para pantallas esféricas, 360° y cúpulas (hecho) |
| Ambilight | Salida | Lee zonas de la imagen y envía el color a los LEDs |

**Estado en la v0.4:** existen Fluido, Emisor, Salida, Oscilador, Aleatorio, Tiempo, Valor, Matemáticas, Mapear
rango, Color, Combinar HSV y Mezclar color (el resplandor y el material siguen dentro del nodo Fluido). Los nodos
Fluido y Emisor editan los mismos valores que el panel Propiedades; lo que mueve un cable se ve en morado y no se
edita a mano. Faltan Imagen/Vídeo, Audio, Máscara, Rampa de color, Mezclar imágenes, Desenfoque, Ambilight,
grupos (Ctrl+G) y ver la salida de un nodo (Ctrl+Mayús+clic). Desde la v0.5, los parámetros del fluido y de los
emisores se animan también con keyframes (rombo o I en Propiedades). **En la v0.7** (`docs/plan-v0.7.md`) una
composición puede tener varios nodos Fluido, cada uno con su estilo y sus emisores, y existe **Mezclar imágenes**
(Normal, Añadir, Pantalla, Multiplicar, Aclarar y Opacidad) para combinarlos antes de la Salida, que tiene el fondo.

**Efectos (después de la v0.9):** sección «Efectos» del menú Añadir, sin cambio de formato (son nodos normales).
**Explosión** se conecta a la Apertura de un Emisor (un cable directo); su salida lleva la Apertura y, además, el
emisor recibe Rayos (3-48), Onda expansiva e Irregularidad. Cada tipo de emisor la usa a su manera: Disparo único y
Disparos sueltan todos los rayos a la vez y cada uno avanza como un disparo; Gotas, un anillo de gotas; Chorro
continuo, un aspersor de chorros finos (repartiéndose el líquido para que no se sature). La Cometa no explota.
**Colisión** hace que el líquido de lo conectado choque: cada Fluido guarda, a la resolución de la simulación, lo
que lleva de cada emisor que choca (hasta 4 por Fluido) o usa su tinta entera (entrada «Fluidos»); antes de cada
paso se suma lo de todos los Fluidos de la composición y cada cuerpo deja de avanzar hacia el líquido de los otros
de su grupo y se aparta con un empujón acotado (estable con cualquier Fuerza). Hasta 4 nodos Colisión (grupos) por
composición. Los dos tienen una salida Imagen que deja pasar la de sus Fluidos (el del emisor que explota; los que
chocan, con Mezclar Normal uno encima de otro), también silenciados. Pendiente: que el choque pinte (salpicaduras o mezcla de color en el borde) y Colisión con máscaras.

**Propiedades del nodo y keyframes en los nodos (después de la v0.9, sin cambio de formato):** Propiedades enseña
solo el nodo activo (el último seleccionado en el panel Nodos, o el emisor elegido en el visor o en la lista), como
el panel N de Blender, y debajo lo de toda la composición (Composición, lista de Emisores, Salida, Exportar,
Simulación). Fluido, Emisor y Salida tienen sus secciones de siempre (el Fondo y el tipo de salida están en la
Salida); los demás nodos, sus opciones, sus entradas y lo que dan ahora. Toda entrada de número o color de un nodo
lleva keyframes (ruta `node.<id>.<clave>`; las del Fluido, Emisor y Salida siguen con las suyas): rombo en
Propiedades o I / Alt+I encima del valor en el nodo. Lo que se acumula en el tiempo (la fase del Oscilador, el
cambio del Aleatorio) suma la curva de keyframes en vez de multiplicar por el tiempo, para que cambiar la
Frecuencia no haga saltar la onda.

## Línea de tiempo

Como After Effects: composiciones con duración, fps y resolución. Capas (opacidad, fusión, entrada/salida, ojo,
solo), keyframes con I, editor de gráficas (Bézier, F9 Easy Ease), expresiones (`time`, `wiggle(f, a)`,
`loopOut()`, `sin()`, `random(semilla)`), marcadores y reproducción (espacio, flechas, rango B/N).

**Estado en la v0.5** (`docs/plan-v0.5.md`): una línea de tiempo por proyecto con fps, duración, área de trabajo
(B/N) y bucle (Ctrl+K); keyframes con I o con el rombo de cada parámetro del fluido y de los emisores, auto-key
como en After Effects, y en la línea de tiempo mover, borrar, F9 Easy Ease, suavizado de entrada o salida y Hold.
La simulación avanza con pasos fijos: el mismo fotograma sale siempre igual.

**Estado en la v0.7** (`docs/plan-v0.7.md`): composiciones como en After Effects. El panel Proyecto lista la
Composición general y las composiciones de nodos (nueva, importar y guardar como `.gonxocomp`, duplicar, cambiar
nombre, borrar). Cada composición tiene su escena de nodos, keyframes, fondo, duración y cabezal; los fps son de
todo el proyecto. La Composición general está hecha de capas: se crean arrastrando una composición a su línea de
tiempo o al visor, y se mueven, recortan, ocultan, ponen en solo y ordenan; tienen Opacidad (con keyframes) y
Fusión. Cada capa reproduce su composición desde el fotograma 0 en su «Empieza en», así que la misma composición
puesta dos veces puede ir desfasada. Faltan expresiones, marcadores, transformar capas (posición, escala) y
precomposiciones dentro de composiciones (el editor de gráficas y los keyframes en los nodos ya están, ver abajo).

**Trayectoria en el visor** (con la Cometa): el emisor seleccionado que se mueve enseña su recorrido como el
trazado de movimiento de After Effects, un punto por fotograma del área de trabajo (más separados = más rápido) y
un cuadrado en cada keyframe de posición. Se oculta con los Overlays.

**Editor de gráficas y Recorrido pluma (formato 10):** cada tramo entre dos keyframes es una curva Bézier cúbica,
como en After Effects: cada keyframe tiene un asa de salida y otra de entrada con su influencia (qué parte del
tramo ocupa, de 0,01 a 1) y su velocidad (unidades por fotograma). Sin tocar, las asas son las de siempre
(influencia 1/3; Lineal = la pendiente del tramo, Suavizado = plana), así que los proyectos anteriores se ven
igual; las cambiadas a mano se guardan en `in` / `out`. El Editor de gráficas (clic derecho › Editor de gráficas,
Mayús+F3 o el botón «Gráficas») cambia las filas de la línea de tiempo por las curvas de lo seleccionado (los
colores, un canal por curva) con el valor en vertical (se ajusta solo, quieto mientras se arrastra); los
keyframes seleccionados enseñan sus asas: arrastrarlas cambia influencia y velocidad, y la otra asa sigue en línea
si lo estaba (Alt las separa). F9, Lineal y los demás suavizados vuelven a las asas automáticas.
El nodo **Recorrido pluma** (categoría Animación, `src/modules/path/`) guarda un trazo Bézier en el propio nodo
(`Node::data`: puntos con sus asas, esquina o suave, y cerrado) dibujado en el visor con la herramienta Pluma
mientras el nodo está seleccionado; su Progreso (0 a 100 %, con keyframes del principio al final del área de
trabajo al crearlo) da la Posición X / Y y la Dirección del punto que lo recorre, por la longitud del trazo
(velocidad constante) o por tramos. Conectado a la posición de un emisor, su trayectoria se ve en el visor; la
Dirección conectada a la del emisor lo orienta hacia donde va.

**Ángulos con vueltas (sin cambio de formato):** como la Rotación de After Effects, los ángulos (Dirección del
emisor, los del Fluido y la Esfera, y las entradas de ángulo de los nodos) guardan sus vueltas en vez de quedarse en
0–360°: 450° se enseña «1x +90°» (vueltas hacia el cero: -450° = «-1x -90°») y se edita en dos casillas, vueltas y
grados. Así, de un keyframe en 90° a otro en «1x +90°» hay una vuelta entera en el mismo sentido. La flecha del
visor y el dial suman las vueltas al girar (siempre el giro más corto desde el valor anterior). Se guardan hasta
1000 vueltas (`limitAngle`); los ángulos ya eran números en el proyecto, así que los antiguos se abren igual.

## Render y exportación

Fotograma a fotograma a la resolución final (no en tiempo real). Panel Output (resolución libre, fps, rango,
formato, carpeta), cola de render y codificación con FFmpeg (NVENC si hay NVIDIA).

**Estado en la v0.5:** secuencia PNG (o un fotograma) a la resolución de salida en la carpeta elegida, con nombre,
rango (área de trabajo o todo), progreso y cancelar; recalcula desde el fotograma 0. El visor tiene zoom (rueda,
25–400 %) sin perder nitidez. Desde la v0.7 se exporta lo que está abierto: la composición general con todas
sus capas o una composición sola. Faltan EXR, vídeo (H.265, HAP, ProRes), cola de render y datos de ambilight.

**Salida equirectangular** (formato de proyecto 9): en vez de la Salida normal, una composición puede tener la
Salida equirectangular (las dos están en la sección «Opciones de salida» del menú Añadir; elegir una sustituye a
la otra con sus cables). Pone la composición plana en una esfera y saca la imagen equirectangular 2:1 (de 2048 x
1024 a 8192 x 4096) que usan las pantallas esféricas, los vídeos 360° y las cúpulas. Formas: Envolver 360° (Giro,
Latitud, Alto; con «Unir bordes» en el Fluido el líquido cruza la costura de atrás), Plano en la esfera (proyección
gnomónica como VR Plane to Sphere de After Effects: Giro, Latitud, Ancho, Rotación) y Domo (equidistante azimutal,
como un planetario: Giro, Inclinación, Apertura). Los ajustes se animan y aceptan cables. El visor tiene «Vista»
Plano / Equirectangular / Esfera (3D desde fuera o desde dentro) y en las tres se editan los emisores. La
composición general tiene «Proyección» Plana o Equirectangular: cada capa se pone en la esfera con la forma de su
composición. La simulación sigue siendo plana (la composición a la resolución de la Salida del proyecto); la
esfera es solo la forma de ponerla. Pendiente: emisores pensados para la esfera (distancias iguales en toda ella)
y exportar a la vez la versión plana.

| Formato | Para qué | Notas |
| --- | --- | --- |
| Secuencia PNG / EXR | Máxima calidad, retocar en After Effects | Ocupa mucho |
| H.265 / HEVC (MP4) | Entrega en 6K con tamaño razonable | H.264 no admite más de 4096 px de ancho |
| HAP / HAP Q | Reproductores LED y media servers | Archivos grandes, lectura muy rápida |
| ProRes 4444 | Intercambio con After Effects, con transparencia | Archivos grandes |
| Datos ambilight (CSV / JSON) | Luces sincronizadas con el vídeo | Un color por zona y fotograma |

## Módulo de fluidos

Simulación 2D en GPU a baja resolución, dibujada a la resolución final. Gravedad, viscosidad, remolinos,
desvanecimiento; emisores animables; obstáculos y máscaras desde imagen o vídeo; material líquido; repetible con
la misma semilla.

Emisores de cinco tipos, como los tipos de luz de Blender: Gotas, Chorro continuo (sale seguido durante un
tiempo, también a lo largo de una línea), Disparos (chorros que avanzan como un cometa, cada «Separación» segundos,
con Irregularidad), Disparo único (en su Momento, con Fuerza y Duración) y Cometa (más abajo). Zona de salida y
color fijo, al azar o en rueda. **Estado en la v0.6** (`docs/plan-v0.6.md`): los cuatro tipos, con su tiempo en segundos de la línea de
tiempo. Estilo «Tinta luminosa» con resplandor y paredes cerradas para acercarse al vídeo de referencia de Gonzalo
(tinta de colores puros, un disparo de color nuevo cada segundo, el color acumulado en los bordes).

**Desde la v0.7** el color lo pone siempre cada emisor: el estilo (Metal líquido, Mercurio, Miel, Iridiscente,
Lava, Perla, Tinta luminosa) solo cambia la textura y no toca ni los colores ni el fondo. Varios Fluidos en una
composición permiten mezclar texturas: cada emisor va al Fluido que elige.

**Cometa** (quinto tipo de emisor, formato de proyecto 8): una bola que se mueve y deja una estela según su
velocidad. Se mueve con keyframes de posición (F9 la frena y la estela se afina), con un Oscilador en Posición X / Y
o con el Recorrido (va y viene sola en su Dirección). Quieta no deja nada; entre «Velocidad mínima» y «Velocidad
máxima» (en alturas de imagen por segundo) la estela gana tinta y anchura. Ajustes en dos grupos: **Bola**
(Tamaño, Intensidad, Arrastre: cuánto empuja el líquido y deja remolinos) y **Estela** (cantidad, Ancho, Velocidad
mínima y máxima). Modo de color nuevo «Según velocidad»: del Color (despacio) al Color rápido. La bola se dibuja
encima de la tinta con volumen, así que el estilo le da brillo; la estela es tinta normal del fluido. Determinista:
la velocidad sale de la posición del paso anterior de la simulación, y un salto brusco (keyframe Hold) no pinta
una raya. Pendiente: recorrido dibujado con un «Progreso» animable y física con rebotes en las paredes.

## Módulo de ambilight

1. Zonas dibujadas sobre el visor, cada una asociada a sus LEDs.
2. Muestreo de color medio o dominante con control de saturación y brillo.
3. Suavizado en el tiempo contra parpadeos.
4. Salida en directo por Art-Net, sACN, WLED o puerto serie.
5. Grabación de un archivo de datos sincronizado con el render.

Visor simulado de las tiras LED alrededor de la pantalla.

## Módulo de audio reactivo

Nodo Audio: archivo (WAV, MP3) en la línea de tiempo o entrada en directo. Salidas: volumen, graves, medios,
agudos, espectro (8–64 bandas), golpes y BPM. Controles: ganancia, umbral, ataque y caída. En render se analiza
fotograma a fotograma (sincronía exacta, audio incluido en el archivo). En directo, latencia objetivo < 50 ms.

## Arquitectura técnica

C++17 · openFrameworks 0.12 · ImGui (docking) · FFmpeg · Windows 10/11 x64. Capas: Interfaz → Núcleo (grafo de
nodos, animación, proyecto) → Módulos (fluidos, ambilight, imagen y vídeo, futuros) → Motor gráfico (OpenGL) →
Salidas (ventana en vivo, render a disco, luces). Los módulos solo hablan con el núcleo.

## Hardware recomendado

| Componente | Mínimo | Recomendado |
| --- | --- | --- |
| Sistema | Windows 10 64 bits | Windows 11 64 bits |
| Tarjeta gráfica | NVIDIA RTX 3060, 8 GB | NVIDIA RTX 4070 o superior, 12 GB o más |
| Procesador | 6 núcleos | 8 núcleos o más |
| Memoria RAM | 16 GB | 32 GB |
| Disco | SSD con 500 GB libres | SSD NVMe de 2 TB para renders |
| Red (ambilight) | Ethernet | Ethernet dedicada para Art-Net |

## Plan por fases

1. **Base y fluidos** (≈ 4 semanas): editor de nodos mínimo, fluido, material, LFO, render 6K. Hito: primera pieza 6K.
2. **Luz y sonido** (≈ 3 semanas): ambilight por zonas, Art-Net/sACN/WLED, nodo Audio. Hito: luz y sonido sincronizados.
3. **Línea de tiempo** (≈ 3–4 semanas): capas, keyframes, gráficas, expresiones. Hito: animar sin código.
4. **Crecer** (continuo): cola de render, grupos de nodos, módulos por proyecto.

## Decisiones pendientes

- [ ] Resolución exacta de la pantalla LED en píxeles.
- [ ] Formato y códec que pide el reproductor o media server.
- [ ] Duración de la pieza y si debe hacer bucle perfecto.
- [ ] Cómo se reproduce el ambilight (en directo o con archivo de datos).
- [ ] Controlador de LEDs, protocolo y número de LEDs o zonas.
- [ ] Tarjeta gráfica y procesador del ordenador de uso.
- [ ] Fecha de entrega del proyecto actual.
