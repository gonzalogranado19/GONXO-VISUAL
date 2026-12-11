# CLAUDE.md – GonxoVisual

Instrucciones para Claude (Claude Code) al trabajar en este repositorio.

## Qué es

GonxoVisual es el programa propio de Gonzalo (animador que viene de Blender y After Effects, no programador)
para generar contenido visual en Windows: piezas para pantallas LED en 6K, ambilight sincronizado y
animaciones reactivas al sonido. Se inspira en los principios de Oceanode (Playmodes Studio): nodos que se
modulan entre sí, presets y salida en directo. No usa su código.

La especificación está en `docs/especificacion.md` (la versión viva: https://claude.ai/artifact/DZY2bjoFgfzHLWEAiDvrp9).
Léela antes de añadir funciones grandes.

## Reglas de producto

- **Familiar para Blender y After Effects:** si algo existe allí, aquí se llama igual, está en el mismo sitio y
  usa el mismo atajo (Shift+A añadir nodo, I keyframe, N panel de propiedades, Ctrl+G agrupar, F9 easy ease…).
- **Interfaz en castellano**, textos cortos, tooltips `(?)` para explicar parámetros.
- **Determinista:** misma escena + misma semilla = mismo resultado. El render es fotograma a fotograma, no en
  tiempo real, para que el 6K, el audio y el ambilight coincidan.
- **Solo Windows 10/11 x64.**
- **Crece por módulos** (`src/modules/<modulo>/`); un módulo nuevo no debe obligar a cambiar los demás.

## Tecnología y compilación

- C++17, openFrameworks **0.12.1** (release oficial para VS), ofxImGui (jvcleave, develop) **fijado** en el
  commit indicado en `scripts/setup.ps1`, OpenGL 3.3 core, Visual Studio 2022 toolset v143.
- Las dependencias se descargan en `external/` con `scripts/setup.ps1` (no se versionan).
- Compilar: `scripts\compilar.bat` (Release) o `scripts\compilar.bat Debug`. Log en `compilacion.log`.
- `GonxoVisual.vcxproj` y `.filters` se **generan** con `python tools/generar_vcxproj.py`: ejecútalo tras
  añadir o quitar archivos en `src/` y versiona el resultado. No edites la lista de archivos a mano (si en el PC no
  hay Python, añádelos a mano igual que lo haría el script: carpetas y archivos en orden alfabético, `.cpp` en
  ClCompile antes de los de ofxImGui, `.h` en ClInclude y su `<Filter>` en el `.filters`).
- GitHub Actions (`.github/workflows/compilar.yml`) compila en cada push y en cada PR; una etiqueta `vX.Y.Z`
  publica una Release con el ZIP.
- Cambiar la versión de openFrameworks o de ofxImGui es una decisión explícita: actualiza `setup.ps1`, comprueba
  que compila y anótalo en el CHANGELOG.

## Código

- Espacio de nombres `gv`. Código y comentarios: identificadores en inglés, comentarios en castellano.
- `src/core/` base (versión, proyecto), `src/modules/` efectos y salidas, `src/ofApp.*` interfaz.
- Shaders GLSL `#version 330` dentro del código del módulo mientras sean pocos.
- Pases de GPU: guardar y restaurar framebuffer, viewport y blending (ver `FluidSim::update`).
- Proyectos `.gonxo` (JSON). Si cambia su estructura: sube `kProjectFormat` en `src/core/Version.h` y añade la
  conversión del formato anterior en `Project.cpp`. Nunca romper proyectos antiguos.
- Errores para el usuario: `setStatus(texto, true)` (panel Información + `bin/data/gonxovisual.log`).

## Forma de trabajar

1. Cada cambio en una rama (`feature/...`, `fix/...`), con commits pequeños y mensajes en castellano.
2. Compilar en local con `scripts\compilar.bat` si hay Visual Studio; si no, apoyarse en GitHub Actions.
3. Gonzalo prueba en su PC (pantalla, gráfica, luces). Pide el log o una captura si algo falla.
4. Al terminar una función: actualizar `CHANGELOG.md` (sección «Sin publicar») y, si cambia el plan,
   `docs/especificacion.md`.
5. Publicar versión: subir `kVersion`, mover el CHANGELOG a la nueva versión, etiqueta `vX.Y.Z`.
6. Explica a Gonzalo los cambios en lenguaje sencillo, sin jerga de programación.

## Plan

Fase 1 Base y fluidos (render 6K) → Fase 2 Luz y sonido (ambilight, nodo Audio) → Fase 3 Línea de tiempo
(capas, keyframes, gráficas, expresiones) → Fase 4 Crecer (cola de render, grupos de nodos, módulos).
Estado: **0.1.0** = ventana, visor, fluido, exportación PNG, proyectos (compila en el PC de Gonzalo).
**0.8.0** (2026-12-07) = todo lo de abajo hasta la Cometa, unido a `main` (las ramas `feature/...` se encadenan
una sobre otra; las nuevas salen de `main`).
**0.9.0** (2026-12-07) = la Salida equirectangular, unida a `main`.
v0.2 – emisores en el visor (`docs/plan-v0.2.md`): hecha en la rama `feature/emisores`.
v0.3 – tinta y disparos (`docs/plan-v0.3.md`): hecha en la rama `feature/tinta-disparos`.
v0.4 – editor de nodos (`docs/plan-v0.4.md`): hecha en la rama `feature/editor-nodos` (formato 4). Panel Nodos como
Blender; osciladores y otros nodos de control mueven cualquier parámetro del fluido o de un emisor.
v0.5 – línea de tiempo, zoom del visor y secuencia PNG (`docs/plan-v0.5.md`): hecha en la rama
`feature/linea-tiempo` (formato 5). Keyframes con rombo/I en Propiedades (`src/core/anim/`), simulación con pasos
fijos por fotograma (determinista), exportación PNG en la carpeta elegida (`src/core/WinFiles.*`, rutas UTF-8).
v0.6 – tipos de emisor (`docs/plan-v0.6.md`): hecha en la rama `feature/tipos-emisor` (formato 6). `Emitter::mode` =
Gotas, Disparos, Chorro continuo o Disparo único; nombres y visibilidad de cada ajuste según el tipo en
`emitterParamLabel` / `emitterParamUsed` (FluidNodes), compartidos por Propiedades, Nodos y línea de tiempo.
Paneles (rama `feature/paneles`, sobre `feature/tipos-emisor`, sin cambio de formato): línea entre paneles de 5 px,
Ctrl+Espacio maximiza el panel bajo el ratón (`ofApp::beginPanel` / `panelHidden`), menú Ventana con Restablecer.
v0.7 – composiciones (`docs/plan-v0.7.md`): hecha en la rama `feature/composiciones` (sobre `feature/paneles`,
formato 7). `ProjectData` = composiciones (`Composition`: Fluidos, emisores, nodos, animación, fondo) + composición
general (`GeneralComp`: capas `Layer`, `src/core/Layer.*`). Varios Fluidos por composición (nodo Mezclar imágenes);
el estilo solo cambia la textura, el color es de cada emisor. `CompPlayer` / `Compositor`
(`src/modules/fluid/CompPlayer.*`) simulan y mezclan; la interfaz va en `ofApp.cpp`, `ofAppPanels.cpp` (Propiedades,
Proyecto, Información) y `ofAppProject.cpp` (archivos, composiciones, deshacer, exportar). Lo que cambia la lista
de composiciones o el proyecto entero se hace con `later(...)` al principio del fotograma siguiente.
Copiar y pegar nodos (rama `feature/copiar-pegar`, sobre `feature/composiciones`, sin cambio de formato):
Ctrl+C / Ctrl+V en `NodeEditor` (portapapeles en memoria, sirve entre composiciones y proyectos); lo que vive fuera
del nodo viaja con `NodeHost::copyExtra` / `onPasted` (en `CompNodeHost`: el emisor o el Fluido y sus keyframes).
Cometa (rama `feature/cometa`, sobre `feature/copiar-pegar`, formato 8): `Emitter::Comet`, una bola que se mueve
(keyframes, Oscilador o Recorrido, `cometPosition`) y deja estela según su velocidad (`FluidSim::emitComet`, con la
posición del paso anterior en `EmitterState`; un salto > 0,25 no pinta). La bola se dibuja al renderizar encima de
la tinta (`drawBalls`, recibe los emisores en `render`). Ajustes en secciones Bola / Estela (`emitterParamSection`,
`NodeHost::section`); color «Según velocidad» (`SpeedColor`, `color2`). Trayectoria del emisor seleccionado en el
visor: `ofApp::drawMotionPath` (caché hasta que cambia `editCount`). Pendiente: recorrido dibujado con Progreso y
rebotes.
v0.9 – Salida equirectangular (rama `feature/salida-equirectangular`, sale de `main`, formato 9): categoría de nodos
«Opciones de salida» con "output" y "outputEquirect" (una por composición; `findOutput`, `switchOutput` en
FluidNodes). Ajustes `Composition::sphere` (`SphereSettings`, matemáticas en `src/core/Sphere.*`: Envolver 360°,
Plano en la esfera, Domo; rutas de animación "sphere.<clave>"). Pases de GPU en `src/modules/sphere/SphereRender.*`
(plana → equirectangular y la esfera 3D del visor). `ofApp::renderEquirect` pinta la composición plana y la pone en
la esfera (también la general, `GeneralComp::equirect`). Visor: `viewMode` Plano / Equirectangular / Esfera
(`SphereCamera`); los gizmos de emisores usan un `ViewMap` (EmitterEditor) para ir sobre la esfera.
`FluidParams::wrapX` («Unir bordes»): texturas en REPEAT horizontal y sin paredes a los lados.
Explosión y Colisión (rama `feature/explosion-colision`, sale de `main`, sin cambio de formato): categoría de nodos
«Efectos». Explosión: `evaluateComp` mira si la Apertura de un emisor viene directa de un nodo "explosion" y rellena
`Emitter::burstRays/burstShock/burstIrregularity` (no se guardan); `FluidSim` lo usa en `burstDrops`, `startBurst` +
`advanceRays` (rayos como disparos) y en `emitStream`; la onda es `shockwave` (splat con `radial`). Colisión: cada nodo
"collision" es un grupo (hasta 4); `FluidLive::collision` (`FluidCollision`) dice qué emisor va en qué canal de
`FluidSim::bodies` (tinta de cada emisor que choca, advectada como la tinta) y si el Fluido entero choca.
`CompPlayer::step` suma los cuerpos de todos en `collisionTotal` (`addBodies`) antes de avanzar cada Fluido, y el pase
`kCollide` frena y aparta cada cuerpo del resto de su grupo (lo propio se lee a la resolución del total).
Los dos tienen salida "image" (`effectImageSocket`): en `evaluateComp` › `build` dejan pasar sus Fluidos con `ImageOp`
Fluid/Mix (Normal), también silenciados.
Propiedades del nodo (rama `feature/propiedades-nodo`, sale de `feature/explosion-colision`, sin cambio de formato):
Propiedades enseña `nodeEditor.activeNode()` (`ofApp::drawCompProperties`: Fluido, Emisor, Salida o
`drawNodeProperties` para el resto) y debajo lo general; el emisor elegido en el visor o la lista pasa a ser el nodo
activo (`EmitterEditor::pickCount`, `ofApp::syncEmitterPick`). Keyframes en las entradas de los nodos: ruta
"node.<id>.<clave>" (`nodePath`, `inputAnimPath`, `CompAnimHost::nodeInput`, `compNodeRegistry()`), I / Alt+I en el
nodo (`NodeHost::animState` / `keyframe`). El Oscilador y el Aleatorio integran su entrada animada en el tiempo
(`EvalContext::integrate`, `setupIntegrals`).
Recorrido pluma y Editor de gráficas (rama `feature/recorrido-pluma`, sale de `feature/propiedades-nodo`, formato 10):
categoría de nodos «Animación» (`animationNodeTypes`, `src/modules/path/PenPath.*`). El nodo "penPath" guarda su trazo
en `Node::data` (`readPenPath` / `writePenPath`) y `PenPathEditor` lo edita en el visor mientras es el nodo activo
(`ofApp::activePenNode`; `update` va antes que `emitters.viewer`, que no recibe el ratón, y `draw` después). Se añade
con la entrada del host (`CompNodeHost::addEntries`) para que salga con keyframes de Progreso 0 % / 100 %.
Keyframes con asas Bézier (`Keyframe::customIn/Out`, `influenceIn/Out`, `slopeIn/Out`; `outHandle` / `inHandle`
dan las automáticas si no están puestas); el Editor de gráficas es un modo de `TimelineEditor` (`graph`,
`toggleGraph`, `dragHandle`, `shiftValues`; Mayús+F3).
Vueltas en los ángulos (rama `feature/vueltas-direccion`, sale de `feature/recorrido-pluma`, sin cambio de formato):
los `SocketDef::angle` ya no se envuelven a 0..360 (`limit` › `limitAngle`, hasta ±1000 vueltas). Helpers en
`src/core/Ui.*`: `angleText` («1x +90°», como After Effects), `nearestAngle` (la flecha del visor y el dial suman
vueltas), `angleTurnsInput` (casillas de vueltas y grados; la usan `angleDial` y `drawNodeProperties`). El nodo y la
línea de tiempo enseñan el texto (`AnimHost::isAngle`).
**Siguiente:** por decidir con Gonzalo (vídeo 6K, editor de gráficas, transformar capas, ambilight o audio).
