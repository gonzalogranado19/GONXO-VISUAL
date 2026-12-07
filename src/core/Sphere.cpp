#include "Sphere.h"

#include <algorithm>
#include <cmath>

namespace gv {

namespace {

const float kPi = 3.14159265358979f;

float wrapPi(float a) {
	return a - 2.0f * kPi * std::floor((a + kPi) / (2.0f * kPi));
}

bool inside01(const glm::vec2& p) {
	return p.x >= 0.0f && p.x <= 1.0f && p.y >= 0.0f && p.y <= 1.0f;
}

}

const std::vector<std::string>& sphereShapeNames() {
	static const std::vector<std::string> n = { "Envolver 360°", "Plano en la esfera", "Domo" };
	return n;
}

const char* sphereShapeHelp() {
	return "Cómo se pone la composición en la esfera:\n"
		"Envolver 360°: da la vuelta entera, como la etiqueta de una lata. Los bordes izquierdo y derecho se juntan "
		"detrás (activa «Unir bordes» en el Fluido para que no se note la costura). Cerca de los polos todo se aprieta.\n"
		"Plano en la esfera: una pantalla plana pegada en una parte de la esfera, como el efecto VR Plane to Sphere de "
		"After Effects. El centro no se deforma.\n"
		"Domo: el centro de la composición va arriba y los bordes bajan, como la cúpula de un planetario. Sin costuras. "
		"Mejor con una composición cuadrada.";
}

const std::vector<glm::ivec2>& sphereResolutions() {
	static const std::vector<glm::ivec2> r = { { 2048, 1024 }, { 4096, 2048 }, { 6144, 3072 }, { 8192, 4096 } };
	return r;
}

std::vector<std::string> sphereResolutionNames() {
	std::vector<std::string> out;
	for (const auto& r : sphereResolutions()) out.push_back(std::to_string(r.x) + " x " + std::to_string(r.y));
	return out;
}

glm::ivec2 sphereSize(int resolution) {
	const auto& r = sphereResolutions();
	return r[std::clamp(resolution, 0, int(r.size()) - 1)];
}

void clampSphere(SphereSettings& s) {
	s.shape = std::clamp(s.shape, 0, 2);
	s.latitude = std::clamp(s.latitude, -90.0f, 90.0f);
	s.height = std::clamp(s.height, 5.0f, 180.0f);
	s.width = std::clamp(s.width, 1.0f, 170.0f);
	s.tilt = std::clamp(s.tilt, -180.0f, 180.0f);
	s.aperture = std::clamp(s.aperture, 5.0f, 360.0f);
	s.resolution = std::clamp(s.resolution, 0, int(sphereResolutions().size()) - 1);
}

//--------------------------------------------------------------
glm::vec3 equirectToDir(const glm::vec2& uv) {
	const float lon = (uv.x - 0.5f) * 2.0f * kPi, lat = (uv.y - 0.5f) * kPi;
	return { std::sin(lon) * std::cos(lat), std::sin(lat), std::cos(lon) * std::cos(lat) };
}

glm::vec2 dirToEquirect(const glm::vec3& d) {
	const float lon = std::atan2(d.x, d.z);
	const float lat = std::asin(std::clamp(d.y / std::max(glm::length(d), 1e-9f), -1.0f, 1.0f));
	return { 0.5f + lon / (2.0f * kPi), 0.5f + lat / kPi };
}

glm::mat3 sphereFrame(const SphereSettings& s) {
	const float elev = s.shape == SphereSettings::Dome ? 90.0f - s.tilt : s.latitude;
	const float t = glm::radians(s.turn), e = glm::radians(elev);
	const glm::vec3 f(std::sin(t) * std::cos(e), std::sin(e), std::cos(t) * std::cos(e));
	const glm::vec3 r(std::cos(t), 0.0f, -std::sin(t)); // hacia donde crece la longitud
	const glm::vec3 u = glm::cross(f, r);
	return glm::mat3(r, u, f);
}

float domeRadius(float aspect) {
	return 0.5f * std::min(1.0f, aspect);
}

bool sphereToFlat(const SphereSettings& s, float aspect, const glm::vec3& dir, glm::vec2& flat) {
	const glm::vec3 d = glm::normalize(dir);
	if (s.shape == SphereSettings::Wrap) {
		const float lon = wrapPi(std::atan2(d.x, d.z) - glm::radians(s.turn));
		const float lat = std::asin(std::clamp(d.y, -1.0f, 1.0f));
		flat = { 0.5f + lon / (2.0f * kPi), 0.5f + (lat - glm::radians(s.latitude)) / glm::radians(s.height) };
		return flat.y >= 0.0f && flat.y <= 1.0f;
	}
	const glm::mat3 m = sphereFrame(s);
	const glm::vec3 l(glm::dot(d, m[0]), glm::dot(d, m[1]), glm::dot(d, m[2]));
	if (s.shape == SphereSettings::Plane) {
		if (l.z <= 1e-4f) return false;
		const glm::vec2 p(l.x / l.z, l.y / l.z);
		const float rc = std::cos(glm::radians(s.roll)), rs = std::sin(glm::radians(s.roll));
		const glm::vec2 q(rc * p.x + rs * p.y, -rs * p.x + rc * p.y);
		const float tw = std::tan(glm::radians(s.width) * 0.5f), th = tw / std::max(aspect, 1e-4f);
		flat = { 0.5f + q.x / (2.0f * tw), 0.5f + q.y / (2.0f * th) };
		return inside01(flat);
	}
	const float halfAp = glm::radians(s.aperture) * 0.5f;
	const float t = std::acos(std::clamp(l.z, -1.0f, 1.0f));
	const float r = t / halfAp * domeRadius(aspect);
	const float ph = std::atan2(l.y, l.x);
	flat = { 0.5f + r * std::cos(ph) / std::max(aspect, 1e-4f), 0.5f + r * std::sin(ph) };
	return t <= halfAp;
}

bool flatToSphere(const SphereSettings& s, float aspect, const glm::vec2& flat, glm::vec3& d) {
	if (s.shape == SphereSettings::Wrap) {
		const float lon = glm::radians(s.turn) + (flat.x - 0.5f) * 2.0f * kPi;
		const float raw = glm::radians(s.latitude) + (flat.y - 0.5f) * glm::radians(s.height);
		const float lat = std::clamp(raw, -kPi * 0.5f, kPi * 0.5f);
		d = { std::sin(lon) * std::cos(lat), std::sin(lat), std::cos(lon) * std::cos(lat) };
		return raw == lat && flat.y >= 0.0f && flat.y <= 1.0f;
	}
	const glm::mat3 m = sphereFrame(s);
	glm::vec3 l;
	bool ok = true;
	if (s.shape == SphereSettings::Plane) {
		const float tw = std::tan(glm::radians(s.width) * 0.5f), th = tw / std::max(aspect, 1e-4f);
		const glm::vec2 q((flat.x - 0.5f) * 2.0f * tw, (flat.y - 0.5f) * 2.0f * th);
		const float rc = std::cos(glm::radians(s.roll)), rs = std::sin(glm::radians(s.roll));
		l = glm::normalize(glm::vec3(rc * q.x - rs * q.y, rs * q.x + rc * q.y, 1.0f));
		ok = inside01(flat);
	} else {
		const float halfAp = glm::radians(s.aperture) * 0.5f;
		const glm::vec2 p((flat.x - 0.5f) * aspect, flat.y - 0.5f);
		const float r = glm::length(p);
		float t = r / domeRadius(aspect) * halfAp;
		ok = t <= halfAp + 1e-5f;
		t = std::min(t, kPi);
		const float ph = std::atan2(p.y, p.x);
		l = { std::sin(t) * std::cos(ph), std::sin(t) * std::sin(ph), std::cos(t) };
	}
	d = m[0] * l.x + m[1] * l.y + m[2] * l.z;
	return ok;
}

}
