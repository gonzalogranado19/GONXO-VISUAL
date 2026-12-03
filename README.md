# GonxoVisual

Programa propio para crear contenido visual generativo en Windows: pantallas LED (hasta 6K y más),
ambilight y piezas reactivas al sonido. Se construye con nodos al estilo Blender y se anima con una
línea de tiempo al estilo After Effects. Toma las ideas de Oceanode (Playmodes) pero es una base propia.

**Versión actual: 0.1.0** · ventana con visor, fluido líquido, exportación PNG a cualquier resolución.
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
| Espacio | Pausa / continuar |
| R | Reiniciar la simulación |
| Ctrl+N / Ctrl+O / Ctrl+S | Nuevo / abrir / guardar proyecto (`.gonxo`) |
| Ctrl+Z / Ctrl+Mayús+Z | Deshacer / rehacer |

Emisores (con el ratón sobre el visor, como en Blender):

| Tecla | Acción |
| --- | --- |
| Mayús+A | Añadir emisor (Punto, Línea o Disparos) donde está el ratón |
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
| X o Supr | Borrar |
| M / H | Silenciar / plegar |
| A / Alt+A | Seleccionar todo / nada |
| Rueda / botón central / Inicio | Zoom / mover la vista / encuadrar todo |

Ejemplo: Mayús+A → «Oscilador», y arrastra su salida «Valor» hasta Fluido › Resplandor › Intensidad: el
resplandor late. Lo que mueve un nodo sale en morado en Propiedades.

Para empezar rápido con tinta de colores: **Archivo → Nuevo desde ejemplo → Tinta y disparos**
(estilo Tinta luminosa con resplandor, un emisor de disparos y paredes cerradas).

Los paneles se pueden arrastrar y acoplar donde quieras; la distribución se recuerda.
Los PNG exportados se guardan en `bin\data\renders`.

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
