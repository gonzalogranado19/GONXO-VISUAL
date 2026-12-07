#pragma once

#include "ofMain.h"
#include "core/Sphere.h"

namespace gv {

// Cámara de la vista Esfera del visor. Desde fuera, como una pantalla esférica (se gira alrededor con el botón
// central); desde dentro, como un vídeo 360° o una cúpula (se mira alrededor).
struct SphereCamera {
	float yaw = 0.0f;        // grados: 0 = mirando al frente de la esfera (el centro de la imagen equirectangular)
	float pitch = 12.0f;     // grados: desde arriba (+) o desde abajo (-)
	float distance = 3.6f;   // desde fuera: distancia al centro (la esfera tiene radio 1)
	float fov = 75.0f;       // desde dentro: campo de visión vertical
	bool inside = false;
};

// La cámara para un visor de una proporción dada: de un punto de la pantalla a la esfera y al revés.
// Los puntos de la pantalla van de 0 a 1, con y hacia abajo.
struct SphereView {
	glm::vec3 pos { 0.0f }, right { 1.0f, 0.0f, 0.0f }, up { 0.0f, 1.0f, 0.0f }, forward { 0.0f, 0.0f, 1.0f };
	float tanHalf = 0.4f, aspect = 1.0f;
	bool inside = false;

	static SphereView make(const SphereCamera& cam, float aspect);
	// Dirección de la esfera que se ve en ese punto de la pantalla. false si ahí no está la esfera.
	bool pick(const glm::vec2& screen, glm::vec3& dir) const;
	// Dónde se ve una dirección de la esfera. false si queda detrás (o a la espalda de la cámara).
	bool project(const glm::vec3& dir, glm::vec2& screen) const;
	// Diámetro de la esfera en altos de pantalla (desde fuera) o grados por alto de pantalla (desde dentro).
	float sphereScreenSize() const;
};

// Pases de la tarjeta gráfica de la Salida equirectangular. Guardan y restauran framebuffer, viewport y mezcla.
class SphereRender {
public:
	~SphereRender();
	// La composición plana (flat, de proporción aspect) puesta en la esfera, como imagen equirectangular: la parte
	// view (x, y, ancho, alto; 0..1 con y hacia arriba) en target. background: color donde no llega la composición
	// (nullptr = transparente, para las capas de la composición general).
	void toEquirect(ofTexture& flat, const SphereSettings& s, float aspect, ofFbo& target, const glm::vec4& view,
		const ofFloatColor* background);
	// La esfera en 3D con una imagen equirectangular, vista con la cámara v, en target; back alrededor de la esfera.
	void drawSphere(ofTexture& equirect, ofFbo& target, const SphereView& v, const ofFloatColor& back);

private:
	bool setupGl();
	void drawQuad(ofShader& sh, ofFbo& target);

	ofShader shEquirect, shSphere;
	unsigned int vao = 0, vbo = 0;
	bool glReady = false, glFailed = false;
};

}
