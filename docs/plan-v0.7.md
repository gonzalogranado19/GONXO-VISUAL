# Plan v0.7 – Composiciones, varios fluidos y colores propios

Objetivo: montar una pieza como en After Effects. Cada **composición** es un montaje de nodos (sus fluidos, sus
emisores y sus keyframes); la **composición general** las junta como **capas** en su línea de tiempo. Dentro de una
composición puede haber **varios Fluidos**, cada uno con su textura, y el color lo pone siempre el emisor.

## 1. El color es del emisor

- Todos los estilos usan el color de cada emisor. El estilo solo cambia la **textura**: metalizado, brillo, relieve,
  sombra, tinta luminosa… Elegir un estilo ya no cambia el fondo ni ningún color.
- «Oro líquido» pasa a llamarse **Metal líquido** (con un emisor dorado se ve igual que antes). Desaparece
  «Color principal».
- **Fondo** pasa al nodo Salida (es el fondo de la composición).
- Proyectos antiguos: en los estilos de un solo color (Oro, Mercurio, Miel, Lava) los emisores toman el antiguo
  color principal; en Iridiscente y Perla conservan la saturación que se veía. Se ven como antes.

## 2. Varios Fluidos

- Panel Nodos: Mayús+A → Generador → **Fluido**. Cada Fluido tiene su simulación y sus ajustes: estilo, viscosidad,
  gravedad, remolinos, superficie, resplandor y calidad. También en Propiedades (lista «Fluido» y botón «+»).
- Cada emisor suelta líquido en el Fluido al que está conectado. En Propiedades, la lista **Fluido** del emisor
  cambia el cable. Los emisores nuevos van al Fluido que se está editando.
- Nodo nuevo **Mezclar imágenes** (Composición): Fondo + Encima, con **Fusión** (Normal, Añadir, Pantalla,
  Multiplicar, Aclarar) y **Opacidad**, como el nodo Mix de Blender. Al añadir un Fluido se coloca solo un Mezclar
  entre lo que ya llegaba a la Salida y el Fluido nuevo, así se ve enseguida.
- Fuera del líquido, cada Fluido es transparente: se ve lo de debajo. Los fluidos no se empujan entre sí.

## 3. Composiciones (como After Effects)

- Panel nuevo **Proyecto** (encima de Propiedades), como el de After Effects: la **Composición general** y la lista
  de composiciones. Botones Nueva e Importar; clic derecho: Abrir, Añadir a la composición general, Cambiar nombre,
  Duplicar, Guardar como archivo (`.gonxocomp`, para usarla en otro proyecto) y Borrar.
- Clic en una composición: el Visor, Nodos, Línea de tiempo y Propiedades pasan a esa composición. Cada una tiene su
  duración y área de trabajo (Ctrl+K). Los fps son los del proyecto.
- **Composición general:** arrastra una composición desde Proyecto hasta la Línea de tiempo (o el Visor) y se
  convierte en una **capa** que empieza donde la sueltas.
  - Arrastrar la barra mueve la capa; arrastrar sus extremos la recorta. Ojo, Solo, orden (la de arriba tapa a las
    de abajo; Ctrl+] / Ctrl+[ o los botones Subir y Bajar), **Opacidad** (con keyframes, rombo o I) y **Fusión**.
  - Doble clic en una capa abre su composición en el mismo instante.
  - Como en After Effects, el fondo de una composición no sale cuando es capa: fuera del líquido se ve lo de debajo.
- **Exportar** guarda lo que enseña el visor: la composición abierta (la general o una de nodos).
- Cada capa calcula su propia simulación desde su principio: la misma capa sale siempre igual, en el visor y al
  exportar.

## 4. Proyecto

- Formato 7: `compositions` (cada una con `fluids`, `emitters`, `background`, nodos, línea de tiempo y keyframes) y
  `general` (capas, línea de tiempo, keyframes de opacidad y fondo).
- Los proyectos antiguos se abren como «Composición 1» con todo lo que tenían, y la composición general con una capa
  de ella de principio a fin. Los keyframes y cables del fluido siguen en su sitio.

## Fuera de esta versión

Composiciones dentro de composiciones de nodos, máscaras entre capas, efectos de capa, cambiar la velocidad de una
capa y fluidos que se empujan entre sí.

## Criterios de aceptación

1. Con dos emisores de colores distintos, los siete estilos enseñan esos dos colores.
2. Dos Fluidos en una composición, uno Mercurio y otro Tinta luminosa, cada uno con sus emisores y unidos con
   Mezclar imágenes: se ven los dos, cada uno con su textura.
3. Dos composiciones arrastradas como capas a la general, una con Opacidad animada: se ven juntas, el fundido sale
   en el visor y en la secuencia PNG, y cada fotograma sale igual al volver a él.
4. Un proyecto de las versiones 0.1–0.6 se abre y se ve igual que antes.
