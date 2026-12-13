// Atomic, a VCV Rack plugin. Copyright (C) 2026 Jakub Ciupinski.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <simd/functions.hpp>
#include "Whole.hpp"

/** How long things last: a pulse on a cable, and a transient on a screen.

Two lengths, kept apart on purpose. What a cable carries is a pulse whose
length the output's gate pie sets (`gateFrames`), a millisecond's trigger at
its least and the whole step at its most, and every pulse the plugin puts out
is made by one component (`Gates`), wherever it is made or passed on, never a
pulse stretched by the way it travelled. What a screen shows of a signal is another matter: a
millisecond is a sixteenth of a frame and an eye never sees it, so a screen
that watches a signal holds a short transient and lets it fall, and a
one-sample spike shows as a blink. Both are constants here and nowhere else,
so either is changed in one place. They are constants and not a settings
file on purpose: a constant read at build is one place and costs nothing on
the audio thread, where a setting would be a load on every sample.

Engine side, as everything a screen is handed is measured on the audio
thread, so this includes nothing of the look and the look nothing of it. */

namespace rig {

/** A trigger's pair of thresholds, Rack's own: low under a tenth of a volt,
high at a volt, and a gate counts as high over the volt. Every Schmitt
trigger in the rig and the RUN jack use these, and a ring, a Poly's feed and
a Seq's REC count a gate high over the volt too, so a ring lit by a Trg's IN
cable and one lit by its own cable (`Trg::latchRings`) light at the same
volt. */
const float TRIG_LOW = 0.1f;
const float TRIG_HIGH = 1.f;

/** A pulse's height, and its length where no step is known: ten volts for
a millisecond, the VCV voltage standard's trigger and what Fundamental's
dsp::PulseGenerator gives. */
const float TRIG_VOLTS = 10.f;
const int TRIG_MS = 1;

/** How many samples a trigger stands high: `TRIG_MS` counted in integers,
rounded up, since Rack's rates are whole hertz: 45 samples at 44.1 kHz,
never 44, which stops short of it. */
inline int64_t pulseFrames(float sampleRate) {
	const int64_t hz = (int64_t)wholeOf(sampleRate);
	return (hz * TRIG_MS + 999) / 1000;
}

/** A trigger where the next may come sooner than a millisecond after it:
`pulse` samples (`pulseFrames`), or half of `gap`, the samples to the next as
far as the firer knows, whichever is shorter, and never under one. A Seq
stepping faster than two milliseconds, a Clock at 4095 BPM times x255, still
puts out a trigger a step, each parted from the next by a fall. Under two
samples a step there is no room for a fall and they run together. */
inline int64_t triggerFrames(int64_t pulse, int64_t gap) {
	return std::max<int64_t>(1, std::min(pulse, gap / 2));
}

/** A gate pie's scale, a whole percent of the step, a count, and its
default: nought, the trigger, so every pulse stays what it was until a hand
turns the pie, and a save from before the pie, which carries none, loads it
at the same nought with nothing to map. One constant each, so either is set
in one place. */
const int GATE_FULL = 100;
const int GATE_DEFAULT = 0;

/** How long a pulse stands, by its output's gate pie, `percent` of the step,
nought to `GATE_FULL`: at nought the trigger (`trig`, `triggerFrames`), bit
for bit what every pulse was before the pie; above it that share of `step`,
the step the pulse marks as far as its firer knows (a Clock's tempo, the next
crossing of a rate, or the steps measured under an outside clock or a
PHASE), counted in integers and never shorter than the trigger; at full the
whole step less a sample, so a legato gate still falls between two steps and
an envelope fed it retriggers. Where no step is known it is the trigger. A
step of one sample leaves no room for a fall, and `Gates` takes the next
rise a sample late. */
inline int64_t gateFrames(int64_t trig, int64_t step, int percent) {
	if (percent <= 0 || step <= 0 || step == INT64_MAX)
		return trig;
	const int64_t whole = std::max<int64_t>(1, step - 1);
	const int64_t part = step / GATE_FULL * percent + step % GATE_FULL * percent / GATE_FULL;
	return std::min(whole, std::max(trig, part));
}

/** A pulse fired: its sample, its trigger, and the step it marks (none,
`INT64_MAX`), handed from a firer to whatever puts it out, which ends it by
its own pie (`until`). */
struct Fire {
	int64_t frame = 0, trig = 1, step = INT64_MAX;
	int64_t until(int percent) const { return frame + gateFrames(trig, step, percent); }
};

/** The pulses a module puts out, one lane a channel or a jack: every pulse
the family fires is one of these, so a SEQ's pulse jack, its gates over a
block of TRGs, a step's TRG out and a TRG's rings all rise, hold and fall the
same way, each lane its length by its output's gate pie (`gateFrames`).
Lane `l` is high from its fire until `fall[l]`, while the hand holds it as
well (`hold`). A lane fired again while still high stays high, its fall the
new one's (or, `longest`, the later of the two), where it is fired twice on
one sample, one pulse, and wherever the pie is at nought, the trigger every
pulse was before the pie and kept so bit for bit. A firer never fires again
the pulse it already sent (a landing re-aimed inside its window fires only
what it had not, `Strikes`), so any other fire is a new pulse, and a gate
fired while still high falls on that sample and rises on the next, so whatever it clocks
sees two edges and an envelope fed back-to-back gates starts again: the rise
comes a sample late only where two pulses meet. Pure state, the frames the engine's: the owner
writes its jack from `mask` whenever `fire` or `tick` moves it, and rests
until `next`, a fall being an event the way a rise is. */
template <int N>
struct Gates {
	static_assert(N >= 1 && N <= 32, "a lane a bit of one word");
	int64_t fall[N] = {};
	uint32_t high = 0;     // the lanes high now
	uint32_t owed = 0;     // lanes fired while high: low on the fire's sample, high on the next
	uint32_t held = 0;     // lanes the hand holds past their fall
	uint32_t firedNow = 0; // the lanes fired on the sample `firedAt`
	int64_t owedAt = -1;   // the sample `owed` was made on
	int64_t firedAt = -1;
	bool longest = false;  // a pulse fired again keeps the later fall, where the owner's always did
	static Gates keepingLongest() {
		Gates g;
		g.longest = true;
		return g;
	}
	uint32_t mask() const { return high; }
	bool any() const { return (high | owed) != 0; }
	/** Lanes `m` fired by `f`, each to stand by the pie `percent` (`Fire`).
	A lane fired twice on one sample is one pulse. */
	void fire(uint32_t m, const Fire& f, int percent) {
		const int64_t frame = f.frame;
		const int64_t until = std::max(f.until(percent), frame + 1);
		if (frame != firedAt) {
			firedAt = frame;
			firedNow = 0;
		}
		for (; m; m &= m - 1) {
			const int l = __builtin_ctz(m);
			if (l >= N)
				break;
			const uint32_t bit = 1u << l;
			if (((high | owed) & bit) && (percent <= 0 || (firedNow & bit))) {
				fall[l] = longest ? std::max(fall[l], until) : until;
				continue;
			}
			// A gate that ran right up to this sample, its step shorter than
			// its firer foresaw (a clock's pulse a sample early on a free
			// rate), fell on it: met as one still high, or the jack would go
			// from one gate into the next with no sample low between.
			const bool met = ((high | owed) & bit) || (percent > 0 && fall[l] == frame);
			firedNow |= bit;
			fall[l] = until;
			if (met) {
				high &= ~bit;
				owed |= bit;
				owedAt = frame;
			}
			else
				high |= bit;
		}
	}
	/** One lane, as `fire`. */
	void fireOne(int lane, const Fire& f, int percent) {
		if (lane >= 0 && lane < N)
			fire(1u << lane, f, percent);
	}
	/** The hand holds lanes `m` high past their fall, or lets them go. */
	void hold(uint32_t m) { held |= m; }
	void release(uint32_t m) { held &= ~m; }
	/** Frame `frame`: lanes past their fall let go, then the rises owed
	since an earlier sample. Returns whether the mask moved. */
	bool tick(int64_t frame) {
		const uint32_t was = high;
		for (uint32_t m = high & ~held; m; m &= m - 1) {
			const int l = __builtin_ctz(m);
			if (frame >= fall[l])
				high &= ~(1u << l);
		}
		if (owed && frame > owedAt) {
			high |= owed;
			owed = 0;
		}
		return high != was;
	}
	/** The soonest frame anything moves with no fire: a fall, or a rise
	owed; INT64_MAX where none comes by itself (nothing high, or only lanes
	the hand holds, whose release is a poke). */
	int64_t next() const {
		int64_t n = owed ? owedAt + 1 : INT64_MAX;
		for (uint32_t m = high & ~held; m; m &= m - 1)
			n = std::min(n, fall[__builtin_ctz(m)]);
		return n;
	}
	/** Every lane let go at once, a jack that stops being a pulse jack. */
	void clear() { high = owed = held = 0; }
};

/** A step measured between the rises a cable brings, where nothing else
says how long a step is: the shorter of the gap that just ended and the one
before it, so a stream resumed after a pause is measured by its tempo and
not by the pause; none before a second rise. */
struct StepMeter {
	int64_t at = -1, gap = -1;
	/** A rise on `frame`: the step it marks, or -1 where none is known. */
	int64_t mark(int64_t frame) {
		const int64_t since = at >= 0 && frame > at ? frame - at : -1;
		const int64_t step = since < 0 ? gap : gap < 0 ? since : std::min(since, gap);
		if (since >= 0)
			gap = since;
		at = frame;
		return step;
	}
};

/** A transient on a screen: how long a mark takes to fall from full to
nothing, a bar from ten volts or a ring's bloom from its brightest. A
sixth of a second, sixty volts a second down a Poly's bar: long enough for a
spike to be seen, the one fall every screen shares. */
const float SHOW_FALL_SECONDS = 1.f / 6.f;

/** A jack's blink: how long the light in an output's centre, and in the
plug of a cable from it, takes to fall from full to nothing, the same hold
(`Held`) over a shorter fall. A tenth of a second, which stays snappy, and a
straight fall rather than one that loses most of its light in the first
frame: a trigger falling between two frames would be drawn at anything from
full to a third, depending on where in the frame it fell, and the dim ones
missed. Straight, the first frame after a trigger reads it at two thirds or
more at thirty frames a second and at half or more at twenty. It is not a
screen's
`SHOW_FALL_SECONDS` because a jack lights for every trigger, a whole row of
them at once, and a sixth of a second on each would smear a fast pattern. */
const float JACK_FALL_SECONDS = 0.1f;

/** A screen's hold on a signal: it jumps to anything further from nought
than it stands and falls back by `SHOW_FALL_SECONDS` a full scale, so a slow
signal reads as itself with a little lag on the way back and a trigger
stands long enough to be seen. `see` takes every value the owner has between
two looks, a sample's or a wake's, so a spike between looks is caught rather
than stepped over; `look` is made on the owner's control period and returns
the mark, signed. Audio thread only: the owner stores the mark where the
screen reads it. */
struct Held {
	float mark = 0.f;   // what the screen shows, signed
	float caught = 0.f; // the furthest from nought seen since the last look, signed
	bool any = false;
	void see(float v) {
		if (!any || std::fabs(v) > std::fabs(caught)) {
			caught = v;
			any = true;
		}
	}
	/** `now` the value at the look, `dt` the seconds since the last one,
	`span` the full scale in the mark's own unit; `seconds` the fall from
	full scale to nothing, a screen's unless a jack's (`JACK_FALL_SECONDS`). */
	float look(float now, float dt, float span, float seconds = SHOW_FALL_SECONDS) {
		see(now);
		const float v = caught;
		any = false;
		const float fall = span * dt / seconds;
		// A mark past the full scale is past what any screen shows, so it
		// falls from the full scale: a voltage off the rails is held no
		// longer than one on them.
		const float from = std::min(std::fabs(mark), span);
		if (std::fabs(v) >= from - fall)
			mark = v; // further out, or within a step of it: taken as it is, sign and all
		else
			mark = std::copysign(from - fall, mark); // falling, keeping its sign until the level below is reached
		return mark;
	}
	void rest() {
		mark = caught = 0.f;
		any = false;
	}
	/** Whether a look at `now` would leave everything as it is, bit for bit:
	nothing seen since the last, and the mark standing on `now`, within the
	span, where a look takes `now` as it is. So an owner may skip the looks
	for as long as this holds and nothing is seen. Bits, not values: a nought
	of the other sign is another mark to a screen's packed word. */
	bool rests(float now, float span) const {
		return !any && std::fabs(now) <= span && std::memcmp(&mark, &now, sizeof now) == 0;
	}
};

/** A screen's hold on a signal that swings both ways, a bar of a Poly or a
Mix: a `Held` on each side of nought, the one above taking what the signal
has above it and the one below what it has below, so the screen draws the
span between the two marks. A signal on one side of nought is one plain
hold, the other standing at nought, so a CV, a gate or a trigger reads as
itself; a signal crossing nought slowly is followed through it, the side it
leaves falling over `SHOW_FALL_SECONDS` as any mark does; and one crossing
faster than a mark falls holds both, the span of its swing. There is no
rate where it changes: the two marks are the same rule at every speed. One
signed hold would keep whichever side had the bigger peak, so an audio wave
higher on one side than the other would stand still on that side and a wave
equal both ways flip between them at whatever phase a frame caught. */
struct HeldSpan {
	Held up, down;
	void see(float v) {
		up.see(std::max(v, 0.f));
		down.see(std::min(v, 0.f));
	}
	void look(float now, float dt, float span) {
		up.look(std::max(now, 0.f), dt, span);
		down.look(std::min(now, 0.f), dt, span);
	}
	/** The span packed in one word, for the screen: below nought in the
	low half, above it in the high, so a frame never reads one look's top
	over another's foot. */
	uint64_t packed() const {
		uint32_t lo, hi;
		std::memcpy(&lo, &down.mark, sizeof lo);
		std::memcpy(&hi, &up.mark, sizeof hi);
		return (uint64_t)hi << 32 | lo;
	}
	void rest() {
		up.rest();
		down.rest();
	}
	bool rests(float now, float span) const {
		return up.rests(std::max(now, 0.f), span) && down.rests(std::min(now, 0.f), span);
	}
};
/** A gatherer's bars, `N` spans held side by side: the same hold a bar as
`HeldSpan`, their fields laid in columns so a wake sees every bar's level
four at a time (`see`), which was two holds a bar, sixteen bars, at every
wake of a Poly or a Mix under a moving signal. The bars are always seen
together and looked at together, so they share the one word on whether
anything was seen since the last look. A look is `HeldSpan`'s own, a bar at a
time, on the control period. */
template <int N>
struct HeldSpans {
	static constexpr int LANES = (N + 3) / 4 * 4;
	alignas(16) float upMark[LANES] = {}, upCaught[LANES] = {};
	alignas(16) float downMark[LANES] = {}, downCaught[LANES] = {};
	bool any = false;
	/** Every bar's level, `level` holding `LANES` of them: `Held::see` on
	each side of each, the same comparisons in the same order, four bars to
	an instruction. The halves are `std::max(v, 0.f)` and `std::min(v, 0.f)`
	as the library writes them, so a nought keeps the sign it came with.
	The bars from `still` up to `stillEnd` are known to be +0: a four of
	them whole is a look's nought when nothing has been seen since the last
	look, and leaves its catch as it is otherwise (a nought is never further
	from nought than what was caught), so it is written or skipped, not
	compared. */
	void see(const float* level, int still = 0, int stillEnd = 0) {
		using rack::simd::float_4;
		for (int i = 0; i < LANES; i += 4) {
			if (i >= still && i + 4 <= stillEnd) {
				if (!any) {
					float_4(0.f).store(upCaught + i);
					float_4(0.f).store(downCaught + i);
				}
				continue;
			}
			const float_4 v = float_4::load(level + i);
			float_4 up = rack::simd::ifelse(v < 0.f, 0.f, v), down = rack::simd::ifelse(0.f < v, 0.f, v);
			if (any) {
				const float_4 wasUp = float_4::load(upCaught + i), wasDown = float_4::load(downCaught + i);
				up = rack::simd::ifelse(rack::simd::fabs(up) > rack::simd::fabs(wasUp), up, wasUp);
				down = rack::simd::ifelse(rack::simd::fabs(down) > rack::simd::fabs(wasDown), down, wasDown);
			}
			up.store(upCaught + i);
			down.store(downCaught + i);
		}
		any = true;
	}
	/** Bar `c` as a span of its own, for what is asked a bar at a time. */
	HeldSpan at(int c) const { return {{upMark[c], upCaught[c], any}, {downMark[c], downCaught[c], any}}; }
	/** The look, every bar at its level now (`HeldSpan::look`), after
	which nothing has been seen. */
	void look(const float* now, float dt, float span) {
		for (int c = 0; c < N; c++) {
			HeldSpan h = at(c);
			h.look(now[c], dt, span);
			upMark[c] = h.up.mark;
			downMark[c] = h.down.mark;
		}
		any = false;
	}
	uint64_t packed(int c) const { return at(c).packed(); }
	bool rests(int c, float now, float span) const { return at(c).rests(now, span); }
};
/** A `HeldSpan::packed` word unpacked: the foot, at or below nought, and
the top, at or above it. */
inline void unpackSpan(uint64_t w, float& foot, float& top) {
	const uint32_t lo = (uint32_t)w, hi = (uint32_t)(w >> 32);
	std::memcpy(&foot, &lo, sizeof foot);
	std::memcpy(&top, &hi, sizeof top);
}
/** The one mark of a span, the side further from nought, the bar as one
level: what a gatherer's bar is held against its jack by. */
inline float spanMark(float foot, float top) {
	return std::fabs(foot) > top ? foot : top;
}

/** A bloom, a mark with no level to it: struck at one and fallen to nothing
over `SHOW_FALL_SECONDS`, for a ring a trigger lands on. */
inline float bloomFall(float bloom, float dt) {
	return std::max(0.f, bloom - dt / SHOW_FALL_SECONDS);
}

} // namespace rig
