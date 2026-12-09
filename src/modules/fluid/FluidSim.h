#pragma once

#include "ofMain.h"
#include <cstdint>
#include <functional>
#include <map>
#include <random>
#include <string>
#include <vector>

namespace gv {

// Unidades compartidas entre la simulación y los gizmos del visor.
// Las distancias "iso" se miden en altos de imagen (1 = alto del visor), igual en X que en Y.
constexpr float kDropScale = 0.0004f;   // tamaño de gota -> radio de la mancha (en alto²)
constexpr float kWanderRange = 0.5f;    // recorrido 1 = media altura de imagen a cada lado
constexpr float kPushReference = 600.0f; // empuje que se dibuja como una flecha larga

// Un emisor suelta gotas de líquido. Se coloca en el visor como un objeto en Blender.
// Posiciones de 0 a 1 dentro del visor: x hacia la derecha, y hacia arriba (como en Blender).
struct Emitter {
	enum Type { Point = 0, Line = 1 };   // Forma
	// Tipo (formato 6; Cometa, formato 8). Los números se guardan en el proyecto: no cambiarlos.
	enum Mode { Drops = 0, Shots = 1, Stream = 2, Single = 3, Comet = 4 };
	// SpeedColor (formato 8): solo en la Cometa; en los demás tipos es como Fijo.
	enum ColorMode { FixedColor = 0, RandomColor = 1, WheelColor = 2, SpeedColor = 3 };

	std::string name = "Emisor 1";
	int type = Point;
	int mode = Drops;                // Gotas, Disparos, Chorro continuo, Disparo único o Cometa
	glm::vec2 a { 0.5f, 0.9f };      // posición (Punto) o inicio (Línea)
	glm::vec2 b { 0.7f, 0.9f };      // final, solo para Línea
	float angle = 270.0f;            // dirección de salida en grados (0 = derecha, 90 = arriba, 270 = abajo)
	float spread = 30.0f;            // apertura del chorro en grados (360 = cualquier dirección)
	float push = 120.0f;             // empuje inicial
	float rate = 1.2f;               // Gotas: gotas por segundo. Chorro continuo: caudal
	float dropSize = 3.5f;           // tamaño de gota (grosor del chorro en los demás tipos)
	float sizeVariation = 0.4f;      // 0..1
	float shotLength = 0.35f;        // segundos que dura cada disparo (Disparos y Disparo único)
	int shotCount = 0;               // disparos en total (0 = sin fin)
	float shotStart = 0.0f;          // segundo en el que empieza: primer disparo, disparo único o chorro (0 = enseguida)
	float interval = 1.0f;           // Disparos: segundos entre un disparo y el siguiente
	float irregularity = 0.0f;       // Disparos: 0 = separación exacta; 1 = entre la mitad y vez y media, al azar
	float streamLength = 0.0f;       // Chorro continuo: segundos que dura (0 = sin fin)
	float scatter = 0.0f;            // zona: 0 = sale del emisor, 1 = de cualquier sitio de la imagen
	float wanderAmount = 0.0f;       // recorrido: 0 = quieto, 1 = mucho
	float wanderSpeed = 0.45f;       // velocidad del recorrido
	ofFloatColor color = ofFloatColor(1.0f, 0.75f, 0.2f); // color del líquido (en todos los estilos)
	int colorMode = FixedColor;      // Fijo, Al azar (tono nuevo cada vez), Rueda (el tono avanza) o Según velocidad
	float hueStep = 137.5f;          // grados que avanza el tono en modo Rueda
	// Cometa (formato 8): una bola que se mueve (keyframes, nodos o Recorrido) y deja una estela según lo rápido
	// que va. Las velocidades van en altos de imagen por segundo. Tamaño de la bola: dropSize.
	float ballAmount = 1.0f;         // intensidad de la bola (0 = no se ve: solo la estela)
	float drag = 0.2f;               // arrastre: cuánto se lleva la bola el líquido que toca (0 = lo atraviesa;
	                                 // mucho arrastre hace que el líquido se lleve la estela detrás de la bola)
	float trailAmount = 0.8f;        // tinta que deja la estela
	float trailWidth = 0.6f;         // ancho de la estela (1 = como la bola)
	float trailMinSpeed = 0.05f;     // más despacio no deja estela
	float trailMaxSpeed = 0.8f;      // a esta velocidad, la estela con toda su fuerza (y el color rápido)
	ofFloatColor color2 = ofFloatColor(1.0f, 1.0f, 1.0f); // Según velocidad: el color a la velocidad máxima
	bool enabled = true;
	bool solo = false;
	uint32_t seed = 1;               // aleatorio propio: único en el proyecto
	// Explosión: no se guarda en el emisor. La pone el nodo Explosión conectado a la Apertura (evaluateComp). Cada
	// gota, disparo o chorro sale en burstRays rayos a la vez, repartidos por la Apertura (360° = en todas las
	// direcciones). No vale para la Cometa.
	int burstRays = 0;               // 0 = sin explosión
	float burstShock = 0.0f;         // onda expansiva: empujón hacia fuera al empezar, que aparta el líquido de alrededor
	float burstIrregularity = 0.0f;  // 0 = rayos iguales y repartidos por igual; 1 = cada uno con su dirección y su fuerza
};

constexpr int kMaxBurstRays = 48;

// Emisores equivalentes a las fuentes automáticas de la versión 0.1 (para convertir proyectos antiguos).
// direction: 0 abajo, 1 arriba, 2 lado, 3 diagonal. aspect = ancho / alto de la salida.
std::vector<Emitter> legacyEmitters(int direction, int sources, float rate, float dropSize, float push, float wander, float aspect);
float legacyGravityAngle(int direction);
// Emisores de un proyecto nuevo (los mismos que mostraba la 0.1 al arrancar).
std::vector<Emitter> defaultEmitters();
// Emisor nuevo con valores por defecto, apuntando hacia "angle". Para Línea, pos es el centro.
Emitter makeEmitter(int type, glm::vec2 pos, float angle, float aspect, uint32_t seed);
// Emisor de disparos ya preparado: chorros de un color nuevo, en cualquier dirección, desde una zona amplia.
Emitter makeShotEmitter(glm::vec2 pos, float aspect, uint32_t seed);
// Emisor nuevo de un tipo (Emitter::Mode) y una forma (Emitter::Type), con valores pensados para ese tipo.
// angle: dirección para Gotas y Chorro continuo (la de la gravedad).
Emitter makeEmitterOfMode(int mode, int type, glm::vec2 pos, float angle, float aspect, uint32_t seed);
// Cambia el tipo de un emisor. La Cometa siempre es un punto: una línea pasa a su centro.
void setEmitterMode(Emitter& e, int mode);
// Cometa: dónde está la bola en el segundo t de la simulación (su posición más el Recorrido, que la lleva y la trae
// en la Dirección) y su radio en altos de imagen. aspect = ancho / alto de la salida.
glm::vec2 cometPosition(const Emitter& e, float t, float aspect);
float cometRadius(const Emitter& e);
// Tipos en el orden de la interfaz (Gotas, Chorro continuo, Disparos, Disparo único, Cometa) y sus nombres.
const std::vector<int>& emitterModeOrder();
const char* emitterModeLabel(int mode);
// Nombre de los emisores nuevos de ese tipo («Chorro» -> «Chorro 1», «Chorro 2»...).
const char* emitterModeBaseName(int mode);
// Entradas de los menús Añadir (Mayús+A en el visor y en Nodos, y «+ Añadir» en Propiedades).
struct EmitterAddKind {
	int mode, shape;
	const char* label;
	const char* help;
};
const std::vector<EmitterAddKind>& emitterAddKinds();

// Un Fluido: su simulación y la textura del líquido (v0.7: puede haber varios en una composición).
// Los nombres coinciden con los que se ven en el panel de propiedades. El color lo pone cada emisor.
struct FluidParams {
	uint32_t id = 1;              // número del Fluido en su composición (su nodo y sus rutas "fluid.<id>.")
	std::string name = "Fluido 1";
	int palette = 0;     // estilo: índice en fluidPalettes()

	// Movimiento
	float speed = 1.0f;
	float viscosity = 0.6f;
	float curl = 1.5f;
	float fade = 0.12f;

	// Gravedad: hacia dónde cae el líquido. Sale de la imagen por el borde hacia el que cae,
	// salvo con paredes cerradas: entonces choca y resbala por los bordes.
	float gravityAngle = 270.0f; // grados (270 = abajo)
	float gravity = 80.0f;       // fuerza
	bool closedWalls = false;
	// Unir bordes (formato 9): el borde izquierdo y el derecho son el mismo, como al envolver una esfera. Lo que
	// sale por un lado entra por el otro; las gotas y las estelas cruzan sin corte.
	bool wrapX = false;

	// Superficie (estilos de líquido)
	float shine = 1.2f;
	float relief = 12.0f;
	float edge = 0.22f;
	float metal = 0.8f;
	float shadow = 0.45f;

	// Superficie del estilo «Tinta luminosa»
	float inkGain = 1.0f;     // intensidad: cuánto brilla la tinta
	float inkRelief = 0.5f;   // relieve suave

	// Resplandor, como el Glow de After Effects (todos los estilos)
	float glow = 0.0f;           // intensidad (0 = sin resplandor)
	float glowRadius = 0.6f;     // radio 0..1
	float glowThreshold = 0.35f; // umbral 0..1: solo brilla lo que pasa de aquí

	int quality = 1;        // 0 normal, 1 alta, 2 máxima, 3 ultra
};

// Estilo: la textura del líquido. No pone colores: el color es siempre el de los emisores.
struct FluidPalette {
	std::string name;
	float metal;     // metalizado que pone el estilo al elegirlo
	float dark;      // color en las zonas sin luz (0 = negro, 1 = el color tal cual)
	float highlight; // reflejos: 0 = del color del líquido, 1 = blancos
	float emissive;  // 1 = tinta luminosa: el color brilla tal cual
	float glow;      // resplandor que pone el estilo al elegirlo
	// Solo para abrir proyectos de antes de la v0.7: saturación con la que se veían los colores de los emisores
	// (0 = no se veían: el líquido era del «Color principal»).
	float legacySat;
};

const std::vector<FluidPalette>& fluidPalettes();
// Elegir un estilo: pone su metalizado y su resplandor. Ningún color.
void applyStyle(FluidParams& f, int palette);
bool emissiveStyle(const FluidParams& f);

// El mismo color con la saturación multiplicada por k (para abrir proyectos antiguos).
ofFloatColor scaleSaturation(const ofFloatColor& c, float k);

// Ejemplo «Tinta y disparos»: tinta luminosa, un emisor de disparos y paredes cerradas,
// parecido al vídeo de referencia de Gonzalo. aspect = ancho / alto de la salida.
void inkShotsExample(float aspect, FluidParams& fluid, std::vector<Emitter>& emitters);

// Colisión (nodo Colisión): el líquido de unos emisores, o el de Fluidos enteros, se aparta del líquido de los demás
// conectados al mismo nodo en vez de atravesarlo. Cada nodo Colisión es un grupo (hasta 4). Un «cuerpo» es el líquido
// de un emisor (hasta 4 por Fluido: cada uno en un canal de la textura de cuerpos) o el Fluido entero (su tinta).
constexpr int kMaxCollisionGroups = 4;
struct FluidCollision {
	std::map<uint32_t, int> channel;            // semilla del emisor -> canal (0..3)
	int channelGroup[4] = { -1, -1, -1, -1 };   // grupo de cada canal (-1 = libre)
	int wholeGroup = -1;                        // grupo del Fluido entero (-1 = no choca entero)
	float strength[kMaxCollisionGroups] = { 0.0f, 0.0f, 0.0f, 0.0f }; // Fuerza de cada grupo
	bool hasBodies() const;                     // algún emisor con canal
	bool active() const;                        // algo de este Fluido choca
};

// Simulación de fluidos 2D en la GPU (Navier-Stokes, "stable fluids").
// La física se calcula a baja resolución; render() dibuja a cualquier tamaño.
class FluidSim {
public:
	~FluidSim();

	// outW/outH solo fijan la proporción; quality fija la resolución de simulación.
	bool setup(int outW, int outH, int quality);
	void reset(uint32_t seed);
	// emitters: los que sueltan líquido en este Fluido (los ocultos y los que no van en «Solo», ya quitados).
	// collision y total (Colisión): los cuerpos de este Fluido y la suma de los de todos los Fluidos por grupo (un
	// canal por grupo, de addBodies), del principio del paso. nullptr = sin colisión.
	void update(float dt, const FluidParams& p, const std::vector<Emitter>& emitters,
		const FluidCollision* collision = nullptr, const ofTexture* total = nullptr);
	// Colisión: suma los cuerpos de este Fluido en total (un canal por grupo), con mezcla aditiva. Antes de update.
	void addBodies(ofFbo& total, const FluidCollision& collision);
	// Texturas de la simulación (RGBA de 16 bits, sin repetir) y borrarlas.
	static void allocate(ofFbo& f, int w, int h);
	static void clear(ofFbo& f);
	// view: parte de la imagen que se dibuja en target (x, y, ancho, alto; 0..1 con y hacia arriba).
	// Por defecto, la imagen entera. El visor ampliado dibuja solo lo que se ve.
	// Sale con transparencia (color premultiplicado): fuera del líquido no hay nada; la sombra es negro a medias.
	// emitters: los de este Fluido ahora mismo; la bola de cada Cometa se dibuja encima de la tinta, donde está el
	// emisor en este instante (aunque esté en pausa y se arrastre en el visor).
	void render(ofFbo& target, const FluidParams& p, const glm::vec4& view = glm::vec4(0.0f, 0.0f, 1.0f, 1.0f),
		const std::vector<Emitter>* emitters = nullptr);

	bool isReady() const { return ready; }
	glm::ivec2 simSize() const { return { simW, simH }; }
	glm::ivec2 dyeSize() const { return { dyeW, dyeH }; }
	const std::string& lastError() const { return error; }

private:
	struct Pair {
		ofFbo a, b;
		bool flipped = false;
		ofFbo& read() { return flipped ? b : a; }
		ofFbo& write() { return flipped ? a : b; }
		void swap() { flipped = !flipped; }
	};
	// Estado de cada emisor durante la simulación, con su propio generador aleatorio:
	// mover o cambiar un emisor no altera las gotas de los demás.
	struct EmitterState {
		std::mt19937 rng;
		float timer = 0, phase = 0;
		float hue = -1.0f;            // tono actual en modo Rueda (-1 = aún no empezó)
		// Disparo en curso: la fuente avanza y deja un chorro de tinta.
		float shotLeft = 0, shotPush = 0, shotRadius = 0;
		int shotsFired = 0;           // disparos lanzados desde que empezó la simulación
		glm::vec2 shotPos { 0.0f }, shotDir { 0.0f };
		ofFloatColor shotColor;
		bool streaming = false;       // Chorro continuo: está soltando líquido
		float streamStart = 0.0f;     // segundo en el que empezó el chorro
		float streamHue = 0.0f;       // tono del chorro en el modo de color Al azar (y de la Cometa)
		// Cometa: dónde estaba la bola en el paso anterior (cometStep) y su velocidad, de 0 (mínima) a 1 (máxima).
		glm::vec2 cometPos { 0.0f };
		uint64_t cometStep = ~uint64_t(0); // aún en ningún paso
		float cometSpeed = 0.0f;
		// Explosión: los rayos del disparo en curso (cada uno avanza como un disparo).
		struct Ray {
			glm::vec2 pos { 0.0f }, dir { 0.0f };
			float push = 0, radius = 0, left = 0;
			ofFloatColor color;
		};
		std::vector<Ray> rays;
		float rnd() { return std::uniform_real_distribution<float>(0.0f, 1.0f)(rng); }
	};
	// Una mancha de muchas que se pintan en una sola pasada (los rayos de una explosión).
	struct Blob {
		glm::vec2 pos { 0.0f };
		glm::vec4 value { 0.0f };
		float radius = 0.0f;
	};

	bool buildShaders();
	// Unir bordes: las texturas se repiten en horizontal (lo que sale por la derecha entra por la izquierda).
	void setWrap(bool on);
	glm::vec2 wrapPos(glm::vec2 p) const;   // con los bordes unidos, x vuelve a 0..1
	void pass(ofShader& sh, ofFbo& target, const std::function<void(ofShader&)>& uniforms);
	// replaceVel: la velocidad se fija (chorro constante) en vez de sumarse.
	void splat(float x, float y, float vx, float vy, const ofFloatColor& col, float amount, float radius, bool replaceVel = false);
	// Igual, pero a lo largo del segmento a-b (con a = b es un splat normal).
	void splatSegment(glm::vec2 a, glm::vec2 b, glm::vec2 vel, const ofFloatColor& col, float amount, float radius, bool replaceVel);
	// Una mancha en un campo (velocidad o tinta) a lo largo de a-b: suma value (replace 0) o lleva el campo hacia
	// value (replace 1). strength multiplica la mancha (1 = la de siempre).
	void splatField(Pair& field, glm::vec2 a, glm::vec2 b, const glm::vec4& value, float radius, float replace, float strength);
	// Tinta (y, si el emisor choca, su cuerpo): como splatField en dye.
	void splatDye(glm::vec2 a, glm::vec2 b, const glm::vec4& value, float radius, float strength = 1.0f);
	// Muchas manchas de una vez. replace: como en splat, pero donde se juntan varias el campo va hacia su media (en el
	// centro de una explosión los rayos se compensan).
	void splatMany(Pair& field, const std::vector<Blob>& blobs, bool replace);
	void dyeMany(const std::vector<Blob>& blobs);
	// Onda expansiva: empuja el líquido hacia fuera desde pos (magnitude en celdas por segundo).
	void shockwave(glm::vec2 pos, float magnitude, float radius);
	void emit(float dt, const std::vector<Emitter>& emitters, const FluidCollision* collision);
	void emitShots(const Emitter& e, EmitterState& st, float dt);
	void emitStream(const Emitter& e, EmitterState& st, float dt);
	void emitComet(const Emitter& e, EmitterState& st, float dt);
	ofFloatColor cometColor(const Emitter& e, const EmitterState* st) const;
	// Las bolas de las Cometas encima de la tinta, en dye.write(). false si no hay ninguna.
	bool drawBalls(const std::vector<Emitter>& emitters);
	glm::vec2 spawnPos(const Emitter& e, EmitterState& st);
	ofFloatColor pickColor(const Emitter& e, EmitterState& st);
	void spawnDrop(const Emitter& e, EmitterState& st);
	void startShot(const Emitter& e, EmitterState& st);
	void advanceShot(EmitterState& st, float dt);
	// Explosión: dirección del rayo k de n (con su irregularidad), su color y el empujón al empezar.
	float rayAngle(const Emitter& e, int k, int n, float jitter) const;
	ofFloatColor rayColor(const Emitter& e, EmitterState& st, int k, int n, float baseHue);
	void burstDrops(const Emitter& e, EmitterState& st);
	void startBurst(const Emitter& e, EmitterState& st);
	void advanceRays(EmitterState& st, float dt);
	void burstShock(const Emitter& e, glm::vec2 pos);
	void show(ofFbo& target, const FluidParams& p, float glowAmount, const glm::vec4& view = glm::vec4(0.0f, 0.0f, 1.0f, 1.0f));
	float buildGlow(const FluidParams& p); // devuelve el factor que normaliza el resplandor

	ofShader shSplat, shAdvect, shDiv, shCurl, shVort, shForce, shPressure, shGrad, shScale, shEdge, shShow;
	ofShader shGlowPre, shGlowDown, shGlowUp, shBall;
	ofShader shSplatMany, shCollide, shBodies;
	Pair vel, dye, pres;
	// Colisión: el líquido de cada emisor que choca (un canal por emisor), a resolución de simulación.
	Pair bodies;
	bool bodiesUsed = false;
	int bodyChannel = -1;         // canal del emisor que suelta líquido ahora (-1 = no choca)
	ofFbo* shownDye = nullptr;    // la tinta que se dibuja: dye.read() o, con bolas de Cometa, dye.write()
	ofFbo divergence, curlTex;
	ofFbo look;                   // la imagen a resolución de tinta, de donde sale el resplandor
	std::vector<ofFbo> glowLevels; // mitad, cuarto, octavo... de la tinta
	GLuint vao = 0, vbo = 0;
	int simW = 0, simH = 0, dyeW = 0, dyeH = 0;
	bool ready = false;
	bool shadersBuilt = false;
	bool wrapped = false;         // las texturas están en modo Unir bordes
	std::string error;

	uint32_t baseSeed = 1;
	std::map<uint32_t, EmitterState> states; // por Emitter::seed
	float simTime = 0;
	uint64_t stepCount = 0;                  // pasos desde el principio (la Cometa sabe si estuvo en el anterior)
};

}
