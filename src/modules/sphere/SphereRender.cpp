#include "SphereRender.h"

#include <algorithm>
#include <cmath>

namespace gv {

namespace {

const char* kVertex = R"(#version 330
in vec4 position;
out vec2 vUv;
void main(){
	vUv = position.xy * 0.5 + 0.5;
	gl_Position = vec4(position.xy, 0.0, 1.0);
})";

// De la imagen equirectangular a la composición plana: lo mismo que sphereToFlat (core/Sphere.cpp).
const char* kEquirect = R"(#version 330
in vec2 vUv;
out vec4 fragColor;
uniform sampler2D uFlat;
uniform vec4 view;
uniform int shape;
uniform mat3 frame;
uniform float turn, lat0, height, tw, th, halfAp, rmax, aspect;
uniform vec2 roll;
uniform vec3 bg;
uniform float useBg;
const float PI = 3.14159265358979;
vec3 dirOf(vec2 uv){
	float lon = (uv.x - 0.5) * 2.0 * PI, lat = (uv.y - 0.5) * PI;
	return vec3(sin(lon) * cos(lat), sin(lat), cos(lon) * cos(lat));
}
bool toFlat(vec3 d, out vec2 f){
	f = vec2(0.0);
	if (shape == 0) {
		float dl = atan(d.x, d.z) - turn;
		dl -= 2.0 * PI * floor((dl + PI) / (2.0 * PI));
		float lat = asin(clamp(d.y, -1.0, 1.0));
		f = vec2(0.5 + dl / (2.0 * PI), 0.5 + (lat - lat0) / height);
		return f.y >= 0.0 && f.y <= 1.0;
	}
	vec3 l = vec3(dot(d, frame[0]), dot(d, frame[1]), dot(d, frame[2]));
	if (shape == 1) {
		if (l.z <= 1e-4) return false;
		vec2 p = l.xy / l.z;
		vec2 q = vec2(roll.x * p.x + roll.y * p.y, -roll.y * p.x + roll.x * p.y);
		f = vec2(0.5 + q.x / (2.0 * tw), 0.5 + q.y / (2.0 * th));
		return f.x >= 0.0 && f.x <= 1.0 && f.y >= 0.0 && f.y <= 1.0;
	}
	float t = acos(clamp(l.z, -1.0, 1.0));
	if (t > halfAp) return false;
	float r = t / halfAp * rmax;
	float ph = atan(l.y, l.x);
	f = vec2(0.5 + r * cos(ph) / aspect, 0.5 + r * sin(ph));
	return true;
}
void main(){
	vec2 uv = view.xy + vUv * view.zw;
	vec2 f;
	vec4 c = toFlat(dirOf(uv), f) ? texture(uFlat, f) : vec4(0.0);
	fragColor = useBg > 0.5 ? vec4(c.rgb + bg * (1.0 - c.a), 1.0) : c;
})";

// La esfera vista con una cámara: cada píxel es un rayo; desde fuera se busca dónde toca la esfera de radio 1.
// Desde dentro la imagen se ve como en un reproductor de vídeo 360° (sin espejo): la x se da la vuelta.
const char* kSphere = R"(#version 330
in vec2 vUv;
out vec4 fragColor;
uniform sampler2D uEq;
uniform vec3 camPos, camRight, camUp, camFwd;
uniform float tanHalf, aspect;
uniform int inside;
uniform vec3 back;
const float PI = 3.14159265358979;
void main(){
	vec2 ndc = vUv * 2.0 - 1.0;
	vec3 rd = normalize(camFwd + camRight * ndc.x * tanHalf * aspect + camUp * ndc.y * tanHalf);
	vec3 d;
	float shade = 1.0;
	if (inside == 1) {
		d = vec3(-rd.x, rd.y, rd.z);
	} else {
		float b = dot(camPos, rd), c = dot(camPos, camPos) - 1.0, h = b * b - c;
		if (h < 0.0) { fragColor = vec4(back, 1.0); return; }
		d = camPos + rd * (-b - sqrt(h));
		// Un poco más oscuro hacia el borde: se lee mejor como bola (las pantallas LED no tienen luz propia aquí).
		shade = mix(0.82, 1.0, sqrt(max(dot(d, -rd), 0.0)));
	}
	vec2 uv = vec2(0.5 + atan(d.x, d.z) / (2.0 * PI), 0.5 + asin(clamp(d.y, -1.0, 1.0)) / PI);
	fragColor = vec4(texture(uEq, uv).rgb * shade, 1.0);
})";

struct GlState {
	GLint fbo = 0, viewport[4] = { 0, 0, 0, 0 };
	GLboolean blend = GL_FALSE;
	GlState() {
		glGetIntegerv(GL_FRAMEBUFFER_BINDING, &fbo);
		glGetIntegerv(GL_VIEWPORT, viewport);
		blend = glIsEnabled(GL_BLEND);
		glDisable(GL_BLEND);
	}
	~GlState() {
		glBindFramebuffer(GL_FRAMEBUFFER, fbo);
		glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
		if (blend) glEnable(GL_BLEND);
		else glDisable(GL_BLEND);
	}
};

glm::vec3 flipX(const glm::vec3& v) {
	return { -v.x, v.y, v.z };
}

}

//--------------------------------------------------------------
SphereView SphereView::make(const SphereCamera& cam, float aspect) {
	SphereView v;
	v.aspect = std::max(aspect, 1e-3f);
	v.inside = cam.inside;
	const float yaw = glm::radians(cam.yaw), pitch = glm::radians(std::clamp(cam.pitch, -89.0f, 89.0f));
	const glm::vec3 dir(std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch));
	if (cam.inside) {
		v.pos = glm::vec3(0.0f);
		v.forward = dir;
		v.tanHalf = std::tan(glm::radians(std::clamp(cam.fov, 10.0f, 150.0f)) * 0.5f);
	} else {
		v.pos = dir * std::max(cam.distance, 1.05f);
		v.forward = -dir;
		v.tanHalf = std::tan(glm::radians(40.0f) * 0.5f);
	}
	v.right = glm::normalize(glm::cross(v.forward, glm::vec3(0.0f, 1.0f, 0.0f)));
	v.up = glm::cross(v.right, v.forward);
	return v;
}

bool SphereView::pick(const glm::vec2& s, glm::vec3& dir) const {
	const glm::vec2 ndc(s.x * 2.0f - 1.0f, 1.0f - s.y * 2.0f);
	const glm::vec3 rd = glm::normalize(forward + right * (ndc.x * tanHalf * aspect) + up * (ndc.y * tanHalf));
	if (inside) {
		dir = flipX(rd);
		return true;
	}
	const float b = glm::dot(pos, rd), c = glm::dot(pos, pos) - 1.0f, h = b * b - c;
	if (h < 0.0f) return false;
	dir = pos + rd * (-b - std::sqrt(h));
	return true;
}

bool SphereView::project(const glm::vec3& d, glm::vec2& s) const {
	glm::vec3 v;
	if (inside) {
		v = flipX(glm::normalize(d));
	} else {
		const glm::vec3 p = glm::normalize(d);
		if (glm::dot(p, pos) <= 1.0f) return false; // en la cara de atrás
		v = p - pos;
	}
	const float z = glm::dot(v, forward);
	if (z <= 1e-5f) return false;
	const float x = glm::dot(v, right) / z / (tanHalf * aspect), y = glm::dot(v, up) / z / tanHalf;
	s = { (x + 1.0f) * 0.5f, (1.0f - y) * 0.5f };
	return true;
}

float SphereView::sphereScreenSize() const {
	if (inside) return 2.0f * std::atan(tanHalf) * 57.29578f;
	const float a = std::asin(std::min(1.0f / std::max(glm::length(pos), 1.0001f), 1.0f));
	return std::tan(a) / tanHalf;
}

//--------------------------------------------------------------
SphereRender::~SphereRender() {
	if (vao) glDeleteVertexArrays(1, &vao);
	if (vbo) glDeleteBuffers(1, &vbo);
}

bool SphereRender::setupGl() {
	if (glReady) return true;
	if (glFailed) return false;
	for (auto* item : { &shEquirect, &shSphere }) {
		const char* body = item == &shEquirect ? kEquirect : kSphere;
		bool ok = item->setupShaderFromSource(GL_VERTEX_SHADER, kVertex) && item->setupShaderFromSource(GL_FRAGMENT_SHADER, body);
		if (ok) {
			item->bindDefaults();
			ok = item->linkProgram();
		}
		if (!ok) {
			ofLogError("SphereRender") << "No se pudo compilar el shader de la esfera";
			glFailed = true;
			return false;
		}
	}
	const float quad[] = { -1, -1, 1, -1, -1, 1, 1, 1 };
	glGenVertexArrays(1, &vao);
	glGenBuffers(1, &vbo);
	glBindVertexArray(vao);
	glBindBuffer(GL_ARRAY_BUFFER, vbo);
	glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
	glEnableVertexAttribArray(0);
	glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
	glBindVertexArray(0);
	glBindBuffer(GL_ARRAY_BUFFER, 0);
	glReady = true;
	return true;
}

void SphereRender::drawQuad(ofShader& sh, ofFbo& target) {
	glBindFramebuffer(GL_FRAMEBUFFER, target.getId());
	glViewport(0, 0, GLsizei(target.getWidth()), GLsizei(target.getHeight()));
	glBindVertexArray(vao);
	glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
	glBindVertexArray(0);
	sh.end();
}

void SphereRender::toEquirect(ofTexture& flat, const SphereSettings& s, float aspect, ofFbo& target, const glm::vec4& view,
	const ofFloatColor* background) {
	if (!target.isAllocated() || !flat.isAllocated()) return;
	GlState state;
	if (!setupGl()) return;
	// Envolver: la x da la vuelta (sin costura si el Fluido tiene los bordes unidos).
	flat.setTextureWrap(s.shape == SphereSettings::Wrap ? GL_REPEAT : GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);
	const float tw = std::tan(glm::radians(s.width) * 0.5f);
	shEquirect.begin();
	shEquirect.setUniformTexture("uFlat", flat, 0);
	shEquirect.setUniform4f("view", view);
	shEquirect.setUniform1i("shape", s.shape);
	shEquirect.setUniformMatrix3f("frame", sphereFrame(s));
	shEquirect.setUniform1f("turn", glm::radians(s.turn));
	shEquirect.setUniform1f("lat0", glm::radians(s.latitude));
	shEquirect.setUniform1f("height", glm::radians(std::max(s.height, 1.0f)));
	shEquirect.setUniform1f("tw", tw);
	shEquirect.setUniform1f("th", tw / std::max(aspect, 1e-4f));
	shEquirect.setUniform1f("halfAp", glm::radians(std::max(s.aperture, 1.0f)) * 0.5f);
	shEquirect.setUniform1f("rmax", domeRadius(aspect));
	shEquirect.setUniform1f("aspect", std::max(aspect, 1e-4f));
	shEquirect.setUniform2f("roll", std::cos(glm::radians(s.roll)), std::sin(glm::radians(s.roll)));
	shEquirect.setUniform1f("useBg", background ? 1.0f : 0.0f);
	if (background) shEquirect.setUniform3f("bg", background->r, background->g, background->b);
	else shEquirect.setUniform3f("bg", 0.0f, 0.0f, 0.0f);
	drawQuad(shEquirect, target);
}

void SphereRender::drawSphere(ofTexture& equirect, ofFbo& target, const SphereView& v, const ofFloatColor& back) {
	if (!target.isAllocated() || !equirect.isAllocated()) return;
	GlState state;
	if (!setupGl()) return;
	equirect.setTextureWrap(GL_REPEAT, GL_CLAMP_TO_EDGE); // sin raya en la costura de atrás
	shSphere.begin();
	shSphere.setUniformTexture("uEq", equirect, 0);
	shSphere.setUniform3f("camPos", v.pos);
	shSphere.setUniform3f("camRight", v.right);
	shSphere.setUniform3f("camUp", v.up);
	shSphere.setUniform3f("camFwd", v.forward);
	shSphere.setUniform1f("tanHalf", v.tanHalf);
	shSphere.setUniform1f("aspect", v.aspect);
	shSphere.setUniform1i("inside", v.inside ? 1 : 0);
	shSphere.setUniform3f("back", back.r, back.g, back.b);
	drawQuad(shSphere, target);
}

}
