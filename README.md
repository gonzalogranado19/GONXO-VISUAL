# GonxoVisual

Programa propio para crear contenido visual generativo en Windows: pantallas LED (hasta 6K y más),
ambilight y piezas reactivas al sonido. Se construye con nodos al estilo Blender y se anima con una
línea de tiempo al estilo After Effects. Toma las ideas de Oceanode (Playmodes) pero es una base propia.

**Versión actual: 0.9.0** · fluido líquido con emisores (gotas, chorros, disparos y cometa), editor de nodos,
línea de tiempo con keyframes, composiciones con capas, salida equirectangular para esferas, vídeos 360° y
cúpulas (con vista 3D), y exportación PNG a cualquier resolución.
La especificación completa está en [docs/especificacion.md](docs/especificacion.md).

## Descargar el programa (sin compilar)

Cada vez que se sube un cambio, GitHub compila el programa solo:

1. En GitHub, abre la pestaña **Actions** y entra en la última ejecución con el círculo verde.
2. Abajo, en **Artifacts**, descarga el ZIP `GonxoVisual-...`.
3. Descomprímelo y abre `GonxoVisual.exe`.

Las versiones publicadas (v0.1.0, v0.2.0…) están en la sección **Releases** del repositorio.

## Compilar en tu ordenador

Requisitos: Windows 10/11 de 64 bits y Visual Studio 2022 con «Desarrollo para el escritorio con C++».

1. Doble clic en `scripts\compilar.bat`. La primera vez descarga openFrameworks (unos 700 MB)
   y compila todo: tarda entre 10 y 20 minutos. Las siguientes, mucho menos.
2. El programa queda en `bin\GonxoVisual.exe`.

También puedes abrir `GonxoVisual.sln` en Visual Studio (después de ejecutar `scripts\setup.ps1`
o `compilar.bat` una vez), elegir **Release** y **x64** y pulsar F5.

## Uso rápido

| Tecla | Acción |
| --- | --- |
| Espacio | Reproducir / parar |
| ← / → | Fotograma anterior / siguiente |
| ↑ / ↓ (o K / J) | Keyframe siguiente / anterior |
| Mayús+← / Mayús+→ | Inicio / fin del área de trabajo |
| R | Ir al inicio (otra vez: reiniciar la simulación) |
| Ctrl+K | Ajustes de la línea de tiempo (fps, duración, área de trabajo, bucle) |
| Ctrl+Espacio | Panel bajo el ratón a pantalla completa / volver a todos (como en Blender) |
| F12 / Ctrl+F12 | Exportar el fotograma actual / la secuencia PNG |
| Ctrl+N / Ctrl+O / Ctrl+S | Nuevo / abrir / guardar proyecto (`.gonxo`) |
| Ctrl+] / Ctrl+[ | Subir / bajar la capa seleccionada (composición general; en teclado español, Ctrl++ y Ctrl+`) |
| Ctrl+Z / Ctrl+Mayús+Z | Deshacer / rehacer |

Keyframes, como en Blender y After Effects: en Propiedades, el rombo a la izquierda de cada parámetro (o I con
el ratón encima) pone un keyframe en el fotograma actual; Alt+I lo quita. Verde = animado, amarillo = keyframe en
este fotograma. Cambiar un parámetro animado crea su keyframe solo. I en el visor anima la posición del emisor
seleccionado. Las entradas de los nodos (la Frecuencia del Oscilador, por ejemplo) también: rombo en Propiedades o
I con el ratón encima del valor en el nodo.

Ángulos con vueltas, como la Rotación de After Effects: la Dirección (y cualquier ángulo) se escribe en vueltas y
grados, «1x +90°» = una vuelta y 90° = 450°. Un keyframe en 90° y otro en «1x +90°» dan una vuelta entera en el
mismo sentido; «-1x» va hacia el otro lado. Girar la flecha del emisor en el visor o el dial suma las vueltas.

Propiedades (panel de la derecha), como el panel N de Blender: enseña el nodo seleccionado en el panel Nodos (o el
emisor elegido en el visor) y, debajo, lo de toda la composición: Composición, Emisores (la lista), Salida,
Exportar y Simulación.

Línea de tiempo (panel de abajo, con el ratón encima):

| Tecla | Acción |
| --- | --- |
| Clic / arrastrar en la regla | Mover el cabezal |
| Clic / rectángulo / Mayús+clic | Seleccionar keyframes / añadir a la selección |
| Arrastrar | Mover los keyframes seleccionados |
| X o Supr | Borrar |
| F9 / Mayús+F9 / Ctrl+Mayús+F9 | Suavizado (Easy Ease) / de entrada / de salida |
| Ctrl+Alt+H | Mantener (Hold) |
| A / Alt+A | Seleccionar todo / nada |
| B / N | Inicio / fin del área de trabajo en el fotograma actual |
| Rueda / Ctrl+rueda / Mayús+rueda | Zoom / desplazar en el tiempo / subir y bajar |
| Botón central / Inicio | Mover la vista / encuadrar todo |
| Mayús+F3 (o clic derecho › Editor de gráficas, o el botón «Gráficas») | Editor de gráficas / volver a los keyframes |

Editor de gráficas, como el de After Effects y Blender: la curva de cada parámetro animado (el valor en vertical).
Selecciona keyframes con clic o un rectángulo y salen sus **asas**: el largo del asa dice cuánto dura la
aceleración o el frenado y su inclinación, la velocidad (asa plana = parado). Las dos asas de un keyframe se
mueven juntas (curva suave); con Alt, solo la que arrastras. Arrastrar un keyframe lo mueve en el tiempo y en el
valor (Mayús: solo en una dirección). A la izquierda, clic en un parámetro para ver solo su curva (Mayús: añadir o
quitar; «Resumen»: todas). F9 o Lineal en el clic derecho devuelven la curva a como era.

Visor: rueda para acercar o alejar hacia el ratón, botón central para mover la imagen, Inicio para ajustar
(o la lista de zoom de la cabecera: Ajustar, 25 %… 400 %).

Emisores (con el ratón sobre el visor, como en Blender):

| Tecla | Acción |
| --- | --- |
| Mayús+A | Añadir emisor donde está el ratón: Gotas, Gotas en línea, Chorro continuo, Disparos, Disparo único o Cometa |
| Clic / arrastrar | Seleccionar / mover. Arrastra la punta de la flecha para cambiar dirección y empuje (Ctrl: pasos de 15°) |
| G | Mover con el ratón (clic o Intro confirma, clic derecho o Esc cancela) |
| Mayús+D | Duplicar y mover |
| X o Supr | Borrar |
| H / Alt+H | Ocultar / mostrar ocultos |
| Mayús+Alt+Z | Mostrar u ocultar los gizmos (botón «Overlays») |

Nodos (panel debajo del visor, con el ratón encima, como en Blender):

| Tecla | Acción |
| --- | --- |
| Mayús+A o clic derecho | Añadir nodo (con buscador: escribe y pulsa Intro) |
| Arrastrar un conector | Unir con un cable. Desde una entrada con cable: soltarlo o llevarlo a otra |
| Ctrl+clic derecho y arrastrar | Cortar cables (cuchillo) |
| Clic / arrastrar en el fondo | Seleccionar / seleccionar con rectángulo (Mayús: añadir) |
| G / Mayús+D | Mover / duplicar y mover |
| Ctrl+C / Ctrl+V | Copiar / pegar donde está el ratón, también en otra composición (ábrela en el panel Proyecto). Un emisor o un Fluido se pega con sus ajustes y sus keyframes |
| X o Supr | Borrar |
| M / H | Silenciar / plegar |
| A / Alt+A | Seleccionar todo / nada |
| Rueda / botón central / Inicio | Zoom / mover la vista / encuadrar todo |

Ejemplo: Mayús+A → «Oscilador», y arrastra su salida «Valor» hasta Fluido › Resplandor › Intensidad: el
resplandor late. Lo que mueve un nodo sale en morado en Propiedades.

Efectos (Mayús+A › **Efectos**):
- **Explosión**: arrastra su salida hasta la **Apertura** de un Emisor (sección Chorro). Cada disparo sale en
  muchos rayos a la vez, en todas las direcciones: Rayos, Apertura (360° = todo alrededor; menos = abanico), Onda
  expansiva e Irregularidad. Con Disparo único es una explosión en su Momento; con Gotas, un anillo de gotas; con
  Chorro continuo, un aspersor.
- **Colisión**: conecta a «Emisores» la salida de dos o más emisores (o a «Fluidos» la Imagen de dos o más
  Fluidos) y su líquido choca en vez de atravesarse. Los emisores siguen conectados también a su Fluido. Fuerza
  0 = se atraviesan; 1 = chocan; más = se apartan con más fuerza.
- Los dos tienen una salida verde **Imagen**: llévala a la Salida (o a Mezclar imágenes) y deja pasar la imagen de
  sus Fluidos, para que la cadena acabe en la Salida como en Blender.

Animación (Mayús+A › **Animación**):
- **Recorrido pluma**: un trazo que dibujas en el visor, como con la Pluma de After Effects, y un punto que lo
  recorre. Con el nodo seleccionado: clic en el visor pone un punto (arrastrando, curva), clic en la curva añade
  un punto en medio, arrastra puntos y asas (Alt: asas por separado), Alt+clic cambia un punto entre esquina y
  suave, clic en el primero cierra el trazo, X borra el punto y Esc termina. Conecta sus salidas **Posición X** y
  **Posición Y** a las de un Emisor (sección Lugar; y Dirección a su Dirección para que apunte hacia donde va). El
  **Progreso** (0 a 100 %) sale con dos keyframes, al principio y al final del área de trabajo: muévelos o cambia
  su curva en el Editor de gráficas para que acelere o frene. «Velocidad constante» lo recorre siempre igual de
  rápido aunque los puntos estén a distinta distancia.

Tipos de emisor (en Propiedades › Tipo, o en su nodo; cambiarlo conserva posición, color, keyframes y cables):
**Gotas** sueltas sin parar; **Chorro continuo**, que sale seguido desde «Empieza a los» durante «Duración»
(0 = sin fin); **Disparos**, uno cada «Separación» segundos; **Disparo único**, en su «Momento», con su Fuerza
y su Duración; y **Cometa**, una bola que se mueve y deja una estela según lo rápido que va.

Cometa: muévela con keyframes de posición (I en el visor, cambia de fotograma, muévela con G y otra vez I; F9 en
la línea de tiempo la frena y la estela se afina), con un Oscilador en Posición X / Y o con el Recorrido (va y
viene sola en su Dirección). Despacio no deja estela; cuanto más rápido, más tinta y más ancha (Bola: Tamaño,
Intensidad, Arrastre; Estela: cantidad, Ancho, Velocidad mínima y máxima). Con el modo de color «Según velocidad»
pasa del Color al Color rápido. El emisor seleccionado que se mueve enseña su trayectoria en el visor, como en
After Effects: un punto por fotograma (más separados = más rápido) y un cuadrado en cada keyframe.

Composiciones, como en After Effects (panel **Proyecto**, encima de Propiedades): cada composición es una escena
de nodos con sus Fluidos, emisores y keyframes. Doble clic la abre; **Nueva** crea otra y **Importar…** trae un
archivo `.gonxocomp` (clic derecho › Guardar como archivo… para crearlo). La **Composición general** está hecha de
capas: arrastra una composición desde el panel Proyecto hasta la línea de tiempo o el visor. En la línea de
tiempo, arrastra la barra de una capa para moverla y sus bordes para recortarla; ojo, solo, Ctrl+] / Ctrl+[ para
subirla o bajarla, doble clic para abrir su composición. En Propiedades, cada capa tiene Opacidad (con keyframes)
y Fusión (Normal, Añadir, Pantalla, Multiplicar, Aclarar). Exportar guarda lo que está abierto.

Esfera (pantallas esféricas, vídeos 360° y cúpulas): en el panel Nodos, Mayús+A › **Opciones de salida** ›
**Salida equirectangular** sustituye a la Salida (o selecciona el nodo Salida y en Propiedades › Salida elige
Equirectangular). Elige la
Forma: **Envolver 360°** da la vuelta entera, como la etiqueta de una lata (activa «Unir bordes» en el Fluido para
que no se vea la costura de detrás); **Plano en la esfera** pega la composición en una parte de la esfera; **Domo**
la pone como la cúpula de un planetario. En el visor, **Vista** cambia entre Plano, Equirectangular (lo que se
exporta, 2:1) y **Esfera** en 3D: botón central para girar, rueda para acercar, Inicio para volver y «Desde dentro»
para verla como un vídeo 360°. Los emisores se mueven y se editan también sobre la esfera. En la composición
general, **Proyección › Equirectangular** pone cada capa en la esfera.

Varios Fluidos: con un Fluido seleccionado, en Propiedades, «+» junto al Fluido añade otro con su propio estilo, viscosidad y gravedad (se
mezclan con el nodo Mezclar imágenes); en cada emisor, «Fluido» elige a cuál va. El estilo solo cambia la textura:
el color lo pone siempre cada emisor y el fondo, la composición.

Para empezar rápido con tinta de colores: **Archivo → Nuevo desde ejemplo → Tinta y disparos**
(estilo Tinta luminosa con resplandor, un emisor de disparos y paredes cerradas).

Paneles: arrastra la línea oscura entre dos paneles para hacer uno más grande o más pequeño (se ilumina al pasar
el ratón). Arrastrando su pestaña, un panel se mueve y se acopla en otro sitio. La distribución se recuerda;
**Ventana → Restablecer distribución** la deja como al principio.
Exportar (sección de Propiedades): elige la carpeta con **Elegir…**, el nombre y el rango (área de trabajo o
toda la línea de tiempo) y pulsa **Exportar secuencia PNG**: salen `nombre_0000.png`, `nombre_0001.png`… a la
resolución de salida (con Salida equirectangular, la imagen 2:1 de su Resolución). Sin carpeta elegida, se
guardan en `bin\data\renders`.

## Estructura

| Carpeta | Contenido |
| --- | --- |
| `src/` | Código de GonxoVisual (`core/` base, `modules/` un módulo por tipo de efecto) |
| `scripts/` | `setup.ps1` descarga dependencias, `compilar.bat` compila |
| `tools/` | `generar_vcxproj.py` regenera el proyecto de Visual Studio al añadir archivos |
| `docs/` | Especificación y documentación |
| `external/` | openFrameworks y ofxImGui descargados (no se suben a GitHub) |
| `.github/workflows/` | Compilación automática en GitHub |

## Tecnología

C++17 · openFrameworks 0.12.1 · Dear ImGui (ofxImGui) · OpenGL 3.3 · Visual Studio 2022 (v143).
