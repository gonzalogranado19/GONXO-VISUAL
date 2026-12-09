#pragma once

// Versión de GonxoVisual. Cambiarla aquí y en CHANGELOG.md en cada publicación.
namespace gv {
constexpr const char* kAppName = "GonxoVisual";
constexpr const char* kVersion = "0.9.0";
// Formato del archivo de proyecto (.gonxo). Subirlo cuando cambie la estructura
// y añadir la conversión del formato anterior en Project.cpp.
// 1 = v0.1 (fuentes automáticas), 2 = v0.2 (emisores en el visor),
// 3 = v0.3 (tinta luminosa, resplandor, disparos, paredes cerradas; los valores nuevos tienen defecto),
// 4 = v0.4 (editor de nodos: "graph"; sin él se crean los nodos básicos, todo conectado; y en los emisores
//     "shotCount" y "shotStart", con defecto: sin fin y desde el principio),
// 5 = v0.5 (línea de tiempo: "timeline", "animation" con los keyframes y "export"; sin ellos: 25 fps, 30 s,
//     sin animación y exportar en data/renders),
// 6 = v0.6 (tipos de emisor: "mode" 2 = Chorro continuo y 3 = Disparo único; "interval", "irregularity" y
//     "streamLength". Los Disparos antiguos pasan de disparos por segundo a Separación = 1 / disparos por segundo
//     con Irregularidad 1, y sus keyframes y cables de "rate" a "interval").
// 7 = v0.7 (composiciones: "compositions", cada una con varios Fluidos, sus emisores, nodos, línea de tiempo y
//     keyframes, y "general" con las capas. Un proyecto antiguo pasa a «Composición 1» y una general con una capa
//     de ella; el Color principal pasa a los emisores y el Fondo al nodo Salida, para que se vea igual).
//     Las composiciones sueltas (.gonxocomp) llevan "kind": "composition" y "composition".
// 8 = Cometa (emisor "mode" 4 con "ballAmount", "drag", "trailAmount", "trailWidth", "trailMinSpeed",
//     "trailMaxSpeed" y "color2"; "colorMode" 3 = Según velocidad). Sin esos campos, los valores por defecto: los
//     proyectos anteriores se abren igual, sin convertir nada.
// 9 = Salida equirectangular (nodo "outputEquirect" en lugar de "output"; "sphere" en cada composición con la
//     forma y los ajustes de la esfera; "equirect" y "sphereResolution" en la general; "wrapX" en los Fluidos).
//     Sin ellos, los valores por defecto: los proyectos anteriores se abren igual, sin convertir nada.
// 10 = Recorrido pluma y Editor de gráficas ("data" en los nodos con los puntos del trazo; "in" / "out" en los
//     keyframes con las asas puestas a mano). Sin ellos, como antes: los proyectos anteriores se abren igual.
constexpr int kProjectFormat = 10;
}
