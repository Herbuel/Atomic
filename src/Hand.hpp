// Atomic, a VCV Rack plugin. Copyright (C) 2026 Jakub Ciupinski.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "GroundParts.hpp"
#include "Tips.hpp"
#include "Words.hpp"
#include "Cartridge.hpp" // a member following a Poly, taken over by a stroke (`takeOver`)
#include "NoteRows.hpp" // the caret's walk a text field's keys name (`Hand::caret`)
#ifdef ATOMIC_DEV
#include "JsonFile.hpp" // the mouse sensitivity (`mouseSensitivity`)
#endif

/** What a hand touches: the param widgets and their strokes, a gesture
made one undo, the modifier keys, the screens that are drags and buttons,
and the cable colours a widget reads in its step for its module. Part of
Parts.hpp. */

namespace rig {

/** The module behind a param widget, as its own type, or nullptr. */
template <typename T>
inline T* paramModule(ParamWidget* w) {
	engine::ParamQuantity* pq = w->getParamQuantity();
	return pq ? dynamic_cast<T*>(pq->module) : nullptr;
}

/** Every widget of class T in my run whose box the segment from rack point
`a` to rack point `b` crosses, both ends included, in no particular order. A
paint sweep asks it on every move for the cells the pointer passed since the
last one: Rack's drag-enter fires only on the widget under the pointer at each
event, so a brisk stroke down a roll or a bar of rings would skip the cells
between two events and never paint them. The segment is walked a pixel at a
time, which is exact enough for cells several pixels tall. */
template <typename T>
inline void cellsCrossed(Widget* self, math::Vec a, math::Vec b, std::vector<T*>& out) {
	ModuleWidget* mine = self->getAncestorOfType<ModuleWidget>();
	if (!mine || !mine->module)
		return;
	const std::vector<ModuleWidget*>* run = runOf(mine);
	if (!run)
		return;
	std::vector<T*> cells;
	std::function<void(Widget*)> gather = [&](Widget* w) {
		for (Widget* c : w->children) {
			if (T* t = dynamic_cast<T*>(c))
				cells.push_back(t);
			gather(c);
		}
	};
	const float lo = std::min(a.x, b.x) - 1.f, hi = std::max(a.x, b.x) + 1.f;
	for (ModuleWidget* mw : *run)
		if (!(hi < mw->box.pos.x || lo >= mw->box.getRight()))
			gather(mw);
	const math::Vec d = b.minus(a);
	const int steps = std::max(1, (int)std::ceil(std::max(std::fabs(d.x), std::fabs(d.y))));
	for (T* t : cells) {
		if (!t->visible)
			continue;
		const math::Vec at = t->getRelativeOffset(math::Vec(0.f, 0.f), APP->scene->rack);
		const math::Rect r(at, t->box.size);
		bool hit = false;
		for (int k = 0; k <= steps && !hit; k++)
			hit = r.contains(a.plus(d.mult((float)k / (float)steps)));
		if (hit)
			out.push_back(t);
	}
}

#include "Scheme.hpp"

#include "Gesture.hpp"

/** A widget laid on the panel the panel's whole width, `y` millimetres down
it and `h` tall, bound to `paramId`: how a module places a screen that is
its parameter. */
template <class T>
T* addScreen(ModuleWidget* w, Module* module, int paramId, float y, float h) {
	T* s = createParam<T>(mm2px(Vec(0.f, y)), module, paramId);
	s->box.size = mm2px(Vec(PANEL_W, h));
	w->addChild(s);
	return s;
}

/** The test rig's keys: shift, command and alt held down by the test
harness rather than by a hand. Nothing in the plugin ever sets them; the
harness does, around a scripted stroke, because the real answer comes from the
keyboard and a script has no keyboard. They are a seam rather than a mock:
the stroke they run is the stroke a hand runs, down to the same `setFromY`.
Only `Hand` reads them. */
inline bool& heldShift() {
	static bool held = false;
	return held;
}
inline bool& heldCommand() {
	static bool held = false;
	return held;
}
inline bool& heldAlt() {
	static bool held = false;
	return held;
}

/** The one reader of the keyboard: a handler asks whether a gesture's keys are held, and can ask no
other way, so a modifier read without a declared `Gesture` (Words.hpp), and
so without its words on the bracket, does not compile, and nothing else in
the plugin reads the keys. Command is Rack's control key,
command on a Mac and control on Windows and Linux, the key Rack itself uses
for its fine drag; alt is Rack's own for panning the rack, and a stroke with
it held never reaches a module.

`held`, the gesture's keys and no others, now (the rig's keys count as
held whatever else is); `among`, the gesture's keys now, others allowed, so
a shift-drag is still one with command added; `in` and `within`, the same
two of an event's own keys, for a press; `caret`, a text field's caret
keys; `readout`, a value finer than its
screen shows, said on the bracket during a fine stroke, or one a part shows
not at all, a lamp's time, during any stroke of it. */
struct Hand {
	/** The precision readout: what a
	fine stroke has made, more exactly than its screen can say, or what a
	stroke of a lamp has made, which its face does not say at all
	(`EdgeLampParam::say`), set by the widget being dragged as it moves and shown first on the bracket's hint line
	only while that widget is still the one dragged (`hintFrame`, Bracket.hpp).
	A value, so it never enters a `Hinted` or a tooltip. Empty says nothing,
	which a stroke sets when its fine keys are let go. */
	struct Readout {
		const Widget* by = nullptr;
		std::string text;
	};
	static Readout& readoutNow() {
		static Readout r;
		return r;
	}
	static void readout(const Widget* by, const std::string& text) {
		Readout& r = readoutNow();
		r.by = by;
		if (r.text != text)
			r.text = text;
	}
	static bool held(const Gesture& g) {
		switch (g.mod) {
			case Mod::None: return !shift() && !command() && !alt() && now() == 0;
			case Mod::Shift: return heldShift() || now() == GLFW_MOD_SHIFT;
			case Mod::Command: return heldCommand() || now() == RACK_MOD_CTRL;
			default: return among(g);
		}
	}
	static bool among(const Gesture& g) {
		switch (g.mod) {
			case Mod::None: return true;
			case Mod::Shift: return shift();
			case Mod::Command: return command();
			case Mod::ShiftCommand: return shift() && command();
		}
		return false;
	}
	static bool in(const Gesture& g, int mods) {
		return (mods & RACK_MOD_MASK) == chord(g);
	}
	/** The chord of a key's gesture with shift let through, as Cmd+D on the
	bracket duplicates with shift held or not, shift adding the cables. */
	static bool loose(const Gesture& g, int mods) {
		return ((mods & RACK_MOD_MASK) & ~GLFW_MOD_SHIFT) == (chord(g) & ~GLFW_MOD_SHIFT);
	}
	static bool within(const Gesture& g, int mods) {
		return ((mods & RACK_MOD_MASK) & chord(g)) == chord(g);
	}
	/** A key that walks a text field's caret over its drawn rows, as `m`,
	or false for the field's own keys: up and down, home and end, and on a
	Mac command with left or right, as Rack has them, to a row's ends;
	`stretch` is shift held with it, which stretches the selection. */
	static bool caret(const Widget::SelectKeyEvent& e, note::Move& m, bool& stretch) {
		struct K {
			int key, mods;
			note::Move m;
		};
		const K keys[] = {
		    {GLFW_KEY_UP, 0, note::UP},
		    {GLFW_KEY_DOWN, 0, note::DOWN},
		    {GLFW_KEY_HOME, 0, note::HOME},
		    {GLFW_KEY_END, 0, note::END},
#if defined ARCH_MAC
		    {GLFW_KEY_LEFT, RACK_MOD_CTRL, note::HOME},
		    {GLFW_KEY_RIGHT, RACK_MOD_CTRL, note::END},
#endif
		};
		for (const K& k : keys)
			for (const bool shift : {false, true})
				if (e.isKeyCommand(k.key, k.mods | (shift ? GLFW_MOD_SHIFT : 0))) {
					m = k.m;
					stretch = shift;
					return true;
				}
		return false;
	}

  private:
	static int now() { return APP->window ? APP->window->getMods() & RACK_MOD_MASK : 0; }
	static bool shift() { return heldShift() || (now() & GLFW_MOD_SHIFT); }
	static bool command() { return heldCommand() || (now() & RACK_MOD_CTRL); }
	static bool alt() { return heldAlt() || (now() & GLFW_MOD_ALT); }
	static int chord(const Gesture& g) {
		switch (g.mod) {
			case Mod::Shift: return GLFW_MOD_SHIFT;
			case Mod::Command: return RACK_MOD_CTRL;
			case Mod::ShiftCommand: return GLFW_MOD_SHIFT | RACK_MOD_CTRL;
			default: return 0;
		}
	}
};

/** A widget that says gestures without being a param, or says other ones
than its param's: a Trg's black between its rings. The hint line asks the
widget under the pointer (`hintedOf`) before it climbs to a param. */
struct HintSource {
	virtual const Hinted* hinted() = 0;
	/** The module the gestures are said for, where the source stands outside
	it, as the swap menu stands over a module from the rack; none for one
	inside its module's panel, which the line finds by climbing. */
	virtual ModuleWidget* hintsFor() { return nullptr; }
	virtual ~HintSource() {}
};
/** The gestures the widget `w` says, climbing from it: the first
`HintSource` or param with a hinted quantity; `at` the widget that said
them. Null where nothing on the way says any. */
inline const Hinted* hintedOf(Widget* w, Widget*& at) {
	for (; w; w = w->parent) {
		if (HintSource* s = dynamic_cast<HintSource*>(w)) {
			at = w;
			return s->hinted();
		}
		if (ParamWidget* pw = dynamic_cast<ParamWidget*>(w)) {
			at = w;
			return dynamic_cast<const Hinted*>(pw->getParamQuantity());
		}
	}
	return nullptr;
}

/** Mouse pixels per step of a screen dragged, the same on every screen, at
Rack's own knob sensitivity (`strokeDelta` follows the user's setting). */
const float PX_PER_STEP = 4.f;
/** And per rung of a rate, the same on every rate screen: a Clock's division,
a Seq's rate. */
const float PX_PER_RUNG = 3.f;
/** And per step of a Seq's playhead dragged. */
const float PX_PER_POS = 4.f;
/** A pie's own factor on a hand's speed (`Stroke::strokeGain`), a gate pie's
and a rate's alike: a pie is a small mark crossed by a long range, and at a
screen's pace it reads slow beside every other part. */
const float PIE_STROKE_GAIN = 4.f;
/** How far a click may wobble and still be a click, in mouse pixels. */
const float CLICK_SLOP = 3.f;

// A drag on an Atomic widget locks and hides the pointer as Rack's own knobs
// do, with no setting: a pointer left shown under the hand stopped short at
// the window's edge and moved where no other control moves it. The keys a
// choice of it was once kept under in Atomic.json, `dragShowsPointer` and
// `mouseShowPointer`, are left there unread.

/** Whether a hand's moves are counted exactly as they are handed over, in
the units the screens were tuned in, with no UI scale and no sensitivity:
the scripted hand of the harness, whose scenarios write their drags in
those units, so a run reads the same on every display and at every
setting. A dev build run by harness/studio.sh or check.sh, which export
JCRACK_HARNESS_REPO into Rack's environment, and nothing else. */
inline bool strokeAsGiven() {
#ifdef ATOMIC_DEV
	static const bool b = [] {
		const char* r = std::getenv("JCRACK_HARNESS_REPO");
		return r && *r;
	}();
	return b;
#else
	return false;
#endif
}

/** The user's mouse sensitivity for every screen, a factor on a hand's
stroke over the speeds the screens were tuned at relative to each other
(1, the default), plugin-wide and kept in Atomic.json under
`screenSensitivity`, in Atomic Global Settings. A wheel's notch is no distance and
keeps its one unit. At 1 a hand counts `MOUSE_BASE` of the pointer's travel
on the monitor: the screens' pixels a unit were tuned with Rack's UI scale
in the travel, and with it taken out (`Stroke::strokeScale`) a quarter of
the travel is the default speed, set by hand on a Mac and a Windows mouse
alike; half was the first default and read too fast. */
const float MOUSE_SENSITIVITY_LO = 0.25f, MOUSE_SENSITIVITY_HI = 4.f;
const float MOUSE_BASE = 0.25f;
inline float& mouseSensitivity() {
	static float s = 1.f;
	static bool read = false;
	if (!read) {
		read = true;
		if (json_t* j = loadSetting("screenSensitivity")) {
			if (json_is_number(j))
				s = math::clamp((float)json_number_value(j), MOUSE_SENSITIVITY_LO, MOUSE_SENSITIVITY_HI);
			json_decref(j);
		}
	}
	return s;
}
// mouseSensitivity was the same factor over the travel itself, in a dev
// build alone, before `MOUSE_BASE`.
inline void saveMouseSensitivity() { saveSetting("screenSensitivity", json_real(mouseSensitivity()), {"mouseSensitivity"}); }

/** A stroke's travel read the way a locked cursor gives it: what every drag
on a screen counts its pixels with, a `VerticalDragParam` and a Trg's ring
count alike. */
struct Stroke {
	double strokeFrom = 0.0; // when the stroke began, for `strokeDelta`
	int strokeMoves = 0;
	float strokeTravel = 0.f; // pixels the pointer has travelled this stroke, either way
	Vec strokeLeap;           // the one false move a locked cursor can put early in a stroke: see `strokeDelta`
	bool strokeByHand = true; // a hand's stroke, or a wheel's, whose notches are no hand's moves
	float strokeGain = 1.f;   // the part's own factor on a hand's speed, a pie's (`PIE_STROKE_GAIN`)
	/** The part's finer stroke, a pie's shift-drag: while it is held the
	gain falls away and the hand moves at every part's own speed, the finer
	steps being slow enough of themselves. */
	const Gesture* gainOff = nullptr;
	/** Marks the start of a stroke, for `strokeDelta`: a hand's, or the
	wheel's (`VerticalDragParam::onHoverScroll`), which has no cursor to warp
	and no speed, a notch being one unit whatever the hand did. */
	void strokeBegins(bool hand = true) {
		strokeFrom = system::getTime();
		strokeMoves = 0;
		strokeTravel = 0.f;
		strokeByHand = hand;
		// Where the press stood from the window's middle, in the units a move
		// is read in: the false move is this distance, whole.
		strokeLeap = Vec();
		if (hand && APP->window && APP->scene) {
			const float ratio = APP->window->windowRatio > 0.f ? APP->window->pixelRatio / APP->window->windowRatio : 1.f;
			strokeLeap = APP->scene->getMousePos().minus(APP->window->getSize().div(2.f * ratio));
		}
	}
	/** The factor on a hand's move, the UI scale taken back out and the
	user's mouse sensitivity and the part's own gain on it (`strokeDelta`);
	one for a wheel's notch and for the harness's scripted hand. */
	float strokeScale() const {
		if (!strokeByHand || strokeAsGiven())
			return 1.f;
		float s = MOUSE_BASE * mouseSensitivity() * (gainOff && Hand::among(*gainOff) ? 1.f : strokeGain);
		if (APP->window && APP->window->windowRatio > 0.f)
			s *= APP->window->pixelRatio / APP->window->windowRatio;
		return s;
	}
	/** Whether a hand's stroke holds the pointer, locked and hidden, as
	Rack's own knobs do: in Rack's linear knob mode, where they lock it too.
	Every stroke on a screen asks here, at its start and its end alike, so a
	lock is always undone. */
	static bool pointerLocks() { return settings::knobMode <= settings::KNOB_MODE_LINEAR; }
	/** The pointer's travel this move, with the one spurious leap a locked
	cursor on a Mac can put at the start of a stroke taken out. Rack hides the
	cursor and warps it to the window's centre when a drag begins, and reads
	each frame's travel as the distance from there; a first reading taken
	before the warp has landed is the distance from the press to the centre,
	hundreds of pixels, which a screen at six pixels a step turns into a jump
	to the end of its range, where a knob at a thousandth of its range a pixel
	barely moves. Rack's own Window.cpp has been patched for it several times. So the
	first move of a stroke, and only the first, is dropped when it is over a
	hundred pixels, which no hand makes in the frame after a press; a tighter
	rule, any move over twenty-four pixels in the first quarter second, lost a
	brisk flick's whole start and turned a drag on a Clock's division into a
	click. A dropped move is written to Rack's log, which is how the cause
	gets confirmed.

	A hand's move is then counted as the pointer travelled on the monitor:
	Rack hands a move over divided by its UI scale (its pixel ratio over the
	window's), which `strokeScale` takes back out, so the same hand gives the
	same value at any UI scale, on any system, the rack's zoom left out as
	stock knobs leave it; then times the user's mouse sensitivity and Rack's
	knob sensitivity. A wheel's notch is none of this, nor a dropped move. */
	float strokeDelta(const widget::Widget::DragMoveEvent& e) {
		// Rack's knob sensitivity, which its own knobs follow, as a factor on
		// its default: a user who has made knobs faster finds screens faster
		// too. The click's wobble is measured unscaled (`strokeRaw`).
		const float speed = settings::knobLinearSensitivity > 0.f ? settings::knobLinearSensitivity / 0.001f : 1.f;
		return strokeRaw(e) * speed * strokeScale();
	}
	/** The same move as Rack handed it over, a leap dropped and the stroke's
	travel counted, with no scale and no sensitivity: for a stroke that
	follows the hand on the panel itself, a TRG's ring sizing, where the
	pointer's place is the value. */
	float strokeRaw(const widget::Widget::DragMoveEvent& e) {
		const double now = system::getTime(), since = now - strokeFrom;
		const float dy = e.mouseDelta.y;
		// And whatever move of the first few is that very distance, from the
		// press to the window's middle, which is what the cursor reads before
		// Rack's warp has landed, and can be read on the second move as well
		// as the first, and at any size: a stroke on a rate took one now and
		// then to a far value at its start. A hand's move matching it to a
		// few pixels at the start of a stroke is not a thing a hand does.
		const bool warp = strokeMoves < 4 && strokeLeap.norm() > 12.f && e.mouseDelta.minus(strokeLeap).norm() < 4.f;
		const bool leap = warp || (strokeMoves == 0 && std::max(std::fabs(dy), std::fabs(e.mouseDelta.x)) > 100.f);
		if (leap)
			INFO("Atomic stroke: a first move of %.1f,%.1f dropped (%s, move %d, the press %.1f,%.1f from the middle), %.3fs in",
			     e.mouseDelta.x, dy, warp ? "the warp" : "over a hundred", strokeMoves, strokeLeap.x, strokeLeap.y, since);
		// And a large move early in a stroke that was kept, which is the
		// other half of the evidence: a screen that now and then jumps to a
		// far value at a stroke's start (seen once, not
		// reproduced) either shows a warp here that neither test knew, or a
		// hand.
		else if (strokeMoves < 4 && std::max(std::fabs(dy), std::fabs(e.mouseDelta.x)) > 24.f)
			INFO("Atomic stroke: an early move of %.1f,%.1f kept (move %d, the press %.1f,%.1f from the middle), %.3fs in",
			     e.mouseDelta.x, dy, strokeMoves, strokeLeap.x, strokeLeap.y, since);
		strokeMoves++;
		if (!leap)
			strokeTravel += std::fabs(dy);
		return leap ? 0.f : dy;
	}
	/** Whether the stroke has become a drag: the pointer has travelled more
	than a click's wobble, so a trackpad click that slides a pixel is a click
	and not a drag of no steps, and on a Seq's step a click, which is a reset,
	never becomes a jump to the step already playing. */
	bool strayed() const { return strokeTravel > CLICK_SLOP; }
};

/** `steps` lines of a grid of `unit` on from `n`, up for a positive count:
the first the next line past `n` that way, so a value off the grid lands on
it and never jumps one, and held at the last line within lo..hi, never moving
back past `n`, where the end itself is off the grid (a transpose to +99 by
twelves stops at +96). With a unit of one it is `n` plus the steps, held at
the ends. Integers throughout, by floor division. */
inline int gridStep(int n, int unit, int steps, int lo, int hi) {
	if (steps == 0 || unit <= 0)
		return n;
	const int top = math::eucDiv(hi, unit) * unit, foot = -math::eucDiv(-lo, unit) * unit;
	if (steps > 0)
		return std::min((math::eucDiv(n, unit) + steps) * unit, std::max(n, top));
	return std::max((-math::eucDiv(-n, unit) + steps) * unit, std::min(n, foot));
}

/** A double click's reset, kept from the hand that made it. Rack delivers a
double click after its second press has begun a stroke, and a hand never lets
go without a pixel's tremor, so a screen that went on following that stroke
would undo the reset it had just been given: a fader's level following the
pointer, or a screen that steps by the pixel, a Mix's row or a Clock's
frequency. The stroke that carried a double click is spent and moves
nothing more; a press begins a fresh one. Every screen with a double-click
reset keeps it, the faders (`LevelParam`) and the stepping screens
(`VerticalDragParam`) alike, each passing its moves through `moveUnlessSpent`
and saying in `strokeMove` what a move does. */
struct ResetSpends {
	bool spent = false;
	virtual ~ResetSpends() {}
	virtual void strokeMove(const widget::Widget::DragMoveEvent& e) = 0;
	void moveUnlessSpent(const widget::Widget::DragMoveEvent& e) {
		if (!spent)
			strokeMove(e);
	}
};

/** A parameter set by dragging up and down, `pxPerUnit` mouse pixels per
unit, the way Rack's knobs drag: the cursor is held still in the knob modes
that ask for it, and the change is recorded for undo. A unit is one of the
param by default; `unit()` says otherwise, a hundredth of a cycle say, and the
value is snapped to it. A click on a value changes nothing and a double click
puts it back to its default, one undo, the rule of VCV's own knobs:
`resetToDefault` says what the default is where a screen has more to it than
its param. */
struct VerticalDragParam : ParamWidget, Stroke, ResetSpends {
	float pxPerUnit = PX_PER_STEP;
	float startValue = 0.f;
	float dragAccum = 0.f;
	bool moved = false;

	virtual void onDragActive(bool active) {}
	/** Whether the value moves nothing now, or is not the hand's to move: a
	rate with nothing reaching its module to be paced, a Clock's tempo while a
	cable sets it. Then the screen takes no stroke and no reset, since a value
	that does nothing is not set blind (a Seq
	with no clock, its rate dimmed, does not turn it under a drag), and a screen
	draws itself as it says it is. Asked only with a module behind it. */
	virtual bool idle() { return false; }
	/** Marks the start of a stroke, a hand's or the wheel's, for `strokeDelta`. */
	void strokeBegins(bool hand = true) {
		Stroke::strokeBegins(hand);
		spent = false;
	}
	/** The whole steps the travel in the accumulator has crossed, taken out
	of it: the nearest whole, so a stroke from rest crosses to the next value
	at half a unit's travel and to each after it at a whole one, the same up
	and down, and turning back crosses back where it crossed; truncated, the
	first step would wait a whole unit, which on a rate's screen or a
	divider's count feels like a drag that will not start. What is left stays
	within half a unit either way, and an end (`landStep`) empties it, so a
	stroke past an end turns back at half a unit as well. An idle screen
	takes no step at all (`idle`). */
	float stepsTaken() {
		if (module && idle()) {
			dragAccum = 0.f;
			return 0.f;
		}
		if (pxPerUnit <= 0.f)
			return 0.f;
		const float took = std::round(dragAccum / pxPerUnit);
		dragAccum -= took * pxPerUnit;
		return took;
	}
	virtual float unit() { return 1.f; }
	/** The values the screen can show, which a stroke never leaves: the
	param's own range, unless the screen says less. A Seq's step picks one of
	the four CVs it walks from a param that holds ninety-nine, and a stroke up
	past the fourth would go on stepping where nobody could see it, so turning
	back would take as many steps again before the number moved. A stroke
	steps from what is shown, never from what is held. */
	virtual void span(engine::ParamQuantity* pq, float& lo, float& hi) {
		lo = pq->getMinValue();
		hi = pq->getMaxValue();
	}
	/** One step of a stroke landed: the value set, kept inside `span`, and
	at an end the pixels left over dropped, so a stroke past an end takes
	hold again where it stands and turning back moves the value at the first
	half unit's worth of travel (`stepsTaken`). */
	void landStep(engine::ParamQuantity* pq, float v, float lo, float hi) {
		const float to = clamp(v, lo, hi);
		if (to == lo || to == hi)
			dragAccum = 0.f;
		pq->setValue(to);
	}
	/** The value back to its default: the param's own, as a stock knob's
	double click has it. A screen whose default is more than one param says
	so here (a Seq's step screen, whose double click is a restart while
	it is driven, does). */
	virtual void resetToDefault(engine::ParamQuantity* pq) { pq->setValue(pq->getDefaultValue()); }
	/** A double click is the reset, and the one place a value is set back.
	Rack delivers it after the second press has begun its stroke, so the
	stroke's end records it, one undo from where the value stood, and Rack's
	own reset, which would push an undo of its own beside the stroke's, never
	runs. A single click changes nothing. */
	void onDoubleClick(const DoubleClickEvent& e) override {
		e.consume(this);
		engine::ParamQuantity* pq = getParamQuantity();
		if (!pq || (module && idle()))
			return;
		spent = true;
		resetToDefault(pq);
	}

	/** A hand's stroke in Rack's linear knob mode holds the pointer, unless
	a dev build's Show pointer leaves it free; the same answer at the
	stroke's start and end, so a lock is always undone. */
	bool locksPointer() const {
		return !wheeling && pointerLocks();
	}
	void onDragStart(const DragStartEvent& e) override {
		if (e.button != GLFW_MOUSE_BUTTON_LEFT)
			return;
		engine::ParamQuantity* pq = getParamQuantity();
		startValue = pq ? pq->getValue() : 0.f;
		dragAccum = 0.f;
		moved = false;
		strokeBegins(!wheeling);
		if (locksPointer())
			APP->window->cursorLock();
		onDragActive(true);
		ParamWidget::onDragStart(e);
	}
	/** A move of a stroke, which a screen with a stroke of its own says in
	`strokeMove`; a stroke spent on a double click's reset (`ResetSpends`)
	never reaches it, whatever the screen. */
	void onDragMove(const DragMoveEvent& e) final { moveUnlessSpent(e); }
	/** The stroke moves the value, it does not place it: every time the
	pointer's travel crosses a unit's worth of pixels (the first at half of
	one, `stepsTaken`) the value takes one step of whatever the unit is at
	that moment, and the pixels left over stay in the accumulator. So a unit
	that changes mid-stroke (a shift held down, a hundred where a one was)
	carries on from where the number stands instead of recomputing it from
	where the stroke began, which would make one screen hold two numbers at
	once and jump between them. A step lands on the grid of the unit it was
	taken in: a unit that is a count steps by `gridStep`, so a shifted
	transpose stepping by sevens goes from 4 to 7 and letting shift go
	carries on from 7 by ones, and a fraction rounds to its own grid. */
	void strokeMove(const DragMoveEvent& e) override {
		if (e.button != GLFW_MOUSE_BUTTON_LEFT)
			return;
		engine::ParamQuantity* pq = getParamQuantity();
		if (!pq)
			return;
		const float dy = strokeDelta(e);
		moved = moved || strayed();
		dragAccum += dy;
		const float u = unit();
		if (u <= 0.f || pxPerUnit <= 0.f)
			return;
		const float took = stepsTaken();
		if (took == 0.f)
			return;
		float lo, hi;
		span(pq, lo, hi);
		const float from = clamp(pq->getValue(), lo, hi);
		const int whole = wholeOf(u);
		if ((float)whole == u) {
			// A unit that is a count steps as integers, exact where the
			// thing is exact, so a value off the unit's grid, a
			// transpose of 4 under a shift stepping by sevens, lands on the
			// next line of it, 7, and never skips one.
			landStep(pq, (float)gridStep(wholeOf(from), whole, -(int)took, (int)std::ceil(lo), (int)std::floor(hi)), lo, hi);
			return;
		}
		landStep(pq, std::round((from - took * u) / u) * u, lo, hi);
	}
	void onDragEnd(const DragEndEvent& e) override {
		if (e.button != GLFW_MOUSE_BUTTON_LEFT)
			return;
		if (locksPointer())
			APP->window->cursorUnlock();
		onDragActive(false);
		// A double click's reset is recorded here, and so is whatever a
		// click's wobble nudged on a screen that moves by the pixel, like any
		// change.
		recordStroke();
		ParamWidget::onDragEnd(e);
	}
	/** The stroke's one step of undo, from where the value stood at its
	press: a screen that changes more than its param in a stroke (a rate's
	mode, `RateScreen`) says so here. */
	virtual void recordStroke() { recordParamChange(this, startValue); }

	/** The scroll wheel, under Rack's own "Scroll wheel knob control"
	setting and only under it, as Rack's knobs take it: the wheel is a
	stroke, the same press, moves and release a drag on the screen is, so
	every screen steps by its own ladder, its keys held as a drag holds them,
	and an end keeps no travel (`landStep`). A notch is one step at Rack's
	default scroll sensitivity, whatever the knobs' drag speed, up the wheel
	up the value. The stroke opens at the first notch and is closed, one
	undo, when the pointer leaves the screen or presses it, where a stock
	knob records its wheel. A screen whose press is more than the start of
	a stroke says no in `wheelTakes`, and the wheel scrolls the rack. */
	bool wheeling = false;
	virtual bool wheelTakes() { return true; }
	void onHoverScroll(const HoverScrollEvent& e) override {
		if (!settings::knobScroll || !getParamQuantity() || (module && idle()) || APP->scene->rackScroll->isScrolling() ||
		    (!wheeling && !wheelTakes())) {
			ParamWidget::onHoverScroll(e);
			return;
		}
		e.consume(this);
		if (!wheeling) {
			ButtonEvent press;
			press.pos = e.pos;
			press.button = GLFW_MOUSE_BUTTON_LEFT;
			press.action = GLFW_PRESS;
			press.mods = 0;
			onButton(press);
			wheeling = true;
			DragStartEvent start;
			start.button = GLFW_MOUSE_BUTTON_LEFT;
			onDragStart(start);
		}
#if defined ARCH_MAC
		const float notch = 10.f; // Rack's scroll delta for one notch (Window.cpp)
#else
		const float notch = 50.f;
#endif
		const float drag = settings::knobLinearSensitivity > 0.f ? settings::knobLinearSensitivity / 0.001f : 1.f;
		const float wheel = settings::knobScrollSensitivity / 0.001f;
		DragMoveEvent move;
		move.button = GLFW_MOUSE_BUTTON_LEFT;
		move.mouseDelta = Vec(0.f, -e.scrollDelta.y / notch * pxPerUnit * wheel / drag);
		onDragMove(move);
		// A wheel is never a click.
		moved = true;
	}
	/** The wheel's stroke closed: one undo for all its notches. */
	void wheelEnds() {
		if (!wheeling)
			return;
		DragEndEvent end;
		end.button = GLFW_MOUSE_BUTTON_LEFT;
		onDragEnd(end);
		wheeling = false;
	}
	void onLeave(const LeaveEvent& e) override {
		wheelEnds();
		ParamWidget::onLeave(e);
	}
	void onButton(const ButtonEvent& e) override {
		if (wheeling)
			wheelEnds();
		ParamWidget::onButton(e);
	}
};

#include "Screens.hpp"

/** Command held is the finest setting: a stroke at a fiftieth of the pace. */
const float FINE_PACE = 50.f;

/** A lamp on the edge of a block, a diode: a half round of the block's ink
standing out of its left or right edge with a lamp in it (`EdgeTab`,
drawn by the panel in the block's outline, and `paintEdgeLamp`), lit in `colorOf` while `onParam` is on
and dim while off, with no word on the panel; its tooltip names it. Two
kinds, one part: the slew lamp and BLEP's and Oversampling's diodes are the
same element.

A lamp that drags (`clicked` empty) is a value and its switch: the slew at
a Seq's OUT. Its stroke runs along a scale whose bottom is off, one step
below the value's lowest: up from off lights it at the bottom, down past
the bottom puts it out there. A plain stroke steps the value's whole
numbers, a rung at a rate's pace, and from between two lands on the next
whole one the way it goes; a command stroke moves it by a fiftieth of one
at the same pace (`FINE_PACE`), anywhere on the scale, and lands on that
grid, a count of fiftieths, so a whole one stays whole. A stroke past
either end keeps no travel: it turns back at the first half step. A press
that does not stray past a click's wobble moves nothing; shift and a click
turns the switch over, the value kept, so a second gives it back; a double
click is the default, which is off, the switch put out and the value kept
for a shift-click to light again, so the default says honestly that there
is no slew; each is one undo.

A lamp that is a switch alone says what a press does in `clicked`, handed
whether command and shift are held, and is no stroke: BLEP's and
Oversampling's either side of OUT, whose gestures reach the other diode and
the other Seqs of the rig, the bracket's to make (`setAlongRun`, Bracket.hpp).

A lamp with no switch (`onParam` none, `clicked` empty) is a value alone, a
gate pie over a pulse jack (`addGatePie`, Bracket.hpp): lit while above
nought, its rim the value, a plain stroke stepping its whole counts as any
screen's does, and `tenths` held stepping by `tenthsBy` on their grid, the
ends keeping no travel (`VerticalDragParam::strokeMove`); a double click is
its default, or where it stands there already, `fromDefault`. It hands
every value a stroke lands on, and a double click's
reset, to `gang`, the same value on the touching modules, in the stroke's
one undo, while `ganging` says so: with `gangBy` held, or with `aloneBy`
not held, the touching modules being the rule and `aloneBy` the exception.

`shown` says whether it means anything where its module stands, and it is
not there while it does not, so a hand never meets a control that moves
nothing; with no module, in the browser, the one shown there is, dim. */
const float EDGE_LAMP_BOX = 3.f;  // mm, what a hand takes hold of, centred on the edge
const float EDGE_LAMP_R = 0.6f;   // mm, the lamp in it
struct EdgeLampParam : Hovered<VerticalDragParam>, DarkFace {
	int onParam = -1;
	std::function<bool()> shown;
	std::function<NVGcolor()> colorOf = []() { return SCHEME_YELLOW; };
	/** How much of its rim the lamp's value fills, nought to one
	(`SLEW_HALO`, Look.hpp); none, nothing. */
	std::function<float()> fillOf;
	/** A switch alone: what a press does, by the keys held (`command`,
	`shift`); empty, the lamp drags. */
	std::function<void(bool command, bool shift)> clicked;
	/** The gestures the owner declared for it (Words.hpp): a switch alone's
	`one` and `row`, the keys `clicked` is handed; a stroke's `toggle`, the
	click that puts it out and back, and `fine`, its finer stroke. A lamp
	given none takes none. */
	const Gesture* one = nullptr;
	const Gesture* row = nullptr;
	const Gesture* toggle = nullptr;
	const Gesture* fine = nullptr;
	const Gesture* tenths = nullptr;
	int tenthsBy = 1;
	const Gesture* gangBy = nullptr;
	const Gesture* aloneBy = nullptr;
	std::function<void(GestureChanges&, float)> gang;
	/** A value alone's double click where it already stands at its default:
	where it goes instead, a count (a gate pie's half step), so a second
	double click toggles between the two; none (-1), the default again. */
	int fromDefault = -1;
	/** Whether this stroke or reset reaches the touching modules (above). */
	bool ganging() const {
		if (!gang || !module)
			return false;
		return aloneBy ? !Hand::among(*aloneBy) : gangBy && Hand::held(*gangBy);
	}
	bool inBrowser = true;  // shown with no module, in the browser
	/** A lamp that is one choice with others: `inForce` says whether its
	switch acts where it stands, lit only while it does (none, always);
	`putsOut`, the switches of its module that its lighting puts out, in
	the same undo. */
	std::function<bool()> inForce;
	std::vector<int> putsOut;
	bool toggled = false;   // this press was a click that is no stroke
	GestureChanges own;
	EdgeLampParam() {
		pxPerUnit = PX_PER_RUNG;
		box.size = mm2px(Vec(EDGE_LAMP_BOX, EDGE_LAMP_BOX));
	}
	/** A switch and its value at once: the wheel scrolls past it. */
	bool wheelTakes() override { return false; }
	/** A value alone (above). */
	bool valueAlone() const { return onParam < 0 && !clicked; }
	bool lit() {
		if (valueAlone())
			return module && module->params[paramId].getValue() > 0.f;
		return module && onParam >= 0 && module->params[onParam].getValue() > 0.5f && (!inForce || inForce());
	}
	float unit() override {
		// `among`, not `held`: shift with command, this step alone by tenths.
		return valueAlone() && tenths && Hand::among(*tenths) ? (float)tenthsBy : 1.f;
	}
	/** The switch to `on`, noted first so the gesture's one undo puts it
	back with the value. */
	void turn(bool on) {
		if (!module || onParam < 0)
			return;
		own.note(module, onParam);
		module->paramQuantities[onParam]->setValue(on ? 1.f : 0.f);
		if (on)
			for (int id : putsOut)
				if (id >= 0 && id < (int)module->params.size() && module->paramQuantities[id]) {
					own.note(module, id);
					module->paramQuantities[id]->setValue(0.f);
				}
	}
	void step() override {
		visible = module ? !shown || shown() : inBrowser;
		foldTypedSwitch(this);
		VerticalDragParam::step();
	}
	void onButton(const ButtonEvent& e) override {
		if (e.button == GLFW_MOUSE_BUTTON_LEFT && e.action == GLFW_PRESS) {
			toggled = false;
			if (clicked && module) {
				clicked(one && Hand::within(*one, e.mods), row && Hand::within(*row, e.mods));
				toggled = true;
				e.consume(this);
				return;
			}
			if (toggle && Hand::in(*toggle, e.mods) && module && onParam >= 0) {
				own.was.clear();
				turn(!lit());
				engine::ParamQuantity* pq = getParamQuantity();
				own.push((lit() ? "turn on " : "turn off ") + (pq ? pq->getLabel() : std::string()));
				toggled = true;
				e.consume(this);
				return;
			}
		}
		VerticalDragParam::onButton(e);
	}
	/** A switch alone has no double click of its own: each press was a
	click. */
	void onDoubleClick(const DoubleClickEvent& e) override {
		if (clicked) {
			e.consume(this);
			return;
		}
		VerticalDragParam::onDoubleClick(e);
	}
	void onDragStart(const DragStartEvent& e) override {
		if (toggled)
			return;
		own.was.clear();
		VerticalDragParam::onDragStart(e);
		// The stroke's one undo is the value and the switch together.
		if (module && e.button == GLFW_MOUSE_BUTTON_LEFT) {
			own.noteAt(this, startValue);
			if (onParam >= 0)
				own.note(module, onParam);
			say();
		}
	}
	/** A stroke's value on the bracket, first on its hint line, while the
	lamp is dragged: its face shows only on or off and a rim, so this is the
	one place a time just set is read, a player's tooltips being theirs to
	switch off. Named, so
	the line says what is set: "Slew: 2 ms", "Slew: Off". */
	void say() {
		engine::ParamQuantity* pq = getParamQuantity();
		if (pq && (onParam >= 0 || valueAlone()))
			Hand::readout(this, pq->getLabel() + ": " + pq->getDisplayValueString());
	}
	void onDragEnd(const DragEndEvent& e) override {
		if (toggled)
			return;
		VerticalDragParam::onDragEnd(e);
	}
	/** The stroke along the scale whose bottom is off (above): where the
	lamp stands on it, `at`, off being a step below `lo` of whichever size
	the stroke steps by, and the place it goes to `took` steps on, the
	whole numbers plain or the fiftieths under command. */
	void strokeMove(const DragMoveEvent& e) override {
		if (toggled || e.button != GLFW_MOUSE_BUTTON_LEFT)
			return;
		if (valueAlone()) {
			VerticalDragParam::strokeMove(e);
			if (moved && ganging())
				gang(own, module->params[paramId].getValue());
			say();
			return;
		}
		strokeStep(e);
		say();
	}
	void strokeStep(const DragMoveEvent& e) {
		engine::ParamQuantity* pq = getParamQuantity();
		if (!pq || !module || onParam < 0)
			return;
		dragAccum += strokeDelta(e);
		moved = moved || strayed();
		if (!strayed())
			return;
		const float took = stepsTaken();
		if (took == 0.f)
			return;
		float lo, hi;
		span(pq, lo, hi);
		const bool fineHeld = this->fine && Hand::among(*this->fine);
		const float from = clamp(pq->getValue(), lo, hi);
		float to;
		if (fineHeld) {
			// In fiftieths, a count, so a whole place stays whole.
			const long at = lit() ? wholeOf(from * FINE_PACE) : wholeOf(lo * FINE_PACE) - 1;
			to = (float)(at - (long)took) / FINE_PACE;
		}
		else {
			const float at = lit() ? from : lo - 1.f;
			to = took < 0.f ? std::floor(at) - took : std::ceil(at) - took;
		}
		if (to < lo) {
			// Past the bottom: off, the value at the bottom, no travel kept.
			if (lit())
				turn(false);
			dragAccum = 0.f;
			if (pq->getValue() != lo)
				pq->setValue(lo);
			return;
		}
		// Lit from off at the bottom, which is no end on this scale: the
		// travel left over goes on up.
		if (!lit()) {
			turn(true);
			if (to == lo) {
				pq->setValue(lo);
				return;
			}
		}
		landStep(pq, to, lo, hi);
	}
	/** Off, the default, and nothing else: the value is kept, as a
	shift-click keeps it, and a stroke from off starts at the bottom of the
	scale whatever was kept (`strokeMove`). */
	void resetToDefault(engine::ParamQuantity* pq) override {
		if (valueAlone()) {
			// The value of the part clicked decides, a count; the block, or
			// this one alone, takes it as a stroke does.
			const int def = wholeOf(pq->getDefaultValue());
			const float to = fromDefault >= 0 && wholeOf(pq->getValue()) == def ? (float)fromDefault : (float)def;
			pq->setValue(to);
			if (ganging())
				gang(own, to);
		}
		else
			turn(false);
	}
	void recordStroke() override {
		engine::ParamQuantity* pq = getParamQuantity();
		own.noteAt(this, startValue);
		own.push("change " + (pq ? pq->getLabel() : std::string()));
	}
	/** A gate pie (`bitten`, set by `addGatePie`) is drawn in negative space
	(`PIE_NEGATIVE_SPACE`), a look of its own; every other lamp keeps the lit
	lamp, the slew included, whose centre lights while any slew is on and
	whose rim its time fills, so the slew never reads as a gate. `ring` is its
	tab's radius and `side` its edge, set where it is placed (`addEdgeLamp`). */
	float ring = 0.f;
	int side = 1;
	bool bitten = false;
	bool negative() const { return PIE_NEGATIVE_SPACE && bitten; }
	float fill() { return fillOf && module && lit() ? clamp(fillOf(), 0.f, 1.f) : 0.f; }
	/** Its tab is the panel's, part of the block's outline (`EdgeTab`); a
	pie in negative space fills it here, in the plain layer, being ground. */
	void draw(const DrawArgs& args) override {
		if (negative())
			paintEdgePie(args.vg, box.size.x / 2.f, box.size.y / 2.f, ring, mm2px(EDGE_LAMP_R), side, fill());
	}
	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer != 1 || negative())
			return;
		paintEdgeLamp(args.vg, box.size.x / 2.f, box.size.y / 2.f, mm2px(EDGE_LAMP_R), colorOf(), lit(), hovered,
		              fillOf && module ? fillOf() : 0.f);
	}
	/** Unpowered, the lamp is out whatever it holds, as a Trg's ring is,
	all in the plain layer (`MemberWidget::unpowered`): the dim disc of a
	lamp that is off, no glow and no rim, on the tab the panel keeps; a pie
	in negative space empty, its centre alone. */
	void drawDark(const DrawArgs& args) override {
		if (negative())
			paintEdgePie(args.vg, box.size.x / 2.f, box.size.y / 2.f, ring, mm2px(EDGE_LAMP_R), side, 0.f);
		else
			paintEdgeLamp(args.vg, box.size.x / 2.f, box.size.y / 2.f, mm2px(EDGE_LAMP_R), colorOf(), false, false);
	}
};
/** An edge lamp for `paramId` of `module`, switched by `onParam` (itself,
for a switch alone), centred on `tab`, on the out block every panel places
at BLOCK_INSET. The panel draws the tab, in the block's outline, wherever
the lamp is `shown` (`drawOutBlock`), so the two name one `EdgeTab`. `L`,
the part, an edge lamp or one made of it (a gate pie, `GatePie`). */
template <class L = EdgeLampParam>
inline L* addEdgeLamp(ModuleWidget* mw, Module* module, int paramId, int onParam, EdgeTab tab,
                      std::function<bool()> shown, std::function<NVGcolor()> colorOf) {
	const float x = tab.side < 0 ? BLOCK_INSET : PANEL_W - BLOCK_INSET;
	L* e = createParamCentered<L>(mm2px(Vec(x, tab.yMm)), module, paramId);
	e->onParam = onParam;
	e->ring = mm2px(tabRadiusMm(tab));
	e->side = tab.side;
	e->shown = shown;
	e->colorOf = colorOf;
	mw->addParam(e);
	return e;
}

/** And command with shift, on a CV's plain volts, finer again: a five
hundredth. */
const float ULTRA_PACE = 500.f;

/** The presses that begin a stroke, counted across every screen of ours, so
a stroke knows itself by number and a double click its own two presses. */
inline int& strokeNo() {
	static int n = 0;
	return n;
}

/** A stroke that goes by distance rather than following the pointer: begun
with command held, it goes by how far the pointer has moved from where it
took hold, at `FINE_PACE`, so a level never leaps to the pointer. It takes
hold again whenever the key goes down or up in the middle of the stroke, and
a stroke that has once been fine goes on by distance when the key comes up.
The stroke is known by its number (`strokeNo`, which the widget bumps on
every press), and past an end the hold is folded back to the end, so
turning back moves the value at once (a stroke never keeps travel past a
limit). The CV's level and the CRV's points; the Atn's lanes keep a form of
their own, since their hand has three states and a span of notes counts on
from wherever a change of hand left it, plain or shifted. */
struct FineStroke {
	int stroke = -1;
	bool fine = false, relative = false;
	float pace = FINE_PACE; // while fine: how many pixels of hand one of the pointer's is
	float y = 0.f, value = 0.f;
	/** Called on every move with the value as it stands: true on the first
	move of a new stroke. `paceNow` is the fine stroke's pace, which a CV
	makes one for a block carried by distance and `ULTRA_PACE` for its
	finest; a change of it takes hold again, as the key does. */
	bool take(int strokeNo, float atY, float now, bool fineNow, float paceNow = FINE_PACE) {
		if (stroke != strokeNo) {
			// A new stroke: pressed with command held it goes by distance
			// from where the value already is; plain, it follows the pointer.
			stroke = strokeNo;
			relative = fineNow;
			fine = fineNow;
			pace = paceNow;
			y = atY;
			value = now;
			return true;
		}
		if (fineNow != fine || (fineNow && paceNow != pace)) {
			relative = relative || fineNow || fine;
			fine = fineNow;
			pace = paceNow;
			y = atY;
			value = now;
		}
		return false;
	}
	/** Where a stroke going by distance has the value, nought to one, over
	a zone `h` pixels tall. */
	float travel(float atY, float h) {
		const float raw = value + (y - atY) / h / (fine ? pace : 1.f);
		const float x = clamp(raw, 0.f, 1.f);
		if (raw != x) {
			value = x;
			y = atY;
		}
		return x;
	}
};

/** A screen that is its parameter the other way: press anywhere and the
level goes to the pointer's height, drag and it follows the pointer wherever
it goes, above or below the screen clamped at the ends. Subclasses say what a
height means in `setFromY`, and may say the pointer is locked out. */
struct LevelParam : ParamWidget, ResetSpends {
	float startValue = 0.f;
	// Every screen of this kind the stroke has swept, with the value each had
	// before it, so the whole stroke undoes in one go.
	GestureChanges swept;
	float lastRackX = NAN; // where the pointer was on the last move, along the rig
	// The value before the first press of a double-click, which a press has
	// already moved to the pointer: see `doubleClicked`.
	float firstStart = 0.f;
	double pressedAt = -1.0;
	/** How long after a press a second one is the second of a double click,
	in seconds. */
	static constexpr double DOUBLE_CLICK_S = 0.5;
	/** Whether a press at `now` is a first one, the start of what may be a
	double click, rather than its second. */
	bool firstPress(double now) const { return pressedAt < 0.0 || now - pressedAt > DOUBLE_CLICK_S; }
	StepKey pushed; // the undo step my last stroke pushed
	/** For a double-click: the gesture undoes to what the level was before
	its first press, not to the height that press jumped it to, a value the
	user never chose, and the first press's own undo step is taken back, so
	the double click is one undo. */
	void doubleClicked() {
		unpush(pushed);
		pushed = StepKey();
		swept.was.clear();
		swept.noteAt(this, firstStart);
	}

	virtual void setFromY(float y) = 0;
	virtual bool locked() { return false; }
	/** Two clicks put the level back to its default, what a fresh module
	has, and undo in one step to where it was before the first of them:
	Rack's own reset left the first press's jump as an undo step of its own.
	The press itself places the level, which is the gesture of a fader, so
	a click here is the one click on a value that changes it. */
	void onDoubleClick(const DoubleClickEvent& e) override {
		engine::ParamQuantity* pq = getParamQuantity();
		if (!locked() && pq) {
			pq->reset();
			doubleClicked();
			spent = true;
		}
		e.consume(this);
	}

	/** Where the pointer really is, in this screen's coordinates. */
	Vec pointer() {
		return APP->scene->rack->getMousePos().minus(getRelativeOffset(Vec(), APP->scene->rack));
	}
	/** Every screen of my kind on a module of my rig standing anywhere
	between two rack x's, both ends included, left to right. */
	void peersBetween(float x0, float x1, std::vector<LevelParam*>& out) {
		ModuleWidget* mine = getAncestorOfType<ModuleWidget>();
		if (!mine || !mine->module)
			return;
		// My run only (`runOf`), the hand's rig, never the engine's expander
		// links, which a stopped engine never forms. A bypassed module
		// ends it, as it ends the engine's rig, and stands in none: a stroke
		// begun on one reaches nothing past it.
		const std::vector<ModuleWidget*>* run = runOf(mine, true);
		if (!run)
			return;
		const float lo = std::min(x0, x1), hi = std::max(x0, x1);
		for (ModuleWidget* mw : *run) {
			if (hi < mw->box.pos.x || lo >= mw->box.getRight())
				continue;
			if (LevelParam* l = sameKindIn(mw))
				out.push_back(l);
		}
	}
	/** Which of several screens of one class this is. Two lanes of an Atn
	are both LaneParams, so the class alone made a stroke begun on an offset
	land on the neighbour's gain: same kind, wrong lane. A screen that is one
	of a set says which one it is. */
	virtual int lane() { return 0; }
	/** How far along the rig from the pointer the sweep looks for the
	screen it hands the stroke to: nought, the module under the pointer,
	for every screen but one whose value stands at an edge (a CRV's points). */
	virtual float sweepShift() { return 0.f; }
	LevelParam* sameKindIn(Widget* w) {
		for (Widget* c : w->children) {
			LevelParam* l = dynamic_cast<LevelParam*>(c);
			if (l && typeid(*l) == typeid(*this) && l->lane() == lane())
				return l;
			if (LevelParam* deeper = sameKindIn(c))
				return deeper;
		}
		return nullptr;
	}
	void onButton(const ButtonEvent& e) override {
		if (!locked() && e.button == GLFW_MOUSE_BUTTON_LEFT && e.action == GLFW_PRESS) {
			spent = false;
			engine::ParamQuantity* pq = getParamQuantity();
			startValue = pq ? pq->getValue() : 0.f;
			const double now = system::getTime();
			if (firstPress(now))
				firstStart = startValue;
			pressedAt = now;
			swept.was.clear();
			swept.noteAt(this, startValue);
			lastRackX = APP->scene->rack->getMousePos().x + sweepShift();
			setFromY(e.pos.y);
		}
		ParamWidget::onButton(e); // the right-click menu still opens
	}
	/** The level follows the pointer wherever it goes, and off to the side it
	is the screen of whichever module of my kind stands under the pointer that
	takes the height, so one stroke can drag a whole block to the floor or the
	ceiling with the pointer anywhere along the rig. Every module the pointer
	passed since the last move takes it, not only the one it is over now,
	since a quick sweep reads the pointer once a frame and would jump over a
	fader between two frames. */
	void onDragMove(const DragMoveEvent& e) final { moveUnlessSpent(e); }
	void strokeMove(const DragMoveEvent& e) override {
		if (locked() || e.button != GLFW_MOUSE_BUTTON_LEFT)
			return;
		const Vec local = pointer();
		const float x = APP->scene->rack->getMousePos().x + sweepShift();
		std::vector<LevelParam*> passed;
		peersBetween(std::isnan(lastRackX) ? x : lastRackX, x, passed);
		lastRackX = x;
		for (LevelParam* f : passed) {
			if (f->locked())
				continue;
			swept.note(f);
			f->setFromY(local.y);
		}
	}
	void onDragEnd(const DragEndEvent& e) override {
		if (!locked() && e.button == GLFW_MOUSE_BUTTON_LEFT) {
			engine::ParamQuantity* pq = getParamQuantity();
			pushed = StepKey::of(swept.push("change " + (pq ? pq->getLabel() : std::string("value"))));
		}
		swept.was.clear();
		lastRackX = NAN;
		ParamWidget::onDragEnd(e);
	}
};

/** A small glyph on a screen that a click acts on: a step arrow (the
triangle, `paintArrow`), painted in the middle
of its box, which is all of it a click lands on. Lit (`lit`), it is full
strength, the choice in force; else brighter under the pointer and faint where
there is nowhere further to go. What a click does is the screen's (`act`),
`can` says whether it would do anything, for the drawing only, `tipOf` names
what a click does as it stands, and `ink` is its colour, the scheme's yellow
unless the screen says otherwise. A fast second click is a second click. */
struct GlyphButton : TipHovered<OpaqueWidget> {
	std::function<void(NVGcontext*, float, float, NVGcolor)> glyph; // paints at a centre, in a colour
	std::function<void()> act;
	std::function<bool()> can;
	std::function<bool()> lit;
	std::function<NVGcolor()> ink;
	std::function<std::string()> tipOf;
	std::string hoverTip() override { return tipOf ? tipOf() : ""; }
	void onDoubleClick(const DoubleClickEvent& e) override { e.consume(this); }
	void onButton(const ButtonEvent& e) override {
		if (e.button == GLFW_MOUSE_BUTTON_LEFT && e.action == GLFW_PRESS) {
			// Asked whatever the screen shows, which is a frame behind.
			if (act)
				act();
			e.consume(this);
			return;
		}
		OpaqueWidget::onButton(e);
	}
	void draw(const DrawArgs& args) override {}
	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer != 1 || !glyph)
			return;
		const float a = markInk(lit && lit(), hovered, !can || can());
		glyph(args.vg, box.size.x / 2.f, box.size.y / 2.f, color::alpha(ink ? ink() : SCHEME_YELLOW, a));
	}
};
/** A glyph button over the rectangle `pos`, `size` in mm, on `parent`; the
caller says what its click does. */
inline GlyphButton* addGlyphButton(Widget* parent, Vec pos, Vec size,
                                   std::function<void(NVGcontext*, float, float, NVGcolor)> glyph) {
	GlyphButton* a = createWidget<GlyphButton>(mm2px(pos));
	a->box.size = mm2px(size);
	a->glyph = glyph;
	parent->addChild(a);
	return a;
}
/** Whether the pointer is over `w` or anything on it: what shows a control
only while the hand is over its module, the Qnt's mode arrows. */
inline bool pointerWithin(Widget* w) {
	Widget* h = APP->event->hoveredWidget;
	return h && (h == w || h->isDescendantOf(w));
}
/** A step arrow pointing `dir`: the glyph button of a triangle. */
inline GlyphButton* addStepArrow(Widget* parent, Vec pos, Vec size, ArrowDir dir) {
	return addGlyphButton(parent, pos, size, [dir](NVGcontext* vg, float cx, float cy, NVGcolor col) {
		paintArrow(vg, cx, cy, dir, col);
	});
}

/** The strip at either edge of the panel a variant arrow stands in, the
RIG's scene arrows' width, beside a title or a jack alike. */
const float VARIANT_ARROW_W = 3.f;
/** A variant arrow: the step arrow centred in its strip, the whole strip the
hand's, in the panel's ink, which stands clear of an output block's dark
(`BLOCK_INSET`). Round a jack it says on the bracket's hint line what
command does with it (`G_VARIANT_ONE`, `G_VARIANT_SEQS`), being no param to carry it; beside
a title it says nothing of its own, so the line says what stands under it. */
struct VariantArrow : GlyphButton, HintSource {
	Hinted words;
	const Hinted* hinted() override {
		Widget* at = nullptr;
		return !words.gestures.empty() ? &words : parent ? hintedOf(parent, at) : nullptr;
	}
	/** A variant is switched on the release, and only where the pointer let
	go within a click's wobble (`CLICK_SLOP`) of where it pressed: an arrow
	stands at the panel's edge, where a hand takes a module to move it, and
	a quick move begun on one is a move. So the press is not taken here: it
	goes on to what stands under the arrow, the panel at last, as a press
	anywhere else on it would, and Rack drags the module; the panel follows
	the pointer, so the release comes back to me wherever the module went,
	and the pointer's travel in the scene, not on the panel, says which it
	was. A press let go off me is forgotten at my next press; a release
	that finds me without one, or far from it, does nothing. */
	bool pressed = false;
	Vec pressAt;
	void onButton(const ButtonEvent& e) override {
		if (e.button != GLFW_MOUSE_BUTTON_LEFT)
			return GlyphButton::onButton(e);
		if (e.action == GLFW_PRESS) {
			pressed = true;
			pressAt = getAbsoluteOffset(e.pos);
			return;
		}
		if (e.action != GLFW_RELEASE || !pressed)
			return;
		pressed = false;
		if (getAbsoluteOffset(e.pos).minus(pressAt).norm() > CLICK_SLOP)
			return;
		// Asked whatever the screen shows, which is a frame behind.
		if (act)
			act();
		e.consume(this);
	}
};
/** A module's variant arrows, two step arrows shown only while the hand is
over the module (`show`, from the widget's step) and, where `offered` says
so, only while the variants are on offer: the module has `n` variants, `at`
says which of them stands, and an arrow takes it to the next or the previous
round the ends (`stepRound`), `go(i, held)` making variant `i` the one, with
`held` where the jack's gesture was held. Each arrow's tip says which way
(`variantStepName`) and never names where, and `lesson` is the left arrow's
and the right's, or one for both where there are two variants and either
arrow is the other one, which is still a wrap. One component, one size, one
place across, one hit area (`place`), standing two ways: either side of a
plate's title (`add`), the Qnt's, the Clock's and the Atn's, which set the
module alone; or either side of a jack (`addAround`), level with it, a click
and a command-click each reaching what its owner says (a step's jacks: the
block, and the step alone), the gesture said on the hint line. */
struct VariantArrows {
	GlyphButton* arrow[2] = {nullptr, nullptr};
	/** Whether the variants are on offer now, asked as the arrows are shown;
	none for always. */
	std::function<bool()> offered;
	using Go = std::function<void(int, bool)>;
	void add(Widget* w, int n, std::function<int()> at, std::function<void(int)> go, const std::string lesson[2]) {
		for (int side = 0; side < 2; side++)
			wire(place(w, side, BRACKET_H, SCREEN_Y - BRACKET_H), side, n, at, [go](int i, bool) { go(i); }, lesson[side]);
	}
	void add(Widget* w, int n, std::function<int()> at, std::function<void(int)> go, const std::string& lesson) {
		const std::string both[2] = {lesson, lesson};
		add(w, n, at, go, both);
	}
	/** Either side of the jack centred at `jack`, in mm on `w`'s panel, the
	strip as high as the jack. `whole` is what command does, said on the
	hint line: a step alone where a click sets its block, or for a SEQ's own
	jack every SEQ beside it. */
	void addAround(Widget* w, Vec jack, int n, std::function<int()> at, Go go, const std::string& lesson,
	               const Gesture* whole) {
		for (int side = 0; side < 2; side++) {
			VariantArrow* a = place(w, side, jack.y - JACK_R, 2.f * JACK_R);
			a->words.gestures = {whole};
			a->words.hint = hintOf(a->words.gestures);
			wire(a, side, n, at, go, lesson, whole);
		}
	}
	void show(Widget* w) {
		const bool on = pointerWithin(w) && (!offered || offered());
		for (GlyphButton* a : arrow)
			if (a)
				a->visible = on;
	}

  private:
	/** The arrow on `side` of `w`'s panel, its strip from `y` down `h`, in mm. */
	static VariantArrow* place(Widget* w, int side, float y, float h) {
		VariantArrow* a = createWidget<VariantArrow>(mm2px(Vec(side ? PANEL_W - VARIANT_ARROW_W : 0.f, y)));
		a->box.size = mm2px(Vec(VARIANT_ARROW_W, h));
		const ArrowDir dir = side ? ARROW_RIGHT : ARROW_LEFT;
		a->glyph = [dir](NVGcontext* vg, float cx, float cy, NVGcolor col) { paintArrow(vg, cx, cy, dir, col); };
		a->ink = []() { return INK; };
		w->addChild(a);
		return a;
	}
	void wire(GlyphButton* a, int side, int n, std::function<int()> at, Go go, const std::string& lesson,
	          const Gesture* whole = nullptr) {
		const int by = side ? 1 : -1;
		a->act = [=]() { go(stepRound(at(), by, n), whole && Hand::held(*whole)); };
		a->tipOf = [=]() { return std::string(variantStepName(by)); };
		a->lesson = lesson;
		a->visible = false;
		arrow[side] = a;
	}
};

/** A jack with no face of its own, standing under a part that is its face
and takes the hand for it: a TRG's ring, over its two jacks, hands them what
is theirs, and a POLY's row lets its jack through to the pointer only while
the cabling key is held (`key`, command, said by the part's own hint). The
plug of a cable in it is drawn on its centre by Rack, as any plug.

A plain press never begins a cable: a cable this jack would make new on one
is taken away again as it is made, and only one already in it may be picked
up. A press with the key held on a jack with no cable begins one, Rack's own
new cable, command being the cabling key; on a jack with one, the stroke
lifts the top cable here the way Rack's jack lifts one on a plain press: the
plug off, to the top of the plugs, the cable's removal noted, and on the
drop either a move (the removal and the cable where it now stands, one
undo) or, dropped on nothing, a removal. */
struct HiddenJack : PortWidget {
	void draw(const DrawArgs& args) override {}
	/** Whether I am drawn while I am there for the hand: a POLY's row
	shows where its jack is with Rack's own plug's ring (`drawLayer`), a
	TRG's ring being its own jacks' face. */
	bool reveals = false;
	/** The ring, Rack's own plug's, on its centre, solid inside, so it
	stands over whatever the part that is my face shows rather than letting
	it through; a plug standing there instead once a cable is in. */
	static std::shared_ptr<window::Svg> ring() {
		static std::shared_ptr<window::Svg> svg = window::Svg::load(asset::system("res/ComponentLibrary/PlugPort.svg"));
		return svg;
	}
	/** The ring's width, a jack's face, or nought while it has not loaded. */
	static float ringWidth() {
		std::shared_ptr<window::Svg> r = ring();
		return r && r->handle ? r->getSize().x : 0.f;
	}
	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer != 1 || !reveals || cabled())
			return;
		std::shared_ptr<window::Svg> ring = HiddenJack::ring();
		if (!ring || !ring->handle)
			return;
		const Vec size = ring->getSize();
		nvgBeginPath(args.vg);
		nvgCircle(args.vg, box.size.x / 2.f, box.size.y / 2.f, size.x / 2.f);
		nvgFillColor(args.vg, RING_DARK);
		nvgFill(args.vg);
		nvgSave(args.vg);
		nvgTranslate(args.vg, (box.size.x - size.x) / 2.f, (box.size.y - size.y) / 2.f);
		window::svgDraw(args.vg, ring->handle);
		nvgRestore(args.vg);
	}
	CableWidget* lifted = nullptr;        // the cable a command stroke holds
	history::CableRemove* liftedAt = nullptr; // where it stood
	const Gesture* key = nullptr;         // the cabling key, said by the part that is my face
	void onDragStart(const DragStartEvent& e) override {
		if (e.button == GLFW_MOUSE_BUTTON_LEFT && key && Hand::held(*key)) {
			if (cabled())
				lift();
			else
				PortWidget::onDragStart(e); // a new cable, Rack's own
			return;
		}
		const std::vector<CableWidget*> had = APP->scene->rack->getCompleteCablesOnPort(this);
		PortWidget::onDragStart(e);
		for (CableWidget* cw : APP->scene->rack->getIncompleteCables())
			if (std::find(had.begin(), had.end(), cw) == had.end()) {
				APP->scene->rack->removeCable(cw);
				delete cw;
			}
	}
	void lift() {
		CableWidget* cw = APP->scene->rack->getTopCable(this);
		if (!cw)
			return;
		liftedAt = new history::CableRemove;
		liftedAt->setCable(cw);
		lifted = cw;
		cw->getPort(type) = nullptr;
		cw->updateCable();
		PlugWidget* plug = cw->getPlug(type);
		Widget* plugs = APP->scene->rack->getPlugContainer();
		plugs->removeChild(plug);
		plugs->addChild(plug);
	}
	void onDragEnd(const DragEndEvent& e) override {
		if (!liftedAt) {
			PortWidget::onDragEnd(e);
			return;
		}
		// The cable's other end can be undone mid-stroke, a module taken
		// away and every cable on it freed with it: the drag ends on nothing
		// to move or to give back.
		const std::list<Widget*>& cables = APP->scene->rack->getCableContainer()->children;
		if (std::find(cables.begin(), cables.end(), lifted) == cables.end()) {
			delete liftedAt;
			liftedAt = nullptr;
			lifted = nullptr;
			PortWidget::onDragEnd(e);
			return;
		}
		// Asked before Rack's end takes away whatever is left incomplete.
		const bool whole = lifted->isComplete();
		const bool home = whole && lifted->getPort(type) == this;
		history::CableAdd* to = nullptr;
		if (whole && !home) {
			to = new history::CableAdd;
			to->setCable(lifted);
		}
		PortWidget::onDragEnd(e);
		if (home)
			delete liftedAt;
		else if (to) {
			history::ComplexAction* moved = new history::ComplexAction;
			moved->name = "move cable";
			moved->push(liftedAt);
			moved->push(to);
			APP->history->push(moved);
		}
		else
			APP->history->push(liftedAt);
		liftedAt = nullptr;
		lifted = nullptr;
	}
	bool cabled() { return module && APP->scene->rack->getTopCable(this); }

	/** What a cable the hand is carrying looks for, its loose end, as two
	bits: `WANTS_IN` for one from an output, `WANTS_OUT` for one from an
	input; nought while no cable is carried. A cable whose fixed end is a
	jack like me on `own` is left out, since a part patched to a part of the
	same module is the module talking to itself: a cable from a TRG's ring
	or a POLY's row goes out of the module or comes in from elsewhere. */
	enum { WANTS_IN = 1, WANTS_OUT = 2 };
	static int carried(Module* own) {
		int wants = 0;
		for (CableWidget* cw : APP->scene->rack->getIncompleteCables()) {
			PortWidget* fixed = cw->outputPort ? cw->outputPort : cw->inputPort;
			if (dynamic_cast<HiddenJack*>(fixed) && own && fixed->module == own)
				continue;
			wants |= cw->outputPort && !cw->inputPort ? WANTS_IN : cw->inputPort && !cw->outputPort ? WANTS_OUT : 0;
		}
		return wants;
	}
	/** Of a part's two jacks, the one a command stroke lifts a cable from:
	the one with a cable, or with both the one whose plug is drawn on top,
	the plug the eye sees, as Rack's own jack takes the top of a stack;
	nullptr with neither. */
	template <class J>
	static J* toLift(J* in, J* out) {
		const bool i = in && in->cabled(), o = out && out->cabled();
		if (i && o) {
			std::list<Widget*>& plugs = APP->scene->rack->getPlugContainer()->children;
			for (auto it = plugs.rbegin(); it != plugs.rend(); it++)
				if (PlugWidget* plug = dynamic_cast<PlugWidget*>(*it)) {
					PortWidget* p = plug->getCable() ? plug->getCable()->getPort(plug->getType()) : nullptr;
					if (p == in || p == out)
						return p == in ? in : out;
				}
		}
		return i ? in : o ? out : nullptr;
	}
};

} // namespace rig
