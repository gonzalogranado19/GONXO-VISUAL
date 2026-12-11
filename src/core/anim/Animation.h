#pragma once

#include "ofMain.h"
#include "core/nodes/NodeGraph.h"

#include <functional>
#include <string>
#include <vector>

namespace gv {

// Ajustes de la línea de tiempo (como los Ajustes de composición de After Effects).
// Los fotogramas van del 0 al duration - 1. El área de trabajo es lo que se reproduce y se exporta.
struct Timeline {
	int fps = 25;
	int duration = 750;   // 30 s a 25 fps
	int workStart = 0;
	int workEnd = 749;    // incluido
	bool loop = true;     // al llegar al final del área de trabajo vuelve al principio

	int lastFrame() const { return std::max(duration - 1, 0); }
	double seconds(double frame) const { return frame / double(std::max(fps, 1)); }
	// Deja duración y área de trabajo dentro de sus límites.
	void clampAll();
};

// fps que se ofrecen en los ajustes.
const std::vector<int>& timelineFpsPresets();

// Un keyframe. La forma de llegar a él (entrada) y de salir (salida), como en After Effects:
// lineal por defecto, suavizado (Easy Ease, F9) o mantener (Hold: el valor no cambia hasta el siguiente).
// En el Editor de gráficas cada lado tiene un asa, como las curvas de Blender y After Effects: su largo (Influencia,
// parte del tramo hasta el keyframe vecino) y su inclinación (cuánto cambia el valor por fotograma). Mientras no se
// toca a mano (custom = false), el asa sale de lineal o suavizado.
struct Keyframe {
	int frame = 0;
	NodeValue value { 0.0f };
	bool easeIn = false;
	bool easeOut = false;
	bool hold = false;
	bool customIn = false, customOut = false;
	float influenceIn = 1.0f / 3.0f, influenceOut = 1.0f / 3.0f; // de 0,01 a 1
	NodeValue slopeIn { 0.0f }, slopeOut { 0.0f };               // unidades por fotograma
};

// Asa de un lado de un tramo (a → b), tal como se usa: la puesta a mano o la que sale de lineal / suavizado.
struct KeyHandle {
	float influence = 1.0f / 3.0f;
	NodeValue slope { 0.0f };
};
KeyHandle outHandle(const Keyframe& a, const Keyframe& b);
KeyHandle inHandle(const Keyframe& a, const Keyframe& b);

// Los keyframes de un parámetro. path: qué parámetro anima ("fluid.glow", "emitter.3.x"...).
struct Track {
	std::string path;
	std::vector<Keyframe> keys; // ordenados por fotograma, uno como mucho en cada fotograma

	// Valor en un fotograma (puede tener decimales: los subpasos de la simulación).
	NodeValue evaluate(double frame) const;
	Keyframe* find(int frame);
	const Keyframe* find(int frame) const;
	void sort();
};

struct Animation {
	std::vector<Track> tracks;

	Track* track(const std::string& path);
	const Track* track(const std::string& path) const;
	bool animated(const std::string& path) const { return track(path) != nullptr; }
	bool hasKey(const std::string& path, int frame) const;
	// Añade un keyframe o cambia el valor del que ya hay en ese fotograma (conserva su interpolación).
	void setKey(const std::string& path, int frame, const NodeValue& v);
	// Quita el keyframe; si la pista se queda vacía, el parámetro deja de estar animado.
	bool removeKey(const std::string& path, int frame);
	bool removeTrack(const std::string& path);
	// Quita las pistas cuyo parámetro ya no existe (un emisor borrado). true si quitó alguna.
	bool removeTracks(const std::function<bool(const std::string&)>& unwanted);
	// Fotogramas con algún keyframe, ordenados y sin repetir.
	std::vector<int> keyFrames() const;
	// Al cambiar los fps: los keyframes conservan sus segundos.
	void rescale(double factor);
};

ofJson timelineToJson(const Timeline& t);
Timeline timelineFromJson(const ofJson& j);
ofJson animationToJson(const Animation& a);
Animation animationFromJson(const ofJson& j);

// Lo que la animación necesita del proyecto: leer y escribir un parámetro por su ruta, y cómo se llama.
class AnimHost {
public:
	virtual ~AnimHost() = default;
	virtual bool read(const std::string& path, NodeValue& out) const = 0;
	virtual bool write(const std::string& path, const NodeValue& v) = 0;
	bool exists(const std::string& path) const {
		NodeValue v;
		return read(path, v);
	}
	virtual std::string group(const std::string& path) const = 0;   // "Fluido", "Emisor 1"
	virtual std::string label(const std::string& path) const = 0;   // "Resplandor / Intensidad"
	virtual int order(const std::string& path) const = 0;           // para ordenar las filas
	virtual bool isColor(const std::string& path) const = 0;
	virtual std::string format(const std::string& path) const = 0;  // "%.2f"
	// Ángulo con vueltas (se enseña como «1x +90°», igual que la Rotación de After Effects).
	virtual bool isAngle(const std::string& path) const { return false; }
};

// Pone en el proyecto los valores de la animación en ese fotograma.
void applyAnimation(const Animation& a, AnimHost& host, double frame);

}
