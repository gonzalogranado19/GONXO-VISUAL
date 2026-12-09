#include "Animation.h"

#include <algorithm>
#include <cmath>

namespace gv {

void Timeline::clampAll() {
	fps = std::clamp(fps, 1, 240);
	duration = std::clamp(duration, 1, 1000000);
	workStart = std::clamp(workStart, 0, lastFrame());
	workEnd = std::clamp(workEnd, workStart, lastFrame());
}

const std::vector<int>& timelineFpsPresets() {
	static const std::vector<int> list { 12, 15, 24, 25, 30, 48, 50, 60 };
	return list;
}

// ---------------------------------------------------------------------------------------------- Track

KeyHandle outHandle(const Keyframe& a, const Keyframe& b) {
	KeyHandle h;
	if (a.customOut) {
		h.influence = std::clamp(a.influenceOut, 0.01f, 1.0f);
		h.slope = a.slopeOut;
	} else if (!a.easeOut && b.frame != a.frame) {
		h.slope = (b.value - a.value) / float(b.frame - a.frame); // lineal: en línea recta hacia el siguiente
	}
	return h;
}

KeyHandle inHandle(const Keyframe& a, const Keyframe& b) {
	KeyHandle h;
	if (b.customIn) {
		h.influence = std::clamp(b.influenceIn, 0.01f, 1.0f);
		h.slope = b.slopeIn;
	} else if (!b.easeIn && b.frame != a.frame) {
		h.slope = (b.value - a.value) / float(b.frame - a.frame);
	}
	return h;
}

NodeValue Track::evaluate(double frame) const {
	if (keys.empty()) return NodeValue(0.0f);
	if (frame <= keys.front().frame) return keys.front().value;
	if (frame >= keys.back().frame) return keys.back().value;
	// Primer keyframe que está después del fotograma.
	auto next = std::upper_bound(keys.begin(), keys.end(), frame,
		[](double f, const Keyframe& k) { return f < double(k.frame); });
	const Keyframe& b = *next;
	const Keyframe& a = *(next - 1);
	if (a.hold) return a.value;
	const double span = double(b.frame - a.frame);
	const double u = span > 0.0 ? (frame - a.frame) / span : 1.0;
	// Curva Bézier entre los dos keyframes: en el tiempo va de 0 a 1 con las asas en la Influencia de cada lado; en
	// el valor, cada asa sale con su inclinación. Con las asas de lineal o suavizado (Influencia 1/3) es la curva de
	// siempre.
	const KeyHandle ho = outHandle(a, b), hi = inHandle(a, b);
	const double x1 = ho.influence, x2 = 1.0 - hi.influence;
	double t = u;
	if (std::abs(x1 - 1.0 / 3.0) > 1e-6 || std::abs(x2 - 2.0 / 3.0) > 1e-6) {
		// El t de la curva que cae en este momento (x(t) = u): Newton y, si no converge, partir por la mitad.
		const auto bx = [&](double s) {
			const double r = 1.0 - s;
			return 3.0 * r * r * s * x1 + 3.0 * r * s * s * x2 + s * s * s;
		};
		bool ok = false;
		for (int i = 0; i < 8; ++i) {
			const double r = 1.0 - t;
			const double dx = 3.0 * r * r * x1 + 6.0 * r * t * (x2 - x1) + 3.0 * t * t * (1.0 - x2);
			const double err = bx(t) - u;
			if (std::abs(err) < 1e-7) {
				ok = true;
				break;
			}
			if (std::abs(dx) < 1e-9) break;
			t = std::clamp(t - err / dx, 0.0, 1.0);
		}
		if (!ok) {
			double lo = 0.0, hi2 = 1.0;
			for (int i = 0; i < 40; ++i) {
				t = 0.5 * (lo + hi2);
				if (bx(t) < u) lo = t;
				else hi2 = t;
			}
		}
	}
	const double r = 1.0 - t;
	const double w0 = r * r * r, w1 = 3.0 * r * r * t, w2 = 3.0 * r * t * t, w3 = t * t * t;
	const NodeValue y1 = a.value + ho.slope * float(ho.influence * span);
	const NodeValue y2 = b.value - hi.slope * float(hi.influence * span);
	return a.value * float(w0) + y1 * float(w1) + y2 * float(w2) + b.value * float(w3);
}

Keyframe* Track::find(int frame) {
	for (auto& k : keys) {
		if (k.frame == frame) return &k;
	}
	return nullptr;
}

const Keyframe* Track::find(int frame) const {
	for (const auto& k : keys) {
		if (k.frame == frame) return &k;
	}
	return nullptr;
}

void Track::sort() {
	std::stable_sort(keys.begin(), keys.end(), [](const Keyframe& a, const Keyframe& b) { return a.frame < b.frame; });
	// Uno por fotograma: si dos coinciden se queda el último.
	std::vector<Keyframe> unique;
	for (const auto& k : keys) {
		if (!unique.empty() && unique.back().frame == k.frame) unique.back() = k;
		else unique.push_back(k);
	}
	keys.swap(unique);
}

// ---------------------------------------------------------------------------------------------- Animation

Track* Animation::track(const std::string& path) {
	for (auto& t : tracks) {
		if (t.path == path) return &t;
	}
	return nullptr;
}

const Track* Animation::track(const std::string& path) const {
	for (const auto& t : tracks) {
		if (t.path == path) return &t;
	}
	return nullptr;
}

bool Animation::hasKey(const std::string& path, int frame) const {
	const Track* t = track(path);
	return t && t->find(frame);
}

void Animation::setKey(const std::string& path, int frame, const NodeValue& v) {
	Track* t = track(path);
	if (!t) {
		tracks.push_back({ path, {} });
		t = &tracks.back();
	}
	if (Keyframe* k = t->find(frame)) {
		k->value = v;
		return;
	}
	Keyframe k;
	k.frame = frame;
	k.value = v;
	t->keys.push_back(k);
	t->sort();
}

bool Animation::removeKey(const std::string& path, int frame) {
	Track* t = track(path);
	if (!t) return false;
	const auto it = std::find_if(t->keys.begin(), t->keys.end(), [&](const Keyframe& k) { return k.frame == frame; });
	if (it == t->keys.end()) return false;
	t->keys.erase(it);
	if (t->keys.empty()) removeTrack(path);
	return true;
}

bool Animation::removeTrack(const std::string& path) {
	const auto it = std::find_if(tracks.begin(), tracks.end(), [&](const Track& t) { return t.path == path; });
	if (it == tracks.end()) return false;
	tracks.erase(it);
	return true;
}

bool Animation::removeTracks(const std::function<bool(const std::string&)>& unwanted) {
	const size_t before = tracks.size();
	tracks.erase(std::remove_if(tracks.begin(), tracks.end(), [&](const Track& t) { return unwanted(t.path); }),
		tracks.end());
	return tracks.size() != before;
}

std::vector<int> Animation::keyFrames() const {
	std::vector<int> out;
	for (const auto& t : tracks) {
		for (const auto& k : t.keys) out.push_back(k.frame);
	}
	std::sort(out.begin(), out.end());
	out.erase(std::unique(out.begin(), out.end()), out.end());
	return out;
}

void Animation::rescale(double factor) {
	for (auto& t : tracks) {
		for (auto& k : t.keys) {
			k.frame = std::max(int(std::lround(k.frame * factor)), 0);
			// Las inclinaciones van por fotograma: con más fotogramas por segundo, menos por fotograma.
			if (factor > 0.0) {
				k.slopeIn /= float(factor);
				k.slopeOut /= float(factor);
			}
		}
		t.sort();
	}
}

// ---------------------------------------------------------------------------------------------- JSON

ofJson timelineToJson(const Timeline& t) {
	return { { "fps", t.fps }, { "duration", t.duration }, { "workStart", t.workStart }, { "workEnd", t.workEnd },
		{ "loop", t.loop } };
}

Timeline timelineFromJson(const ofJson& j) {
	Timeline t;
	if (!j.is_object()) return t;
	t.fps = j.value("fps", t.fps);
	t.duration = j.value("duration", t.duration);
	t.workStart = j.value("workStart", t.workStart);
	t.workEnd = j.value("workEnd", t.workEnd);
	t.loop = j.value("loop", t.loop);
	t.clampAll();
	return t;
}

ofJson animationToJson(const Animation& a) {
	ofJson tracks = ofJson::array();
	for (const auto& t : a.tracks) {
		ofJson keys = ofJson::array();
		for (const auto& k : t.keys) {
			ofJson jk = { { "f", k.frame }, { "v", ofJson::array({ k.value.x, k.value.y, k.value.z }) } };
			if (k.easeIn) jk["easeIn"] = true;
			if (k.easeOut) jk["easeOut"] = true;
			if (k.hold) jk["hold"] = true;
			// Asas puestas a mano: [influencia, inclinación r, g, b].
			if (k.customIn) jk["in"] = ofJson::array({ k.influenceIn, k.slopeIn.x, k.slopeIn.y, k.slopeIn.z });
			if (k.customOut) jk["out"] = ofJson::array({ k.influenceOut, k.slopeOut.x, k.slopeOut.y, k.slopeOut.z });
			keys.push_back(jk);
		}
		tracks.push_back({ { "path", t.path }, { "keys", keys } });
	}
	return { { "tracks", tracks } };
}

Animation animationFromJson(const ofJson& j) {
	Animation a;
	if (!j.is_object() || !j.contains("tracks") || !j["tracks"].is_array()) return a;
	for (const auto& jt : j["tracks"]) {
		Track t;
		t.path = jt.value("path", std::string());
		if (t.path.empty() || !jt.contains("keys") || !jt["keys"].is_array()) continue;
		for (const auto& jk : jt["keys"]) {
			Keyframe k;
			k.frame = std::max(jk.value("f", 0), 0);
			const ofJson v = jk.value("v", ofJson());
			if (v.is_array() && v.size() >= 3) k.value = { v[0].get<float>(), v[1].get<float>(), v[2].get<float>() };
			k.easeIn = jk.value("easeIn", false);
			k.easeOut = jk.value("easeOut", false);
			k.hold = jk.value("hold", false);
			const auto handle = [&](const char* key, bool& custom, float& influence, NodeValue& slope) {
				const ofJson h = jk.value(key, ofJson());
				if (!h.is_array() || h.size() < 4) return;
				for (const auto& x : h) {
					if (!x.is_number()) return;
				}
				custom = true;
				influence = std::clamp(h[0].get<float>(), 0.01f, 1.0f);
				slope = { h[1].get<float>(), h[2].get<float>(), h[3].get<float>() };
			};
			handle("in", k.customIn, k.influenceIn, k.slopeIn);
			handle("out", k.customOut, k.influenceOut, k.slopeOut);
			t.keys.push_back(k);
		}
		if (t.keys.empty() || a.track(t.path)) continue;
		t.sort();
		a.tracks.push_back(t);
	}
	return a;
}

// ---------------------------------------------------------------------------------------------- aplicar

void applyAnimation(const Animation& a, AnimHost& host, double frame) {
	for (const auto& t : a.tracks) host.write(t.path, t.evaluate(frame));
}

}
