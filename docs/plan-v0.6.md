# Plan v0.6 – Tipos de emisor

Objetivo: que cada emisor diga claramente cómo suelta el líquido. Cuatro tipos, cada uno con su entrada en
Mayús+A y solo los ajustes que le importan: **Gotas** (como ahora), **Chorro continuo**, **Disparos** (con la
separación entre disparos en segundos) y **Disparo único**.

## 1. Los cuatro tipos

| Tipo | Qué hace | Ajustes propios |
| --- | --- | --- |
| **Gotas** | Suelta gotas sueltas sin parar (igual que hasta ahora) | Gotas por segundo, Tamaño de gota, Variación |
| **Chorro continuo** | Sale líquido sin parar, como una manguera | Empieza a los (s), Duración (s; 0 = sin fin), Caudal, Empuje, Grosor |
| **Disparos** | Un chorro rápido cada cierto tiempo, como un cometa | Primer disparo (s), **Separación** (s), Irregularidad, Número de disparos (0 = sin fin), Duración de cada disparo, Empuje, Grosor, Variación de grosor |
| **Disparo único** | Un solo golpe de líquido | Momento (s), **Fuerza**, Duración (cuánto tiempo sale), Grosor (cuánto líquido sale a la vez) |

Comunes a todos: Forma (Punto o Línea), Posición, Dirección, Apertura, Recorrido y Color. Zona (de dónde sale cada
gota o disparo) en todos menos en el chorro continuo, que sale siempre del emisor.

- **Chorro continuo:** en cada instante empuja líquido desde el emisor en su dirección. Con Apertura, el chorro se
  mece suavemente dentro de ese ángulo (no da saltos). En Línea sale a lo largo de toda la línea, como una cortina;
  con Recorrido se concentra en un punto que va y viene. Caudal = cuánto líquido sale por segundo.
- **Disparos:** Separación = segundos entre un disparo y el siguiente. Irregularidad 0 = exactamente cada
  Separación; 1 = entre la mitad y vez y media, al azar (como hasta ahora).
- **Disparo único:** sale justo en el Momento indicado. Fuerza = velocidad; Duración y Grosor dan la cantidad.
- Color en el chorro continuo: Fijo; Al azar = un tono nuevo cada vez que empieza; Rueda = el tono gira
  «Paso de color» grados por segundo.

## 2. Interfaz

- **Propiedades:** lista **Tipo** (los cuatro) y lista **Forma** (Punto o Línea; antes se llamaba «Tipo»). Las
  etiquetas cambian con el tipo: Empuje/Fuerza, Gotas por segundo/Caudal, Empieza a los/Primer disparo/Momento.
- **Panel Nodos:** Mayús+A → Generador: Gotas, Gotas en línea, Chorro continuo, Disparos y Disparo único. Cada nodo
  enseña arriba su **Tipo** (se puede cambiar ahí) y solo sus entradas, en las secciones Lugar, Chorro, Tiempo y
  Color. Cambiar el tipo, como cambiar una luz de Punto a Foco en Blender, conserva posición, color, keyframes y
  cables.
- **Visor:** Mayús+A con las mismas entradas. En Propiedades, el botón «+ Añadir» las ofrece también.
- Los emisores nuevos se llaman según su tipo: «Gotas 1», «Chorro 1», «Disparos 1», «Disparo 1».
- Todo lo nuevo se puede animar con keyframes (rombo o I) y mover con nodos.

## 3. Tiempo

- Los segundos (Empieza a los, Momento, Duración…) son los de la línea de tiempo: el fotograma 0 es el segundo 0.
  El mismo fotograma sale siempre igual, también al exportar.

## 4. Proyecto

- Formato 6: tipos 2 (Chorro continuo) y 3 (Disparo único) y los valores `interval` (Separación),
  `irregularity` (Irregularidad) y `streamLength` (Duración del chorro).
- Los proyectos antiguos se abren igual: un emisor de Disparos pasa a Separación = 1 / disparos por segundo con
  Irregularidad 1 (la misma variación al azar de antes), y salen exactamente igual que antes. Los que tenían
  Número de disparos = 1 siguen siendo Disparos (como Disparo único saldrían en otro momento).
  Los keyframes y cables de «Disparos por segundo» pasan a «Separación».

## Fuera de esta versión

Disparos que siguen el ritmo de un audio, ráfagas y un editor de curvas para el caudal.

## Criterios de aceptación

1. Un chorro continuo que empieza a los 2 s y dura 3 s suelta líquido del fotograma 50 al 125 (a 25 fps) sin
   cortes, y sale igual cada vez.
2. Disparos con Separación 0,5 s e Irregularidad 0: un disparo cada 0,5 s exactos.
3. Un disparo único en el Momento 1 s: un solo disparo, en el fotograma 25.
4. Cambiar el tipo de un emisor (en Propiedades o en su nodo) conserva posición, color, keyframes y cables.
5. Los proyectos de las versiones 0.1–0.5 se abren y se ven igual que antes.
