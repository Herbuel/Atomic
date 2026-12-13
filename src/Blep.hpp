// Atomic, a VCV Rack plugin. Copyright (C) 2026 Jakub Ciupinski.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "plugin.hpp"
#include <dsp/minblep.hpp>
#include <array>
#include <cmath>
#include <utility>

/** A band-limited step, the edge a Seq puts on its jack under a Clock in
hertz (`Count::hertz`), its BLEP on. A step from one note to the next is a corner on
a sample, and at audio rate a corner is every harmonic up past the Nyquist
folded back as noise; MinBLEP adds, over the few samples after the edge, the
difference between that corner and a step with nothing above the Nyquist in
it, placed at the moment the edge fell between two samples. Minimum phase, so
it adds no latency: the edge is heard on the sample it falls in, as it was.
Rack's own `MinBlepGenerator` works its impulse out in every instance, and a
Seq holds one a channel, so the impulse here is one table for all of them. */

namespace rig {

struct Blep {
	static constexpr int Z = 16, O = 32; // zero-crossings, and the oversampling of the table
	static constexpr int LEN = 2 * Z;
	/** The step's impulse, worked out once. Two ones past its end, so an
	edge a whole frame back reads its last point and the one after it. */
	static const float* impulse() {
		static const std::vector<float> table = [] {
			std::vector<float> t(LEN * O + 2, 1.f);
			dsp::minBlepImpulse(Z, O, t.data());
			return t;
		}();
		return table.data();
	}
	float buf[LEN] = {};
	int pos = 0;
	int left = 0; // the samples still owed a correction, nought once it has played out

	/** A step of `x` at `p`, minus one to nought: how far before the
	current frame it fell, which is already the step's value. */
	void insert(float p, float x) {
		const float* imp = impulse();
		for (int j = 0; j < LEN; j++) {
			const float i = ((float)j - p) * O;
			buf[(pos + j) % LEN] += x * (math::interpolateLinear(imp, i) - 1.f);
		}
		left = LEN;
	}
	/** The correction for this frame, which the naive value is added to. */
	float process() {
		const float v = buf[pos];
		buf[pos] = 0.f;
		pos = (pos + 1) % LEN;
		if (left > 0)
			left--;
		return v;
	}
	void clear() {
		for (float& b : buf)
			b = 0.f;
		left = 0;
	}
};

/** The way back down from four times the rate, for a Seq oversampling at
audio rate: four points a frame in, one out, through a lowpass at seven
eighths of the Nyquist, which is what a curve bending faster than a sample can
follow needs and a BLEP alone cannot give it. Minimum phase: the magnitude of a 128-tap Blackman-Harris windowed sinc,
so its aliasing and its top, and about three frames of delay where the
linear-phase sinc had sixteen, which moved a Seq switched to it 31 degrees at
middle C against a stock VCO; the treble comes a few frames later still, and
an edge rings after itself only. The table is that sinc made minimum phase
through its real cepstrum, computed offline. A held value
comes out as exactly itself: once every point in the filter is the one value,
nothing is summed, so a step standing still under the Clock reads its own
volts. */
struct Decimate4 {
	static constexpr int Q = 32, TAPS = 4 * Q;
	// Computed offline: the linear-phase kernel turned minimum phase.
	static constexpr float KERNEL[TAPS] = {
	    5.5689033e-06f, 4.89416503e-05f, 0.000238531215f, 0.000844057925f,
	    0.00240617225f, 0.00582963527f, 0.0123881495f, 0.0235561949f,
	    0.0406099559f, 0.0640166503f, 0.0927474738f, 0.123763951f,
	    0.151981091f, 0.170947671f, 0.174283714f, 0.157617208f,
	    0.120467793f, 0.0673688985f, 0.00761386449f, -0.0466143488f,
	    -0.0834053722f, -0.0946916637f, -0.0790266065f, -0.0424765252f,
	    0.00290979495f, 0.042742879f, 0.0649065605f, 0.0635400258f,
	    0.0409106854f, 0.00642169416f, -0.0269366215f, -0.0473874844f,
	    -0.0486056036f, -0.0317810273f, -0.0047541582f, 0.0213644578f,
	    0.0366781f, 0.0362702384f, 0.0217793511f, 0.000257662323f,
	    -0.0190722779f, -0.0287100632f, -0.0257741875f, -0.012771566f,
	    0.00392514673f, 0.0170771715f, 0.0216725269f, 0.0167949376f,
	    0.00558258128f, -0.00652894974f, -0.0143607537f, -0.0151623267f,
	    -0.00950162966f, -0.000624374154f, 0.00726956555f, 0.0109565223f,
	    0.00945617156f, 0.00415870941f, -0.00210230205f, -0.00648690716f,
	    -0.0073916913f, -0.00497231722f, -0.00081222514f, 0.00299364888f,
	    0.00484482152f, 0.00426569115f, 0.00193351466f, -0.000815191615f,
	    -0.00269363576f, -0.00303243476f, -0.00197107407f, -0.000249352702f,
	    0.00123684771f, 0.00187031614f, 0.00153957674f, 0.000591505956f,
	    -0.000417529141f, -0.00101846592f, -0.00102705379f, -0.000569487158f,
	    4.14900048e-05f, 0.0004915347f, 0.00061111383f, 0.000422401704f,
	    8.57148377e-05f, -0.000207300801f, -0.000331135592f, -0.000270062987f,
	    -9.92786241e-05f, 7.29692735e-05f, 0.000165182861f, 0.000154919998f,
	    7.45340337e-05f, -1.86060979e-05f, -7.64689173e-05f, -8.12235595e-05f,
	    -4.57625252e-05f, 1.07887048e-06f, 3.31863396e-05f, 3.93178161e-05f,
	    2.43986696e-05f, 2.31482031e-06f, -1.37351372e-05f, -1.76952565e-05f,
	    -1.15250423e-05f, -1.6900391e-06f, 5.58746687e-06f, 7.46013004e-06f,
	    4.83026403e-06f, 6.40862518e-07f, -2.35053392e-06f, -2.97049527e-06f,
	    -1.72951855e-06f, 1.19524197e-08f, 1.073319e-06f, 1.06877469e-06f,
	    3.89745728e-07f, -2.65493376e-07f, -4.38465412e-07f, -1.91127199e-07f,
	    7.28071373e-08f, 1.07608989e-07f, 3.6319866e-08f, -4.06045962e-09f,
	    -2.18219165e-08f, -6.45742542e-10f, -1.12753926e-09f, 1.84299315e-09f,
	};
	/** The kernel oldest first, which is the window's own order, so a
	frame's sum reads both straight through. */
	static const float* kernel() {
		static const std::array<float, TAPS> table = [] {
			std::array<float, TAPS> t{};
			for (int i = 0; i < TAPS; i++)
				t[i] = KERNEL[TAPS - 1 - i];
			return t;
		}();
		return table.data();
	}
	// The last TAPS points, twice over so a frame's window is one run.
	float buf[2 * TAPS] = {};
	int pos = 0;
	int same = 0; // how many points running, the newest back, are the newest's value
	/** The four points of a frame, oldest first; the frame's value. */
	float process(const float* x) {
		push(x);
		if (same >= TAPS)
			return x[3];
		return sum();
	}
	/** The four points of a frame taken into the window, its value not
	summed: Eco's ring table (`EcoRing`) gives the value, and the window
	stays what a frame played in full leaves, so the next one is. */
	void push(const float* x) {
		for (int j = 0; j < 4; j++) {
			same = buf[(pos + TAPS - 1) % TAPS] == x[j] ? std::min(same + 1, TAPS) : 1;
			buf[pos] = buf[pos + TAPS] = x[j];
			pos = (pos + 1) % TAPS;
		}
	}
	/** The window through the kernel. */
	float sum() const {
		const float* k = kernel();
		const float* b = buf + pos; // oldest first, as the kernel is
		// Sixteen running sums, four vectors of four, a tap in sixteen to
		// each, added in a fixed tree: the order is written out, so the sum
		// runs four lanes at a time without the compiler reassociating
		// anything, and every platform sums alike.
		simd::float_4 lane[4] = {0.f, 0.f, 0.f, 0.f};
		for (int i = 0; i < TAPS; i += 16)
			for (int v = 0; v < 4; v++)
				lane[v] += simd::float_4::load(k + i + 4 * v) * simd::float_4::load(b + i + 4 * v);
		const simd::float_4 s = (lane[0] + lane[2]) + (lane[1] + lane[3]);
		return (s[0] + s[2]) + (s[1] + s[3]);
	}
	/** The frames until a value held from now comes out as itself. */
	int settling() const { return (TAPS - same + 3) / 4; }
	/** Filled with `v`, as if it had stood there for ever. */
	void fill(float v) {
		for (float& b : buf)
			b = v;
		same = TAPS;
	}
	/** Eco's straight line (`EcoLine`): a window that holds nothing but a
	line, its newest point `newest` and rising `slope` a frame, comes out as
	the kernel's sum times the newest less its delay in frames times the
	slope, two products where the window is a hundred and twenty-eight.
	Equal to `process` on such a window but for the order of the sum, so a
	few ulps apart. */
	static float filteredLine(float newest, float slope) {
		static const std::pair<float, float> gainLag = [] {
			double gain = 0.0, lag = 0.0;
			for (int i = 0; i < TAPS; i++) {
				gain += kernel()[i];
				lag += kernel()[i] * (TAPS - 1 - i) / 4.0;
			}
			return std::make_pair((float)gain, (float)lag);
		}();
		return gainLag.first * newest - gainLag.second * slope;
	}
	/** Filled with that line, as if it had run there for ever, so a frame
	that leaves it is filtered as though every frame on it had been. */
	void fillWithLine(float newest, float slope) {
		for (int i = 0; i < TAPS; i++)
			buf[i] = buf[i + TAPS] = newest - (float)(TAPS - 1 - i) * 0.25f * slope;
		pos = 0;
		same = 1;
	}
};

/** Eco's shortcut for an oversampled jack running on a straight line, a saw
under a Clock in hertz for most of its cycle (`Seq::bandLimit`): once the
frames have followed one line long enough for the decimator's whole window
to hold nothing else, each frame on it is the line's filtered value
(`Decimate4::filteredLine`) and the window is not run; the first frame off
it fills the window with the line (`Decimate4::fillWithLine`) and is filtered
as before. A frame is on the line when it lands within `TOLERANCE` of where
the line says, and the curve the Seq reads stood still under it
(`Seq::ecoCurveHeld`), which is what makes this Eco's and not exact: a curve
bending by less than that a frame is taken for straight, and a line's
rounding is not the window's. The frames count from the line's first; the slope is the
mean rise a frame since then. */
struct EcoLine {
	/** Frames on the line before the window holds nothing else: the
	decimator's taps and a BLEP's, at four points a frame, and one more. */
	static constexpr int SETTLED = (Blep::LEN + Decimate4::TAPS) / 4 + 1;
	/** How near the line a frame must land, in volts: about a
	hundred-thousandth of a semitone at a volt an octave, far under any
	ear, and over a float's rounding of a line ten volts high. */
	static constexpr float TOLERANCE = 1e-5f;
	float from = 0.f, slope = 0.f;
	int frames = 0;
	bool skipping = false; // frames played by the shortcut, the window not run since
	bool filled = false;   // begun where the shortcut left it, the window filled with the line it was on
	float fillSlope = 0.f; // and that line's rise a frame
	bool settled() const { return frames >= SETTLED; }
	/** Whether the window holds this line and nothing else: settled on it,
	played by the shortcut, or filled with it as the shortcut left it
	(`leave`) and on it since. */
	bool alone() const { return skipping || filled || settled(); }
	/** The rise a frame of the line the window holds, where it is alone:
	the line it was filled with until this one has its own measure, its
	mean over as many frames as the shortcut needs. */
	float windowSlope() const { return filled && !settled() ? fillSlope : slope; }
	bool continuesTo(float v) const { return std::fabs(v - (from + slope * (float)(frames + 1))) <= TOLERANCE; }
	void restartAt(float v) {
		from = v;
		slope = 0.f;
		frames = 0;
		filled = false;
	}
	void extendTo(float v) {
		frames++;
		slope = (v - from) / (float)frames;
	}
	/** Whether a frame played in full landing on `v` carries the line on,
	or begins it where it has only its first frame. */
	bool carriesOn(float v) const { return frames == 0 || continuesTo(v); }
	/** Off the line after frames the shortcut played: the window `down`
	filled with the line they were on, ending on `was`, and the line begun
	again there. */
	void leave(Decimate4& down, float was) {
		if (!skipping)
			return;
		down.fillWithLine(was, slope);
		fillSlope = slope;
		restartAt(was);
		skipping = false;
		filled = true;
	}
};

/** Eco's ring table (`ECO_RING`): the frames after a saw's edge, while the
band-limit rings it out, read from a table of how the oversampled edge and
the decimator answer a unit edge, rather than summed. A frame played in full
sums the window; the filter is linear, so where the window held one straight
line before the edge and the line carries on after it, shifted by the edge's
height, the frame is the line's filtered value (`Decimate4::filteredLine`)
plus the height times the table's answer at that many frames after an edge
falling where this one fell in its frame, read between the two nearest of
its rows; the floats' rounding, summed in another order, is what puts it a
hair off the sum (`TOLERANCE`). The window and the edges are still
fed the frame's points (`Decimate4::push`), so a frame played in full after
it, whatever ends the ring, finds them as it would have. */
struct EcoRing {
	/** Frames after the edge the table covers, the edge's own first: the
	window holds nothing of the edge from the frame after the last, the line
	settled (`EcoLine::SETTLED`). */
	static constexpr int K = EcoLine::SETTLED + 1;
	/** How near the sum a frame from the table lands, in volts, the line's
	own (`EcoLine::TOLERANCE`): the table is the sum's answer but for the
	floats' rounding, a few microvolts on an edge of twenty volts, the most
	a jack can jump. Held by the dev build's quiet check (`Seq::ecoRingFrame`). */
	static constexpr float TOLERANCE = EcoLine::TOLERANCE;
	/** Rows a quarter of the frame. An edge falls in the quarter before the
	first of the frame's four points it reaches, which is where its BLEP is
	put in (`Seq::bandLimit`), so the answer jumps where an edge crosses a
	point and the table is a quarter at a time, each quarter's ends its own.
	Inside one the BLEP's impulse is read between its own points
	(`Blep::insert`), `Blep::O` to a quarter, so the answer is a straight
	line between rows that far apart, and the table read between two of
	them is the sum's own answer but for the floats' rounding. */
	static constexpr int R = Blep::O;
	/** The table, `R` + 1 rows a quarter, each `K` frames from the edge's
	own: the frame's value less the line's, for an edge of one volt on a
	window of nought, put in as `Seq::bandLimit` puts it, four points a
	frame. */
	static const float* table() {
		static const std::vector<float> t = [] {
			std::vector<float> e(4 * (R + 1) * K);
			const float gain = Decimate4::filteredLine(1.f, 0.f);
			std::unique_ptr<Decimate4> down(new Decimate4());
			for (int q = 0; q < 4; q++)
				for (int r = 0; r <= R; r++) {
					// Where the edge falls, its quarter held at the row
					// that begins it: the point it reaches is `q`'s.
					const double tc = (q + (double)r / R) / 4.0;
					Blep edges;
					down->fill(0.f);
					for (int k = 0; k < K; k++) {
						float x[4];
						for (int j = 0; j < 4; j++) {
							if (k == 0 && j == q)
								edges.insert(-(float)(((j + 1) / 4.0 - tc) * 4.0), 1.f);
							x[j] = (k == 0 && j < q ? 0.f : 1.f) + edges.process();
						}
						e[((q * (R + 1)) + r) * K + k] = down->process(x) - gain;
					}
				}
			return e;
		}();
		return t.data();
	}
	int64_t from = -1;       // the edge's frame, or none ringing
	int quarter = 0;         // the quarter of its frame it fell in
	float row = 0.f, h = 0.f; // where in that quarter, in rows, and its height
	float slope = 0.f;        // the line's rise a frame, either side of it
	/** An edge at `tc` of its frame: its quarter found by the very test
	`Seq::bandLimit` puts a point before or after the edge by. */
	void fell(double tc) {
		quarter = 0;
		while (quarter < 3 && (quarter + 1) / 4.0 < tc)
			quarter++;
		row = (float)((tc * 4.0 - quarter) * R);
	}
	/** The frames since the edge where `frame` is one the table covers and
	the line has carried on unbroken from the edge (`line`, begun again
	there), else nought. The walk straight on one straight curve either
	side of the edge (`Seq::bandLimit`) and the frames since on one line
	are what make the line after the edge the line before it, shifted. */
	int at(int64_t frame, const EcoLine& line) const {
		const int64_t k = frame - from;
		return from >= 0 && k > 0 && k < K && line.frames == k - 1 ? (int)k : 0;
	}
	/** The frame's value, `k` frames after the edge, its naive value
	`naive`. */
	float value(int k, float naive) const {
		const int lo = std::min(std::max((int)row, 0), R - 1);
		const float f = row - (float)lo;
		const float* e = table() + (quarter * (R + 1) + lo) * K + k;
		return Decimate4::filteredLine(naive, slope) + h * (e[0] + f * (e[K] - e[0]));
	}
};

/** What a Seq hears at PHASE, brought up to four times the rate for its
Oversampling (`OVER_HZ_PARAM`), so the curves it reads between two samples are
read where the jack really was then, not on a straight line from one sample
to the next, whose corners folded through a fast curve were most of what
aliased (a fold rig went from -31 dB to -60 under 16 kHz). Eight samples in, four points a
frame out, through a minimum-phase lowpass at 0.95 of the jack's Nyquist:
about 1.6 frames late, a delay no filter that fills between samples can
avoid, since it must hear past the point it fills. The
volts are the jack's as they come, wrapped only after (`Seq::place`), and a
step of more than half a turn between two samples, ten volts being a whole
turn, is taken as the shorter way round: a phasor dropping from ten to nought
or from ten to minus ten, stands where it stood, the same place, rather than
being smeared into a sweep back through the whole cycle. The sum is of each sample's distance from the newest, unwrapped a sample
at a time, and each phase of the kernel sums to one, so a PHASE standing still
comes out as exactly itself and nothing is summed. The table is a
Blackman-Harris windowed sinc at 0.95 of the input's Nyquist, eight taps a
phase, made minimum phase through its real cepstrum, computed offline. */
struct PhaseUp4 {
	static constexpr int K = 8, TAPS = 4 * K;
	// Computed offline: the linear-phase kernel turned minimum phase, each
	// phase summing to one; 1.58 frames late at the bottom, 1.63 at a tenth
	// of the Nyquist.
	static constexpr float KERNEL[TAPS] = {
	    0.00123116127f, 0.00989759431f, 0.0422896444f, 0.124888383f,
	    0.281232072f, 0.506148995f, 0.744583883f, 0.900216104f,
	    0.88280109f, 0.669237869f, 0.331823727f, 0.00448814552f,
	    -0.194331184f, -0.226895213f, -0.143587186f, -0.0340166441f,
	    0.0346059085f, 0.047001669f, 0.0267501136f, 0.00407252187f,
	    -0.00616937237f, -0.00561388794f, -0.00183645054f, 0.000387507241f,
	    0.000635177621f, 0.000221587749f, -2.40264709e-05f, -3.60315871e-05f,
	    -4.85318836e-06f, 1.3860396e-06f, 2.95088909e-07f, 1.39659369e-08f,
	};
	double ring[K] = {}; // the last K volts heard, the newest at `pos`
	int pos = 0;
	int same = 0;       // how many, the newest back, are the newest's volts
	int64_t frame = -2; // the frame the newest was heard on
	/** The volts heard on `f`; a frame missed, or the first, and the
	filter stands on them as if they had stood there for ever. */
	void push(double v, int64_t f) {
		if (f != frame + 1) {
			for (double& r : ring)
				r = v;
			same = K;
		}
		else {
			same = ring[pos] == v ? std::min(same + 1, K) : 1;
			pos = (pos + 1) % K;
			ring[pos] = v;
		}
		frame = f;
	}
	/** Whether the points are the newest volts, every one. */
	bool settled() const { return same >= K; }
	/** A step between two samples taken the shorter way round, ten volts
	being a whole turn: its remainder. A step of half a turn or less is its
	own remainder bit for bit, the turns in it rounding to none and nothing
	taken off, the sign of a nought kept, and nearly every step is one; so
	only a step past half a turn asks the library, whose remainder is the
	slowest thing in the frame where it is the x87's, as on Windows. */
	static double shorterWay(double step) { return std::fabs(step) <= 5.0 ? step : std::remainder(step, 10.0); }
	/** The four points of the frame heard last, oldest first. */
	void points(double* out) const {
		double u[K];
		u[0] = 0.0;
		for (int k = 1; k < K; k++) {
			const double newer = ring[(pos - k + 1 + K) % K], older = ring[(pos - k + K) % K];
			u[k] = u[k - 1] - shorterWay(newer - older);
		}
		for (int j = 0; j < 4; j++) {
			double o = 0.0;
			for (int k = 1; k < K; k++)
				o += (double)KERNEL[4 * k + j] * u[k];
			out[j] = ring[pos] + o;
		}
	}
	void forget() { frame = -2; }
};

} // namespace rig
