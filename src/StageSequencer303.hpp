#pragma once
#include <algorithm>
#include <cmath>

// Rack-free stage/loop/quantize logic for SGS 303 (design §§8,12).

struct Stage303 {
	float voltAPos = 0.f;   // normalised 0..1 (x Voltage Range max = volts)
	float voltBPos = 0.f;
	float timePos = 0.6f;   // normalised in selected Time Range span (100 ms in All)
	bool pulse1 = false;
	bool pulse2 = false;
	int voltSource = 0;     // 0 Knob, 1..4 External A-D
	int timeSource = 0;
};

inline float spanSeconds(float pos, float loSec, float hiSec) {
	float p = pos < 0.f ? 0.f : (pos > 1.f ? 1.f : pos);
	return loSec * std::pow(hiSec / loSec, p);
}

// Snap to the 1-2-5 decade grid within [lo, hi] (design §8 step 4).
inline float snapTime1215(float sec, float loSec, float hiSec) {
	float best = sec;
	float bestDist = 1e30f;
	for (float decade = loSec; decade <= hiSec * 1.0001f; decade *= 10.f) {
		const float mults[3] = {1.f, 2.f, 5.f};
		for (float m : mults) {
			float cand = decade * m;
			if (cand < loSec || cand > hiSec)
				continue;
			float d = std::fabs(std::log(cand / std::max(sec, loSec)));
			if (d < bestDist) {
				bestDist = d;
				best = cand;
			}
		}
		if (decade > hiSec)
			break;
	}
	return best;
}

// Next-stage function implementing the single-loop rules of design §12.
// repeatsRemaining is mutated only on an actual loop jump / loop entry.
inline int nextStage303(int current, bool loopEnabled, int loopStart, int loopEnd, int repeatCount, int& repeatsRemaining) {
	current = ((current % 16) + 16) % 16;
	loopStart = ((loopStart % 16) + 16) % 16;
	loopEnd = ((loopEnd % 16) + 16) % 16;
	if (loopEnabled && loopStart <= loopEnd && current == loopEnd && repeatsRemaining > 0) {
		repeatsRemaining--;
		return loopStart;
	}
	int nxt = (current + 1) % 16;
	if (loopEnabled && loopStart <= loopEnd && nxt == loopStart && current != loopEnd)
		repeatsRemaining = repeatCount;
	return nxt;
}
