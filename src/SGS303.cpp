#include "plugin.hpp"
#include "StageSequencer303.hpp"
#include <cmath>
#include <functional>

static inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
static inline float sanitizef(float v) { return std::isfinite(v) ? v : 0.f; }
static inline float clamp01(float v) { return v < 0.f ? 0.f : (v > 1.f ? 1.f : v); }

static std::string formatSec(float t) {
	t = clampf(sanitizef(t), 0.0001f, 10.f);
	if (t < 1.f)
		return string::f("%.3g ms", (double)(t * 1000.f));
	return string::f("%.3g s", (double)t);
}

struct SGS303 : Module {
	enum ParamId {
		STAGE_SEL, VOLT_A, VOLT_B, STAGE_TIME, PULSE1_SW, PULSE2_SW, VOLT_SRC, TIME_SRC,
		INTERP_V, INTERP_T, QUANT_V, QUANT_T, VOLT_RANGE, TIME_RANGE, FIXED_SCALE, TIME_ATTEN,
		PULSE_MODE, STOP_STAGE, LOOP_EN, LOOP_START, LOOP_END, LOOP_REPEAT,
		ADDR_MODE, TIME_MODE, CLOCK_COUNTING, CLOCK_DIVISION,
		START_BTN, STOP_BTN,
		PARAMS_LEN
	};
	enum InputId {
		EXT_A, EXT_B, EXT_C, EXT_D, TIME_CV_IN, START_PULSE_IN, STOP_PULSE_IN, CLOCK_IN, ADDR_CV_IN, ADDR_PULSE_IN,
		INPUTS_LEN
	};
	enum OutputId { VOLT_A_OUT, VOLT_B_OUT, TIME_CV_OUT, PULSE1_OUT, PULSE2_OUT, ALL_PULSES_OUT, OUTPUTS_LEN };
	enum LightId { LIGHTS_LEN };

	Stage303 stages[16];
	int lastSelected = -1;

	int currentStage = 0;
	float stageElapsed = 0.f;
	bool running = false;
	bool haltedAtStop = false;
	int loopRepeatsRemaining = 1;

	bool prevStartBtn = false, prevStopBtn = false;
	bool prevStartPulse = false, prevStopPulse = false;
	bool prevClock = false, prevAddrPulse = false;

	float clockAccum = 0.f;
	int64_t sampleCounter = 0;
	int64_t lastClockEdgeSample = -1;
	int64_t lastClockInterval = 0;
	bool bpmValid = false;
	float bpmSnapshot = 120.f;

	float effFixedScale = 1.f;

	int intParam(int id, int lo, int hi) {
		return clamp((int)std::round(sanitizef(params[id].getValue())), lo, hi);
	}
	float floatParam(int id, float lo, float hi) {
		return clampf(sanitizef(params[id].getValue()), lo, hi);
	}
	bool switchOn(int id) { return sanitizef(params[id].getValue()) > 0.5f; }

	float voltageRangeMax() {
		int r = intParam(VOLT_RANGE, 0, 3);
		const float mx[4] = {10.f, 5.f, 2.5f, 1.f};
		return mx[r];
	}
	void timeSpan(float& lo, float& hi) {
		int r = intParam(TIME_RANGE, 0, 3);
		const float los[4] = {0.0001f, 0.0001f, 0.001f, 0.1f};
		const float his[4] = {10.f, 0.1f, 1.f, 10.f};
		lo = los[r];
		hi = his[r];
	}
	float externalVolts(int srcIndex) { // srcIndex 0..3 = A..D
		return clampf(sanitizef(inputs[EXT_A + srcIndex].getVoltage()), -10.f, 10.f);
	}
	float effStageVolts(const Stage303& st, bool setB, bool quantize) {
		float rangeMax = voltageRangeMax();
		float pos;
		if (st.voltSource == 0)
			pos = setB ? st.voltBPos : st.voltAPos;
		else
			pos = clamp01(externalVolts(st.voltSource - 1) / 10.f);
		float volts = clamp01(pos) * rangeMax;
		if (quantize)
			volts = clampf(std::round(volts * 10.f) / 10.f, 0.f, rangeMax);
		return volts;
	}
	float effStageSeconds(const Stage303& st, bool quantize) {
		float lo, hi;
		timeSpan(lo, hi);
		float pos = (st.timeSource == 0) ? st.timePos : clamp01(externalVolts(st.timeSource - 1) / 10.f);
		float sec = spanSeconds(pos, lo, hi);
		if (quantize)
			sec = snapTime1215(sec, lo, hi);
		return sec;
	}

	struct VoltageQuantity : ParamQuantity {
		float effVolts() {
			auto* m = dynamic_cast<SGS303*>(module);
			if (!m)
				return clampf(sanitizef(getValue()), 0.f, 1.f) * 10.f;
			float rangeMax = m->voltageRangeMax();
			float volts = clamp01(sanitizef(getValue())) * rangeMax;
			if (m->switchOn(QUANT_V))
				volts = clampf(std::round(volts * 10.f) / 10.f, 0.f, rangeMax);
			return volts;
		}
		std::string getDisplayValueString() override {
			auto* m = dynamic_cast<SGS303*>(module);
			float volts = effVolts();
			float semi = volts * 10.f;
			int nearest = (int)std::floor(semi + 0.5f);
			int cents = (int)std::round((semi - nearest) * 100.f);
			static const char* names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
			int nn = ((nearest % 12) + 12) % 12;
			int oct = (int)std::floor((float)nearest / 12.f) - 1;
			if (cents == 0 || !m)
				return string::f("%.3g V, %s%d", (double)volts, names[nn], oct);
			return string::f("%.3g V, %s%d %+d cents", (double)volts, names[nn], oct, cents);
		}
		float getDisplayValue() override { return effVolts(); }
		void setDisplayValue(float volts) override {
			auto* m = dynamic_cast<SGS303*>(module);
			float mx = m ? m->voltageRangeMax() : 10.f;
			setValue(clampf(sanitizef(volts) / mx, 0.f, 1.f));
		}
	};

	struct StageTimeQuantity : ParamQuantity {
		float effSec() {
			auto* m = dynamic_cast<SGS303*>(module);
			float lo = 0.0001f, hi = 10.f;
			if (m)
				m->timeSpan(lo, hi);
			float sec = spanSeconds(clampf(sanitizef(getValue()), 0.f, 1.f), lo, hi);
			if (m && m->switchOn(QUANT_T))
				sec = snapTime1215(sec, lo, hi);
			return sec;
		}
		std::string getDisplayValueString() override { return formatSec(effSec()); }
		float getDisplayValue() override { return effSec(); }
		void setDisplayValue(float sec) override {
			auto* m = dynamic_cast<SGS303*>(module);
			float lo = 0.0001f, hi = 10.f;
			if (m)
				m->timeSpan(lo, hi);
			float s = clampf(sanitizef(sec), lo, hi);
			setValue(clampf(std::log(s / lo) / std::log(hi / lo), 0.f, 1.f));
		}
	};

	struct FixedScaleQuantity : ParamQuantity {
		float baseMult() {
			float v = clampf(sanitizef(getValue()), 0.f, 1.f);
			return std::pow(10.f, -2.f + 4.f * v);
		}
		float effMult() {
			auto* m = dynamic_cast<SGS303*>(module);
			if (m && m->inputs[TIME_CV_IN].isConnected())
				return m->effFixedScale;
			return baseMult();
		}
		std::string getDisplayValueString() override { return string::f("x%.3g", (double)effMult()); }
		float getDisplayValue() override { return effMult(); }
		void setDisplayValue(float mult) override {
			float mm = clampf(sanitizef(mult), 0.01f, 100.f);
			setValue(clampf((std::log10(mm) + 2.f) / 4.f, 0.f, 1.f));
		}
	};

	struct ClockDivisionQuantity : ParamQuantity {
		static const char* labels[7];
		int baseIdx() { return clamp((int)std::round(sanitizef(getValue())), 0, 6); }
		std::string getDisplayValueString() override {
			std::string s = labels[baseIdx()];
			auto* m = dynamic_cast<SGS303*>(module);
			if (m && m->inputs[CLOCK_IN].isConnected() && m->bpmValid)
				s += string::f(", %d BPM measured", (int)std::round(m->bpmSnapshot));
			return s;
		}
		float getDisplayValue() override { return (float)baseIdx(); }
		void setDisplayValue(float v) override { setValue(clampf(std::round(sanitizef(v)), 0.f, 6.f)); }
	};

	int selectedStage() { return intParam(STAGE_SEL, 0, 15); }

	void syncEditorFromStage(int s) {
		const Stage303& st = stages[s];
		params[VOLT_A].setValue(st.voltAPos);
		params[VOLT_B].setValue(st.voltBPos);
		params[STAGE_TIME].setValue(st.timePos);
		params[PULSE1_SW].setValue(st.pulse1 ? 1.f : 0.f);
		params[PULSE2_SW].setValue(st.pulse2 ? 1.f : 0.f);
		params[VOLT_SRC].setValue((float)st.voltSource);
		params[TIME_SRC].setValue((float)st.timeSource);
	}
	void applyEditorToStage(int s) {
		Stage303& st = stages[s];
		st.voltAPos = clamp01(sanitizef(params[VOLT_A].getValue()));
		st.voltBPos = clamp01(sanitizef(params[VOLT_B].getValue()));
		st.timePos = clamp01(sanitizef(params[STAGE_TIME].getValue()));
		st.pulse1 = sanitizef(params[PULSE1_SW].getValue()) > 0.5f;
		st.pulse2 = sanitizef(params[PULSE2_SW].getValue()) > 0.5f;
		st.voltSource = intParam(VOLT_SRC, 0, 4);
		st.timeSource = intParam(TIME_SRC, 0, 4);
	}

	void resetStagesToDefaults() {
		for (auto& st : stages) {
			st = Stage303();
			st.timePos = 0.6f;
		}
		stages[0].pulse1 = true;
	}

	SGS303() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		resetStagesToDefaults();

		configParam(STAGE_SEL, 0.f, 15.f, 0.f, "Selected stage");
		if (auto* pq = getParamQuantity(STAGE_SEL)) { pq->snapEnabled = true; pq->displayOffset = 1.f; }
		configParam<VoltageQuantity>(VOLT_A, 0.f, 1.f, 0.f, "Selected stage voltage A");
		configParam<VoltageQuantity>(VOLT_B, 0.f, 1.f, 0.f, "Selected stage voltage B");
		configParam<StageTimeQuantity>(STAGE_TIME, 0.f, 1.f, 0.6f, "Selected stage time");
		configSwitch(PULSE1_SW, 0.f, 1.f, 0.f, "Selected stage pulse 1", {"Off", "On"});
		configSwitch(PULSE2_SW, 0.f, 1.f, 0.f, "Selected stage pulse 2", {"Off", "On"});
		configSwitch(VOLT_SRC, 0.f, 4.f, 0.f, "Selected stage voltage source", {"Knob", "Input A", "Input B", "Input C", "Input D"});
		configSwitch(TIME_SRC, 0.f, 4.f, 0.f, "Selected stage time source", {"Knob", "Input A", "Input B", "Input C", "Input D"});
		paramQuantities[PULSE1_SW]->randomizeEnabled = false;
		paramQuantities[PULSE2_SW]->randomizeEnabled = false;
		paramQuantities[VOLT_SRC]->randomizeEnabled = false;
		paramQuantities[TIME_SRC]->randomizeEnabled = false;

		configSwitch(INTERP_V, 0.f, 1.f, 0.f, "Interpolate voltages", {"Off", "On"});
		configSwitch(INTERP_T, 0.f, 1.f, 0.f, "Interpolate times", {"Off", "On"});
		configSwitch(QUANT_V, 0.f, 1.f, 0.f, "Quantize voltages", {"Off", "On"});
		configSwitch(QUANT_T, 0.f, 1.f, 0.f, "Quantize times", {"Off", "On"});
		configSwitch(VOLT_RANGE, 0.f, 3.f, 0.f, "Voltage range", {"All 0 to 10 volts", "Half 0 to 5 volts", "Quarter 0 to 2.5 volts", "Low 0 to 1 volt"});
		configSwitch(TIME_RANGE, 0.f, 3.f, 0.f, "Time range", {"All", "Fast", "Medium", "Slow"});
		configParam<FixedScaleQuantity>(FIXED_SCALE, 0.f, 1.f, 0.5f, "Fixed time scale");
		configParam(TIME_ATTEN, -1.f, 1.f, 1.f, "Time CV attenuverter", "%", -100.f, 100.f);
		configSwitch(PULSE_MODE, 0.f, 4.f, 0.f, "Pulse mode", {"Start and Stop", "Advance", "Sustain", "Enable", "Stop at Stage"});
		configParam(STOP_STAGE, 0.f, 15.f, 15.f, "Stop stage");
		if (auto* pq = getParamQuantity(STOP_STAGE)) { pq->snapEnabled = true; pq->displayOffset = 1.f; }
		configSwitch(LOOP_EN, 0.f, 1.f, 0.f, "Loop enabled", {"Off", "On"});
		configParam(LOOP_START, 0.f, 15.f, 0.f, "Loop start stage");
		if (auto* pq = getParamQuantity(LOOP_START)) { pq->snapEnabled = true; pq->displayOffset = 1.f; }
		configParam(LOOP_END, 0.f, 15.f, 15.f, "Loop end stage");
		if (auto* pq = getParamQuantity(LOOP_END)) { pq->snapEnabled = true; pq->displayOffset = 1.f; }
		configParam(LOOP_REPEAT, 0.f, 15.f, 0.f, "Loop repeat count");
		if (auto* pq = getParamQuantity(LOOP_REPEAT)) { pq->snapEnabled = true; pq->displayOffset = 1.f; }
		configSwitch(ADDR_MODE, 0.f, 2.f, 0.f, "Addressing mode", {"Off", "Continuous", "Strobed"});
		configSwitch(TIME_MODE, 0.f, 1.f, 0.f, "Time mode", {"Free Time", "Clock Divisions"});
		configSwitch(CLOCK_COUNTING, 0.f, 1.f, 0.f, "Clock counting", {"Pulse counting", "BPM counting"});
		configParam<ClockDivisionQuantity>(CLOCK_DIVISION, 0.f, 6.f, 6.f, "Clock division");
		getParamQuantity(CLOCK_DIVISION)->snapEnabled = true;
		configButton(START_BTN, "Start button");
		configButton(STOP_BTN, "Stop button");
		const int structural[] = {INTERP_V, INTERP_T, QUANT_V, QUANT_T, VOLT_RANGE, TIME_RANGE, PULSE_MODE, LOOP_EN, ADDR_MODE, TIME_MODE, CLOCK_COUNTING, CLOCK_DIVISION, START_BTN, STOP_BTN};
		for (int id : structural)
			paramQuantities[id]->randomizeEnabled = false;

		configInput(EXT_A, "External A CV input");
		configInput(EXT_B, "External B CV input");
		configInput(EXT_C, "External C CV input");
		configInput(EXT_D, "External D CV input");
		configInput(TIME_CV_IN, "Time CV input");
		configInput(START_PULSE_IN, "Start pulse input");
		configInput(STOP_PULSE_IN, "Stop pulse input");
		configInput(CLOCK_IN, "Clock input");
		configInput(ADDR_CV_IN, "Addressing CV input");
		configInput(ADDR_PULSE_IN, "Addressing pulse input");

		configOutput(VOLT_A_OUT, "Voltage set A output");
		configOutput(VOLT_B_OUT, "Voltage set B output");
		configOutput(TIME_CV_OUT, "Stage time CV output");
		configOutput(PULSE1_OUT, "Pulse 1 output");
		configOutput(PULSE2_OUT, "Pulse 2 output");
		configOutput(ALL_PULSES_OUT, "All pulses output");
	}

	void onReset(const Module::ResetEvent& e) override {
		Module::onReset(e);
		resetStagesToDefaults();
		currentStage = 0;
		stageElapsed = 0.f;
		running = false;
		haltedAtStop = false;
		loopRepeatsRemaining = 1;
		clockAccum = 0.f;
		bpmValid = false;
		lastClockEdgeSample = -1;
		lastClockInterval = 0;
		prevStartBtn = prevStopBtn = false;
		prevStartPulse = prevStopPulse = false;
		prevClock = false;
		prevAddrPulse = false;
		lastSelected = -1;
		syncEditorFromStage(selectedStage());
	}

	// Pulse generators for the three pulse outputs.
	dsp::PulseGenerator pulseGen[3];

	void fireStagePulses(int stage) {
		const Stage303& st = stages[stage];
		if (st.pulse1)
			pulseGen[0].trigger(0.001f);
		if (st.pulse2)
			pulseGen[1].trigger(0.001f);
		if (st.pulse1 || st.pulse2)
			pulseGen[2].trigger(0.001f);
	}

	int loopStartIdx() { return intParam(LOOP_START, 0, 15); }
	int loopEndIdx() { return intParam(LOOP_END, 0, 15); }
	int loopRepeatCount() { return intParam(LOOP_REPEAT, 0, 15) + 1; }

	void enterStage(int idx) {
		int prev = currentStage;
		currentStage = clamp(idx, 0, 15);
		stageElapsed = 0.f;
		clockAccum = 0.f;
		if (switchOn(LOOP_EN) && currentStage == loopStartIdx() && prev != loopEndIdx() && prev != loopStartIdx())
			loopRepeatsRemaining = loopRepeatCount();
		fireStagePulses(currentStage);
	}

	int previewNextStage() {
		int remains = loopRepeatsRemaining;
		return nextStage303(currentStage, switchOn(LOOP_EN), loopStartIdx(), loopEndIdx(), loopRepeatCount(), remains);
	}

	void advanceToNext() {
		int nxt = nextStage303(currentStage, switchOn(LOOP_EN), loopStartIdx(), loopEndIdx(), loopRepeatCount(), loopRepeatsRemaining);
		enterStage(nxt);
	}

	void process(const ProcessArgs& args) override {
		float dt = sanitizef(args.sampleTime);
		if (dt < 0.f)
			dt = 0.f;
		float sr = (dt > 0.f) ? 1.f / dt : 48000.f;
		sampleCounter++;

		// Editor sync/apply for the selected stage.
		int sel = selectedStage();
		if (sel != lastSelected) {
			syncEditorFromStage(sel);
			lastSelected = sel;
		} else {
			applyEditorToStage(sel);
		}

		// Fixed time scale effective snapshot.
		{
			float v = clampf(sanitizef(params[FIXED_SCALE].getValue()), 0.f, 1.f);
			float pos = v;
			if (inputs[TIME_CV_IN].isConnected()) {
				float att = clampf(sanitizef(params[TIME_ATTEN].getValue()), -1.f, 1.f);
				pos = clamp01(pos + att * clampf(sanitizef(inputs[TIME_CV_IN].getVoltage()), -10.f, 10.f) / 10.f);
			}
			effFixedScale = std::pow(10.f, -2.f + 4.f * pos);
		}

		int pulseMode = intParam(PULSE_MODE, 0, 4);
		bool clockMode = intParam(TIME_MODE, 0, 1) == 1;
		bool bpmCounting = intParam(CLOCK_COUNTING, 0, 1) == 1;
		static const float divBeats[7] = {0.125f, 1.f / 6.f, 0.25f, 1.f / 3.f, 0.5f, 2.f / 3.f, 1.f};
		float divBeat = divBeats[intParam(CLOCK_DIVISION, 0, 6)];

		// Transport buttons and pulses.
		bool startBtn = sanitizef(params[START_BTN].getValue()) > 0.5f;
		bool stopBtn = sanitizef(params[STOP_BTN].getValue()) > 0.5f;
		bool startBtnEdge = startBtn && !prevStartBtn;
		bool stopBtnEdge = stopBtn && !prevStopBtn;
		prevStartBtn = startBtn;
		prevStopBtn = stopBtn;
		bool startPulseGate = sanitizef(inputs[START_PULSE_IN].getVoltage()) >= 1.f;
		bool stopPulseGate = sanitizef(inputs[STOP_PULSE_IN].getVoltage()) >= 1.f;
		bool startPulseEdge = startPulseGate && !prevStartPulse;
		bool stopPulseEdge = stopPulseGate && !prevStopPulse;
		prevStartPulse = startPulseGate;
		prevStopPulse = stopPulseGate;

		bool startAction = startBtnEdge || (pulseMode != 1 && startPulseEdge);
		bool stopAction = stopBtnEdge || (pulseMode != 1 && stopPulseEdge);
		if (startAction) {
			if (haltedAtStop) {
				haltedAtStop = false;
				running = true;
				advanceToNext();
			} else {
				running = true;
			}
		}
		if (stopAction)
			running = false;

		// Clock edge + BPM tracker.
		bool clockGate = sanitizef(inputs[CLOCK_IN].getVoltage()) >= 1.f;
		bool clockEdge = clockGate && !prevClock;
		prevClock = clockGate;
		if (!inputs[CLOCK_IN].isConnected()) {
			bpmValid = false;
			lastClockEdgeSample = -1;
			lastClockInterval = 0;
		} else if (clockEdge) {
			if (lastClockEdgeSample >= 0) {
				int64_t interval = sampleCounter - lastClockEdgeSample;
				if (interval > 0) {
					bool staleGap = bpmValid && lastClockInterval > 0 && interval > 2 * lastClockInterval;
					if (staleGap) {
						bpmValid = false;
						lastClockInterval = 0;
					} else {
						bpmSnapshot = clampf(60.f * sr / (float)interval, 30.f, 300.f);
						bpmValid = true;
						lastClockInterval = interval;
					}
				}
			}
			lastClockEdgeSample = sampleCounter;
		}

		// Addressing pre-empts normal advance in Continuous mode.
		int addrMode = intParam(ADDR_MODE, 0, 2);
		int addrStage = 0;
		if (inputs[ADDR_CV_IN].isConnected()) {
			float av = clampf(sanitizef(inputs[ADDR_CV_IN].getVoltage()), 0.f, 10.f);
			addrStage = clamp((int)std::floor(av / 10.f * 16.f), 0, 15);
		}
		bool addrPulseGate = sanitizef(inputs[ADDR_PULSE_IN].getVoltage()) >= 1.f;
		bool addrPulseEdge = addrPulseGate && !prevAddrPulse;
		prevAddrPulse = addrPulseGate;

		bool addressedThisSample = false;
		if (addrMode == 1 && inputs[ADDR_CV_IN].isConnected()) {
			if (addrStage != currentStage)
				enterStage(addrStage);
			addressedThisSample = true;
		} else if (addrMode == 2 && addrPulseEdge && inputs[ADDR_CV_IN].isConnected()) {
			enterStage(addrStage);
			addressedThisSample = true;
		}

		float progress = 0.f;
		bool quantV = switchOn(QUANT_V);
		bool quantT = switchOn(QUANT_T);
		float durationSec = effStageSeconds(stages[currentStage], quantT) * effFixedScale;
		if (durationSec < dt && dt > 0.f)
			durationSec = dt;

		if (running && !haltedAtStop) {
			bool completed = false;
			if (clockMode && !bpmCounting) {
				// Pulse counting.
				bool sustainGate = (pulseMode == 2) ? stopPulseGate : false;
				bool enableGate = (pulseMode == 3) ? startPulseGate : true;
				if (clockEdge && !sustainGate && enableGate)
					clockAccum += 1.f;
				if (clockAccum >= divBeat) {
					clockAccum = 0.f;
					completed = true;
				}
				float est = clockAccum;
				if (bpmValid && lastClockEdgeSample >= 0) {
					float secsSince = (float)(sampleCounter - lastClockEdgeSample) * dt;
					float intervalSec = 60.f / bpmSnapshot;
					if (intervalSec > 0.f) {
						float fracBeat = secsSince / intervalSec;
						if (fracBeat < 1.f)
							est += fracBeat;
					}
				}
				progress = divBeat > 0.f ? clampf(est / divBeat, 0.f, 1.f) : 1.f;
			} else if (clockMode && bpmCounting) {
				if (bpmValid) {
					float dur = divBeat * 60.f / bpmSnapshot;
					bool frozen = (pulseMode == 2 && stopPulseGate) || (pulseMode == 3 && !startPulseGate);
					if (!frozen)
						stageElapsed += dt;
					progress = dur > 0.f ? clampf(stageElapsed / dur, 0.f, 1.f) : 1.f;
					completed = stageElapsed >= dur;
				} else {
					progress = 0.f;
				}
			} else {
				bool frozen = (pulseMode == 2 && stopPulseGate) || (pulseMode == 3 && !startPulseGate);
				if (!frozen)
					stageElapsed += dt;
				progress = durationSec > 0.f ? clampf(stageElapsed / durationSec, 0.f, 1.f) : 1.f;
				completed = stageElapsed >= durationSec;
			}

			if (completed && !addressedThisSample) {
				if (pulseMode == 4 && currentStage == intParam(STOP_STAGE, 0, 15)) {
					running = false;
					haltedAtStop = true;
					stageElapsed = 0.f;
					progress = 0.f;
				} else {
					advanceToNext();
					progress = 0.f;
				}
			} else if (completed && addressedThisSample && addrMode == 1) {
				// Continuous addressing: repeat the addressed stage.
				if (pulseMode == 4 && currentStage == intParam(STOP_STAGE, 0, 15)) {
					running = false;
					haltedAtStop = true;
					stageElapsed = 0.f;
					clockAccum = 0.f;
					progress = 0.f;
				} else {
					enterStage(currentStage);
					progress = 0.f;
				}
			}
		} else {
			// Frozen progress from retained elapsed/accumulator.
			if (clockMode && !bpmCounting)
				progress = divBeat > 0.f ? clampf(clockAccum / divBeat, 0.f, 1.f) : 0.f;
			else if (durationSec > 0.f)
				progress = clampf(stageElapsed / durationSec, 0.f, 1.f);
			if (haltedAtStop)
				progress = 0.f;
		}

		// Outputs.
		int nxt = previewNextStage();
		float curVA = effStageVolts(stages[currentStage], false, quantV);
		float curVB = effStageVolts(stages[currentStage], true, quantV);
		float outVA = curVA, outVB = curVB;
		if (switchOn(INTERP_V)) {
			float nVA = effStageVolts(stages[nxt], false, quantV);
			float nVB = effStageVolts(stages[nxt], true, quantV);
			outVA = curVA + (nVA - curVA) * progress;
			outVB = curVB + (nVB - curVB) * progress;
		}
		float curTimeSec = effStageSeconds(stages[currentStage], quantT);
		float timeOut = curTimeSec;
		if (switchOn(INTERP_T)) {
			float nextTimeSec = effStageSeconds(stages[nxt], quantT);
			timeOut = curTimeSec + (nextTimeSec - curTimeSec) * progress;
		}
		outputs[VOLT_A_OUT].setVoltage(clampf(outVA, 0.f, 10.f));
		outputs[VOLT_B_OUT].setVoltage(clampf(outVB, 0.f, 10.f));
		outputs[TIME_CV_OUT].setVoltage(clampf(timeOut, 0.f, 10.f));
		outputs[PULSE1_OUT].setVoltage(pulseGen[0].process(dt) ? 10.f : 0.f);
		outputs[PULSE2_OUT].setVoltage(pulseGen[1].process(dt) ? 10.f : 0.f);
		outputs[ALL_PULSES_OUT].setVoltage(pulseGen[2].process(dt) ? 10.f : 0.f);
	}

	json_t* dataToJson() override {
		json_t* rootJ = json_object();
		json_object_set_new(rootJ, "running", json_boolean(running));
		json_t* stagesJ = json_array();
		for (int i = 0; i < 16; i++) {
			json_t* st = json_object();
			json_object_set_new(st, "voltAPos", json_real(stages[i].voltAPos));
			json_object_set_new(st, "voltBPos", json_real(stages[i].voltBPos));
			json_object_set_new(st, "timePos", json_real(stages[i].timePos));
			json_object_set_new(st, "pulse1", json_boolean(stages[i].pulse1));
			json_object_set_new(st, "pulse2", json_boolean(stages[i].pulse2));
			json_object_set_new(st, "voltSource", json_integer(stages[i].voltSource));
			json_object_set_new(st, "timeSource", json_integer(stages[i].timeSource));
			json_array_append_new(stagesJ, st);
		}
		json_object_set_new(rootJ, "stages", stagesJ);
		return rootJ;
	}

	void dataFromJson(json_t* rootJ) override {
		if (!rootJ)
			return;
		json_t* r = json_object_get(rootJ, "running");
		if (r && json_is_boolean(r))
			running = json_boolean_value(r);
		json_t* stagesJ = json_object_get(rootJ, "stages");
		if (stagesJ && json_is_array(stagesJ)) {
			size_t n = std::min((size_t)16, json_array_size(stagesJ));
			for (size_t i = 0; i < n; i++) {
				json_t* st = json_array_get(stagesJ, i);
				if (!st || !json_is_object(st))
					continue;
				Stage303& s = stages[i];
				json_t* v;
				v = json_object_get(st, "voltAPos"); if (v && (json_is_real(v) || json_is_integer(v))) s.voltAPos = clamp01((float)json_number_value(v));
				v = json_object_get(st, "voltBPos"); if (v && (json_is_real(v) || json_is_integer(v))) s.voltBPos = clamp01((float)json_number_value(v));
				v = json_object_get(st, "timePos"); if (v && (json_is_real(v) || json_is_integer(v))) s.timePos = clamp01((float)json_number_value(v));
				v = json_object_get(st, "pulse1"); if (v && json_is_boolean(v)) s.pulse1 = json_boolean_value(v);
				v = json_object_get(st, "pulse2"); if (v && json_is_boolean(v)) s.pulse2 = json_boolean_value(v);
				v = json_object_get(st, "voltSource"); if (v && json_is_integer(v)) s.voltSource = clamp((int)json_integer_value(v), 0, 4);
				v = json_object_get(st, "timeSource"); if (v && json_is_integer(v)) s.timeSource = clamp((int)json_integer_value(v), 0, 4);
			}
		}
		currentStage = 0;
		stageElapsed = 0.f;
		haltedAtStop = false;
		loopRepeatsRemaining = loopRepeatCount();
		clockAccum = 0.f;
		bpmValid = false;
		lastClockEdgeSample = -1;
		lastClockInterval = 0;
		prevStartBtn = prevStopBtn = false;
		prevStartPulse = prevStopPulse = false;
		prevClock = false;
		prevAddrPulse = false;
		lastSelected = -1;
		syncEditorFromStage(selectedStage());
	}

	void randomizeAllStages() {
		for (int i = 0; i < 16; i++) {
			Stage303& st = stages[i];
			st.voltAPos = clamp01(random::uniform());
			st.voltBPos = clamp01(random::uniform());
			st.timePos = clamp01(random::uniform());
			st.pulse1 = random::uniform() < 0.25f;
			st.pulse2 = random::uniform() < 0.25f;
		}
	}

	void onRandomize(const Module::RandomizeEvent& e) override {
		// Randomize all stored stages, then Rack-randomize continuous
		// global parameters (structural switches are disabled there).
		randomizeAllStages();
		Module::onRandomize(e);
		lastSelected = -1;
		syncEditorFromStage(selectedStage());
	}
};

const char* SGS303::ClockDivisionQuantity::labels[7] = {
	"32nd note", "16th triplet", "16th note", "Eighth triplet", "Eighth note", "Quarter triplet", "Quarter note"
};

struct SGS303Widget : ModuleWidget {
	SGS303Widget(SGS303* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/SGS303.svg")));

		addChild(createWidget<ScrewSilver>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewSilver>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewSilver>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewSilver>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		// Panel redesign (2026-12-12, Chunk 8): focused editor full-width at
		// top (selector -> details contiguous in both tab orders), globals
		// below, transport buttons off the output row. Creation = panel order.
		auto EP = [](int col, float y) { return Vec(35.f + (float)col * 70.f, y); };

		// Stage editor row 1
		addParam(createParamCentered<RoundBlackSnapKnob>(EP(0, 48.f), module, SGS303::STAGE_SEL));
		addParam(createParamCentered<RoundBlackKnob>(EP(1, 48.f), module, SGS303::VOLT_A));
		addParam(createParamCentered<RoundBlackKnob>(EP(2, 48.f), module, SGS303::VOLT_B));
		addParam(createParamCentered<RoundBlackKnob>(EP(3, 48.f), module, SGS303::STAGE_TIME));
		addParam(createParamCentered<CKSS>(EP(4, 48.f), module, SGS303::PULSE1_SW));
		addParam(createParamCentered<CKSS>(EP(5, 48.f), module, SGS303::PULSE2_SW));
		// Stage editor row 2 (sources + external inputs)
		addParam(createParamCentered<RoundBlackSnapKnob>(EP(0, 100.f), module, SGS303::VOLT_SRC));
		addParam(createParamCentered<RoundBlackSnapKnob>(EP(1, 100.f), module, SGS303::TIME_SRC));
		addInput(createInputCentered<PJ301MPort>(EP(2, 100.f), module, SGS303::EXT_A));
		addInput(createInputCentered<PJ301MPort>(EP(3, 100.f), module, SGS303::EXT_B));
		addInput(createInputCentered<PJ301MPort>(EP(4, 100.f), module, SGS303::EXT_C));
		addInput(createInputCentered<PJ301MPort>(EP(5, 100.f), module, SGS303::EXT_D));

		// Interpolation / quantize / ranges
		addParam(createParamCentered<CKSS>(EP(0, 152.f), module, SGS303::INTERP_V));
		addParam(createParamCentered<CKSS>(EP(1, 152.f), module, SGS303::INTERP_T));
		addParam(createParamCentered<CKSS>(EP(2, 152.f), module, SGS303::QUANT_V));
		addParam(createParamCentered<CKSS>(EP(3, 152.f), module, SGS303::QUANT_T));
		addParam(createParamCentered<RoundBlackSnapKnob>(EP(4, 152.f), module, SGS303::VOLT_RANGE));
		addParam(createParamCentered<RoundBlackSnapKnob>(EP(5, 152.f), module, SGS303::TIME_RANGE));

		// Fixed scale trio (Time CV immediately after its attenuverter), pulse mode, loop enable
		addParam(createParamCentered<RoundBlackKnob>(EP(0, 204.f), module, SGS303::FIXED_SCALE));
		addParam(createParamCentered<RoundBlackKnob>(EP(1, 204.f), module, SGS303::TIME_ATTEN));
		addInput(createInputCentered<PJ301MPort>(EP(2, 204.f), module, SGS303::TIME_CV_IN));
		addParam(createParamCentered<RoundBlackSnapKnob>(EP(3, 204.f), module, SGS303::PULSE_MODE));
		addParam(createParamCentered<RoundBlackSnapKnob>(EP(4, 204.f), module, SGS303::STOP_STAGE));
		addParam(createParamCentered<CKSS>(EP(5, 204.f), module, SGS303::LOOP_EN));

		// Loop markers + addressing
		addParam(createParamCentered<RoundBlackSnapKnob>(EP(0, 256.f), module, SGS303::LOOP_START));
		addParam(createParamCentered<RoundBlackSnapKnob>(EP(1, 256.f), module, SGS303::LOOP_END));
		addParam(createParamCentered<RoundBlackSnapKnob>(EP(2, 256.f), module, SGS303::LOOP_REPEAT));
		addParam(createParamCentered<RoundBlackSnapKnob>(EP(3, 256.f), module, SGS303::ADDR_MODE));
		addInput(createInputCentered<PJ301MPort>(EP(4, 256.f), module, SGS303::ADDR_CV_IN));
		addInput(createInputCentered<PJ301MPort>(EP(5, 256.f), module, SGS303::ADDR_PULSE_IN));

		addInput(createInputCentered<PJ301MPort>(EP(0, 278.f), module, SGS303::START_PULSE_IN));
		addInput(createInputCentered<PJ301MPort>(EP(1, 278.f), module, SGS303::STOP_PULSE_IN));

		// Clock group (Clock In first, then its mode controls) + transport buttons
		addInput(createInputCentered<PJ301MPort>(EP(0, 308.f), module, SGS303::CLOCK_IN));
		addParam(createParamCentered<RoundBlackSnapKnob>(EP(1, 308.f), module, SGS303::TIME_MODE));
		addParam(createParamCentered<RoundBlackSnapKnob>(EP(2, 308.f), module, SGS303::CLOCK_COUNTING));
		addParam(createParamCentered<RoundBlackSnapKnob>(EP(3, 308.f), module, SGS303::CLOCK_DIVISION));
		addParam(createParamCentered<VCVButton>(EP(4, 308.f), module, SGS303::START_BTN));
		addParam(createParamCentered<VCVButton>(EP(5, 308.f), module, SGS303::STOP_BTN));

		const int outIds[6] = {SGS303::VOLT_A_OUT, SGS303::VOLT_B_OUT, SGS303::TIME_CV_OUT, SGS303::PULSE1_OUT, SGS303::PULSE2_OUT, SGS303::ALL_PULSES_OUT};
		const float outX[6] = {36.f, 108.f, 180.f, 252.f, 324.f, 396.f};
		for (int i = 0; i < 6; i++)
			addOutput(createOutputCentered<PJ301MPort>(Vec(outX[i], 344.f), module, outIds[i]));
	}

	void withStageHistory(SGS303* module, const std::string& name, std::function<void()> fn) {
		json_t* oldJ = module->toJson();
		fn();
		history::ModuleChange* h = new history::ModuleChange;
		h->name = name;
		h->moduleId = module->id;
		h->oldModuleJ = oldJ;
		h->newModuleJ = module->toJson();
		APP->history->push(h);
	}

	void appendContextMenu(Menu* menu) override {
		SGS303* m = dynamic_cast<SGS303*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createMenuItem("Clear all stages", "", [=]() {
			withStageHistory(m, "clear all stages", [=]() {
				m->resetStagesToDefaults();
				m->lastSelected = -1;
				m->syncEditorFromStage(m->selectedStage());
			});
		}));
		menu->addChild(createMenuItem("Copy stage to next stage", "", [=]() {
			withStageHistory(m, "copy stage to next stage", [=]() {
				int sel = m->selectedStage();
				m->applyEditorToStage(sel);
				m->stages[(sel + 1) % 16] = m->stages[sel];
			});
		}));
		menu->addChild(createMenuItem("Randomize all stages", "", [=]() {
			withStageHistory(m, "randomize all stages", [=]() {
				m->randomizeAllStages();
				m->lastSelected = -1;
				m->syncEditorFromStage(m->selectedStage());
			});
		}));
		menu->addChild(createMenuItem("Capture external voltage to selected stage", "", [=]() {
			withStageHistory(m, "capture external voltage to selected stage", [=]() {
				int sel = m->selectedStage();
				m->applyEditorToStage(sel);
				Stage303& st = m->stages[sel];
				if (st.voltSource > 0) {
					float pos = clamp01(sanitizef(m->inputs[SGS303::EXT_A + st.voltSource - 1].getVoltage()) / 10.f);
					st.voltAPos = pos;
					st.voltBPos = pos;
					m->syncEditorFromStage(sel);
				}
			});
		}));
		menu->addChild(createMenuItem("Capture external time to selected stage", "", [=]() {
			withStageHistory(m, "capture external time to selected stage", [=]() {
				int sel = m->selectedStage();
				m->applyEditorToStage(sel);
				Stage303& st = m->stages[sel];
				if (st.timeSource > 0) {
					st.timePos = clamp01(sanitizef(m->inputs[SGS303::EXT_A + st.timeSource - 1].getVoltage()) / 10.f);
					m->syncEditorFromStage(sel);
				}
			});
		}));
	}
};

Model* modelSGS303 = createModel<SGS303, SGS303Widget>("SGS303");
