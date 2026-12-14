// Atomic, a VCV Rack plugin. Copyright (C) 2026 Jakub Ciupinski.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Parts.hpp"
#include "Engine.hpp"
#include "FrameDrag.hpp"
#include "JsonFile.hpp"
#ifdef ATOMIC_DEV
#include "Follow.hpp" // the tools followed, the dev form's alone
#endif
#include <cctype>
#include <map>
#include <vector>

/** The bracket: what a rig of ours is, as a thing on the screen.

Everything else here draws one module. This file, with the three it includes
at its foot, is the only place that knows several of them are standing
together: it grows the ATOMIC bracket over their top screws and drags them as
one, Ground.hpp bonds the joins between their grounds so that the pixel two
modules share is theirs rather than the rack's shadow, Swap.hpp edits the
rig in place, and Writes.hpp makes the engine's writes as the hand's.

The one thing to keep in mind when reading it: Rack draws the module
container in the order modules were added to it, which has nothing to do with
where they stand. Anything painted across a run must therefore be painted by
a member chosen for the job, not by whoever happens to go first. */

namespace rig {

/** The plate of a module of ours. */
inline void addPanel(ModuleWidget* w, Widget* panel) {
	panel->box.size = w->box.size;
	w->addChild(panel);
}

/* The bracket: the bracket across the top of a rig.

Two or more of ours standing together are one instrument, so they grow a bracket
over their top screws, the width of the rack's own, with the name of the
collection on it and a grip down its length to say it can be taken hold of.
A module standing on its own keeps its screws and looks like any other.

The bracket is drawn whole, not a slice per panel, and once: it belongs to the
rig rather than to any one panel, so the first member Rack actually draws
works out where the rig begins and how wide it is, resets the scissor Rack
puts on it, paints the entire thing, and marks the rig as bracketed for the
frame, the same register the ground uses. There is no seam to cover, since
there are no edges inside the rig to blend. Drawn by every member, a rig of
thirty would be thirty brackets a frame, each a path of some six hundred dimples
the full width of the rig, which alone halves the frame rate. If the first
member is culled the next one drawn takes the job.

Dragging it carries the rig: a rig has its own handle and needs no module
spent on it. Its word is the plugin's name, `BRAND` (Look.hpp). */

/** The run around a widget, as an offset to its left edge and a width, both
in pixels in that widget's own space. False for a module standing on its own,
which keeps its screws and grows no bracket. */
inline bool rigSpan(ModuleWidget* mw, float& x0, float& width) {
	if (!mw)
		return false;
	const std::vector<ModuleWidget*>* run = runOf(mw);
	if (!run || run->size() < 2)
		return false;
	x0 = run->front()->box.pos.x - mw->box.pos.x;
	width = run->back()->box.pos.x + run->back()->box.size.x - run->front()->box.pos.x;
	return true;
}

/** Whether the bracket's name takes the mark for its O. Off, it is the plain
name, and the bolts keep the mark either way: the two are separate choices,
either undone without the other. */
constexpr bool ATOM_IN_NAME = true;

/** Rack's Nunito Bold, in its own units, for setting the name by its ink:
fontstash sizes a face by its ascent less its descent, so a size of 7.5 is
7.5 pixels over 2571 units. Each letter is its advance and the left and right
edges of its ink, read out of the font file. */
constexpr float NUNITO_LINE = 1999.f + 572.f, NUNITO_CAP = 1442.f;
inline void nunitoInk(const char* s, float sc, float ls, float& first, float& last) {
	struct Ink { char c; float adv, l, r; };
	static const Ink inks[] = {{'A', 1468, 59, 1413}, {'T', 1203, 22, 1181}, {'M', 1941, 168, 1759},
	                           {'I', 647, 181, 468},  {'C', 1364, 108, 1277}, {'E', 1256, 168, 1155},
	                           {'N', 1568, 164, 1403}, {'D', 1537, 168, 1431}};
	float x = 0.f;
	first = NAN;
	for (; *s; s++)
		for (const Ink& k : inks)
			if (k.c == *s) {
				if (std::isnan(first))
					first = x + k.l * sc;
				last = x + k.r * sc;
				x += k.adv * sc + ls;
			}
}

/** The bracket's name laid out once, from `x0` for `w`: the letters as they
always were, in Nunito at 7.5 spread a little wider, and the O the bolts' own
mark at the bolts' own size, larger than the letters. The whole is centred
by its ink rather than by its advances, so the spacing trailing the C costs
nothing. The air either side of the mark is set by eye rather than even: a
T leaves open space under its bar, and the electron crowds the M. Read by
the bracket that paints it, and by RESET, which fades it and stands where it
stands. */
struct BracketName {
	static constexpr float SC = 7.5f / NUNITO_LINE, LS = 3.2f;
	static constexpr float AIR_T = 3.1f, AIR_M = 3.52f;
	float a0 = 0.f, a1 = 0.f, m0 = 0.f, m1 = 0.f; // the ink of AT and of MIC, each from its own origin
	float left, right; // the ink of the whole, mark and all
	float oc;          // the mark's centre
	BracketName(float x0, float w) {
		nunitoInk("AT", SC, LS, a0, a1);
		nunitoInk("MIC", SC, LS, m0, m1);
		const float wide = (a1 - a0) + AIR_T + 2.f * ATOM_R + AIR_M + (m1 - m0);
		left = x0 + w / 2.f - wide / 2.f;
		right = left + wide;
		oc = left + (a1 - a0) + AIR_T + ATOM_R;
	}
	/** The caps centred on a bracket `h` tall, where the mark's centre is. */
	static float base(float h) { return h / 2.f + NUNITO_CAP * SC / 2.f; }
	float atX() const { return left - a0; }
	float micX() const { return oc + ATOM_R + AIR_M - m0; }
	void slide(float dx) {
		left += dx;
		right += dx;
		oc += dx;
	}
	/** AT, the mark and MIC on a bracket `h` tall, the font, its size, its
	spacing, a left baseline and the ink already set: the bracket's name and the
	bracket's, fading under RESET, are this one drawing. */
	void paint(NVGcontext* vg, float h) const {
		const float b = base(h);
		nvgText(vg, atX(), b, "AT", nullptr);
		nvgText(vg, micX(), b, "MIC", nullptr);
		paintAtom(vg, oc, h / 2.f);
	}
};

/** The bracket's own face as the lit layer paints it under a word laid over the
bracket (RESET, NO AUDIO, the hint line), the plate's gradient darkened with the
room as the plate is. */
inline NVGpaint bracketFace(NVGcontext* vg) {
	return plateGradientIn(vg, settings::rackBrightness);
}

/** The bracket itself, from `x0` for `w`, `h` tall, in whatever space the
caller has set up. `clip0..clip1` is the stretch that will be seen: the
dimples are a path of some six hundred circles the length of a long rig,
and a tile that shows one module of it need not tessellate the rest. */
inline void paintBracket(NVGcontext* vg, float x0, float w, float h, float clip0, float clip1) {
	// From a pixel down: the top pixel is the border line, ground of the
	// run's own, painted before the bracket and left showing.
	nvgBeginPath(vg);
	nvgRect(vg, x0, 1.f, w, h - 1.f);
	nvgFillPaint(vg, plateGradient(vg, RACK_GRID_HEIGHT));
	nvgFill(vg);
	// A shadow under it, the way the bracket shades the panel it sits on: on the
	// plate below the bracket's edge, darkest at the edge and fading down;
	// inside the bracket's own foot, darkest at the plate, it would read as the
	// plate standing over the bracket and shading it.
	nvgBeginPath(vg);
	nvgRect(vg, x0, h, w, mm2px(0.5f));
	nvgFillPaint(vg, nvgLinearGradient(vg, 0.f, h, 0.f, h + mm2px(0.5f),
	                                   nvgRGBA(0, 0, 0, 40), nvgRGBA(0, 0, 0, 0)));
	nvgFill(vg);

	// A bolt at each end, where a bracket is fixed to the rack: the mark.
	for (int i = 0; i < 2; i++) {
		const float cx = i ? x0 + w - mm2px(2.54f) : x0 + mm2px(2.54f);
		const float cy = h / 2.f;
		if (cx + ATOM_R < clip0 || cx - ATOM_R > clip1)
			continue;
		paintAtom(vg, cx, cy);
	}

	// The grip: two rows of dimples the length of the bracket, stopping
	// clear of the name in the middle.
	std::shared_ptr<Font> font = plateFont();
	const float mid = x0 + w / 2.f;
	float left = mid, right = mid; // the name's ink, which the dimples stand clear of
	// The name with the mark for its O (`BracketName`), in the bracket's grey.
	const BracketName name(x0, w);
	if (ATOM_IN_NAME) {
		left = name.left;
		right = name.right;
	}
	else if (font) {
		// The plain name, every letter set in the font, no mark for its O.
		nvgFontFaceId(vg, font->handle);
		nvgFontSize(vg, 7.5f);
		nvgTextLetterSpacing(vg, 2.4f);
		const float half = nvgTextBounds(vg, 0.f, 0.f, BRAND, nullptr, nullptr) / 2.f;
		left = mid - half;
		right = mid + half;
	}
	const float dr = DIMPLE_R;
	nvgBeginPath(vg);
	for (float x = x0 + mm2px(5.2f); x < x0 + w - mm2px(4.8f); x += mm2px(1.5f)) {
		if (x + dr < clip0 || x - dr > clip1)
			continue;
		if (x > left - mm2px(2.f) && x < right + mm2px(2.f))
			continue;
		for (int i = 0; i < 2; i++)
			nvgCircle(vg, x, h * (i ? 0.64f : 0.36f), dr);
	}
	fillDimples(vg);

	if (!font || right < clip0 || left > clip1)
		return;
	nvgFontFaceId(vg, font->handle);
	nvgFontSize(vg, 7.5f);
	nvgFillColor(vg, BRACKET_NAME_INK);
	if (ATOM_IN_NAME) {
		nvgTextLetterSpacing(vg, BracketName::LS);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
		name.paint(vg, h);
	}
	else {
		nvgTextLetterSpacing(vg, 2.4f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		// The letter spacing trails the last letter, so the word is
		// pulled back by half of one to sit true on the middle.
		nvgText(vg, mid - 1.2f, h / 2.f, BRAND, nullptr);
	}
}

/** Every expander id written once, for the layout as it stands, after
modules have been placed silently (`setGridPosition`, `setPosition`): Rack
writes every id each time it places a module, and the engine reads them once
a block, so modules moved one at a time are read for a block with a gap
wherever a block begins between two placements, a rig torn into two. The
one public call that writes the ids is a placement, so `placed` is forced
onto the place it already holds; with nothing in its way it shoves nothing
and moves nothing. */
inline void writeBonds(ModuleWidget* placed) {
	APP->scene->rack->setModulePosForce(placed, placed->box.pos);
}

/** Every module on the rack row at grid height `row` but those `held`,
shoved aside from [at, at + width) in grid steps as Rack shoves for one
module placed by force there (`framedrag::shove`), and placed silently. */
inline void shoveAside(float row, int at, int width, const std::vector<ModuleWidget*>& held) {
	std::vector<ModuleWidget*> them;
	std::vector<framedrag::Slot> slots;
	for (ModuleWidget* o : APP->scene->rack->getModules())
		if (o->getGridPosition().y == row && std::find(held.begin(), held.end(), o) == held.end()) {
			them.push_back(o);
			slots.push_back({(int)o->getGridPosition().x, (int)o->getGridSize().x});
		}
	framedrag::shove(at, width, slots);
	for (size_t k = 0; k < them.size(); k++)
		if (slots[k].x != (int)them[k]->getGridPosition().x)
			them[k]->setGridPosition(Vec(slots[k].x, row));
}

struct Bracket : OpaqueWidget, StaticPart {
	// Every member, left to right, at drag start, held by id: an undo in the
	// middle of the drag may take a member away (`HeldModule`).
	std::vector<HeldModule> rig;
	std::vector<Vec> offsets;       // each one's position relative to our panel
	bool grabbed = false;
	/** Where the pointer has taken us, carried rather than read back from the
	panel: Rack refuses a move onto an occupied slot, so a position derived
	from box.pos stalls the moment the drag pushes into our own rig. */
	Vec dragPos;

	ModuleWidget* panel() { return dynamic_cast<ModuleWidget*>(getParent()); }

	/** Live, and only as the fallback: with tiles on, every member's tile
	carries its slice of the bracket and marks the rig bracketed. */
	void draw(const DrawArgs& args) override {
		float x0, w;
		if (!dev().bracket || !rigSpan(panel(), x0, w))
			return;
		const std::vector<ModuleWidget*>* run = runOf(panel());
		if (run ? !paintsForRun(panel(), *run, BRACKET_JOB) : groundPainted(panel(), BRACKET_JOB))
			return; // a member drawn before us has bracketed the rig this frame
		NVGcontext* vg = args.vg;
		nvgSave(vg);
		nvgResetScissor(vg); // the bracket is the rig's, not this panel's
		paintBracket(vg, x0, w, box.size.y, x0, x0 + w);
		nvgRestore(vg);
	}

	/** Only a rig has a bracket; on a lone module the screws below are Rack's to
	handle, so the click goes straight past us. */
	void onButton(const ButtonEvent& e) override {
		float x0, w;
		if (!rigSpan(panel(), x0, w))
			return;
		OpaqueWidget::onButton(e);
	}

	void onDragStart(const DragStartEvent& e) override {
		rig.clear();
		offsets.clear();
		grabbed = false;
		ModuleWidget* mine = panel();
		if (e.button != GLFW_MOUSE_BUTTON_LEFT || !mine || !mine->module)
			return;
		RackWidget* rack = APP->scene->rack;
		dragPos = mine->box.pos;
		// The run the bracket stands on, the one the bracket was drawn for.
		const std::vector<ModuleWidget*>* run = runOf(mine);
		if (!run || run->size() < 2)
			return;
		for (ModuleWidget* w : *run) {
			rig.push_back(HeldModule(w->module));
			offsets.push_back(w->box.pos.minus(mine->box.pos));
		}
		rack->updateModuleOldPositions(); // what the undo step is measured from
		grabbed = true;
	}

	/** Move the rig as one rigid thing, and never write it torn: Rack
	writes every module's expander ids each time it places one, while the
	engine reads them once a block, so a rig placed member by member would
	be read for a block as two rigs whenever a block began between two
	placements, the members past the gap losing their Clock for it. So
	every member goes to its place first, the rig's own bonds unchanged,
	then the modules in its way on that row are shoved aside as Rack
	shoves them for one module, the rig taken as that module
	(`framedrag::shove`), and only then are the ids written, once. */
	void onDragMove(const DragMoveEvent& e) override {
		ModuleWidget* mine = panel();
		if (!grabbed || settings::lockModules || !mine)
			return;
		const float zoom = std::max(APP->scene->rackScroll->getZoom(), 0.01f);
		dragPos = dragPos.plus(e.mouseDelta.div(zoom));
		const Vec base = framedrag::snapToGrid(dragPos, RACK_GRID_WIDTH, RACK_GRID_HEIGHT);
		std::vector<ModuleWidget*> held;
		std::vector<Vec> to; // in grid steps, whole
		bool moves = false;
		for (size_t i = 0; i < rig.size(); i++)
			if (ModuleWidget* w = rig[i].widget()) {
				held.push_back(w);
				to.push_back(base.plus(offsets[i]).minus(RACK_OFFSET).div(RACK_GRID_SIZE).round());
				moves = moves || !w->getGridPosition().equals(to.back());
			}
		if (!moves)
			return;
		int left = (int)to[0].x, right = left;
		for (size_t i = 0; i < held.size(); i++) {
			held[i]->setGridPosition(to[i]);
			left = std::min(left, (int)to[i].x);
			right = std::max(right, (int)to[i].x + (int)held[i]->getGridSize().x);
		}
		shoveAside(to[0].y, left, right - left, held);
		writeBonds(mine);
	}

	void onDragEnd(const DragEndEvent& e) override {
		if (grabbed) {
			// One undo step covering every module that moved.
			history::ComplexAction* h = APP->scene->rack->getModuleDragAction();
			if (h && !h->isEmpty())
				APP->history->push(h);
			else
				delete h;
		}
		rig.clear();
		offsets.clear();
		grabbed = false;
	}
};

/** The bracket's two states.
Plain, the bracket as it always stands: its name and its grip. Under a hint
line, the hint and nothing else between the bolts at its ends: no name and no
dimples, the bolts' marks kept. In on the frame a line goes up on the rig and
out on the frame the last goes, with no hold and no fade either way. The rig is named by the first member of
its run, set by `hintFrame` each frame before anything draws. */
inline const ModuleWidget*& hintBracketFront() {
	static const ModuleWidget* front = nullptr;
	return front;
}
struct BracketWarning;
inline const BracketWarning* warningOf(ModuleWidget* front); // below

/** Whether the bracket of the run `front` leads is in its hint state. */
inline bool hintState(const ModuleWidget* front) {
	return front && hintBracketFront() == front;
}

/** The rigs a bracket's word speaks for: one member of each rig the drawn
run of `mw` holds, a bonder parting them, so a bracket across a GAP resets the
rigs on both sides of it at once, and a RIG's speaks for the rig bonded to
its right, a bonder being no member of any rig. Worked out once for a run,
under its first member, and kept while the runs stand (`runsMade`): every
member of a run asks it every frame, in its step and again as it draws, and
a walk of the run for each was the run's length squared. */
inline const std::vector<Member*>& rigHeads(ModuleWidget* mw) {
	static std::map<ModuleWidget*, std::vector<Member*>> heads; // by the run's first member
	static uint64_t made = 0;
	const std::vector<ModuleWidget*>* run = mw ? runOf(mw) : nullptr;
	if (made != runsMade()) {
		made = runsMade();
		heads.clear();
	}
	ModuleWidget* front = run ? run->front() : mw;
	std::map<ModuleWidget*, std::vector<Member*>>::iterator it = heads.find(front);
	if (it != heads.end())
		return it->second;
	std::vector<Member*>& out = heads[front];
	if (!mw)
		return out;
	if (!run) {
		if (Member* m = dynamic_cast<Member*>(mw->module))
			out.push_back(m);
		return out;
	}
	bool fresh = true; // the next member starts a rig
	for (ModuleWidget* o : *run) {
		if (o->module && isBonder(o->module))
			fresh = true;
		else if (Member* m = dynamic_cast<Member*>(o->module)) {
			if (fresh)
				out.push_back(m);
			fresh = false;
		}
	}
	return out;
}

/** RESET on the bracket: while the rig holds anything a Sync starts again, a Seq
or a Clock, the name on the bracket is a Sync's button, and under the pointer it
turns to RESET in red, a click starting every reader and Clock of the rig
again together, in line or not. While anything is off the line a Sync would
put it on, the name breathes, ATOMIC fading out as RESET fades in and back
again, a few seconds a breath, in the bracket's own grey; and the moment the rig
falls off the line, a ring of a Seq's or a Clock's mark going from whole to
empty, RESET flashes in, bright red and glowing, for a few seconds before it
fades into the breath, so a first-time user sees it is there. A rig in line
and not under the pointer shows ATOMIC as ever. Live and in the lit layer,
which is drawn after every module's plate, so the word lies over the bracket
whichever member painted it, its patch of bracket and its letters darkened with
the room as the bracket is, the flash excepted. Every member has one and the
first of the run draws it, while a click is taken by whichever member's is
under the pointer. */
struct BracketReset : Widget, HintSource {
	bool hovered = false;
	/** Under the pointer the word is a button whose red says what a click
	does, so it says no gesture and the bracket's keys give way to it rather
	than paint their line over it (`MemberWidget::hinted`). */
	const Hinted* hinted() override { return nullptr; }
	/** One breath, in seconds. */
	static constexpr double BREATH = 4.0;
	/** The flash: in, held, and faded into the breath, in seconds. */
	static constexpr double FLASH_IN = 0.25, FLASH_HOLD = 1.5, FLASH_OUT = 1.5;
	/** When the rig last fell off the line, as this widget saw it; and
	whether it has seen it in line, so a rig loaded already off does not
	flash. */
	double fellAt = -1e9;
	bool wasOff = true;
	/** When the word was last pressed here, for the flash that answers a
	press. */
	double pressedAt = -1e9;
	static constexpr double PRESS_FLASH = 0.45;
	/** The words that have met the pointer, from the first hover or press
	of each until it is gone: only these have a hover or a press to tell, so
	the first of a run asks these few whether they stand in its run
	(`speaking`), where it looked through every child of every member for
	the run's words, every frame. The drawing's thread only. */
	static std::vector<BracketReset*>& met() {
		static std::vector<BracketReset*> words;
		return words;
	}
	void meet() {
		std::vector<BracketReset*>& words = met();
		if (std::find(words.begin(), words.end(), this) == words.end())
			words.push_back(this);
	}
	~BracketReset() {
		std::vector<BracketReset*>& words = met();
		words.erase(std::remove(words.begin(), words.end(), this), words.end());
	}
	ModuleWidget* panel() { return dynamic_cast<ModuleWidget*>(getParent()); }
	const std::vector<Member*>& rigModules() { return rigHeads(panel()); }
	/** Whether any of my rigs is off the line, from the engine's word on it. */
	bool off() {
		for (Member* m : rigModules())
			if (relaxed(m->rigOffNow))
				return true;
		return false;
	}
	/** Whether any of my rigs holds anything a press would start again. */
	bool resettable() {
		for (Member* m : rigModules())
			if (relaxed(m->rigResettableNow))
				return true;
		return false;
	}
	/** The word's place, in my own space; false with no bracket. */
	bool place(float& left, float& right) {
		float x0, w;
		if (!rigSpan(panel(), x0, w))
			return false;
		const BracketName name(x0, w);
		left = name.left - mm2px(1.f);
		right = name.right + mm2px(1.f);
		return true;
	}
	bool over(Vec p) {
		float l, r;
		return place(l, r) && p.x >= l && p.x <= r && p.y >= 0.f && p.y <= box.size.y;
	}
	/** How bright the flash stands now, nought to one. */
	float flash() {
		const double t = frameNow() - fellAt;
		if (t < 0.0 || t > FLASH_IN + FLASH_HOLD + FLASH_OUT)
			return 0.f;
		if (t < FLASH_IN)
			return (float)(t / FLASH_IN);
		if (t < FLASH_IN + FLASH_HOLD)
			return 1.f;
		const float u = (float)((t - FLASH_IN - FLASH_HOLD) / FLASH_OUT);
		return 0.5f + 0.5f * std::cos((float)M_PI * u);
	}
	void step() override {
		const bool o = off();
		if (o && !wasOff)
			fellAt = frameNow();
		wasOff = o;
		Widget::step();
	}
	void onHover(const HoverEvent& e) override {
		hovered = resettable() && over(e.pos);
		if (hovered) {
			meet();
			e.consume(this);
		}
		Widget::onHover(e);
	}
	void onLeave(const LeaveEvent& e) override {
		hovered = false;
		Widget::onLeave(e);
	}
	void onButton(const ButtonEvent& e) override {
		if (e.button == GLFW_MOUSE_BUTTON_LEFT && resettable() && over(e.pos)) {
			if (e.action == GLFW_PRESS) {
				for (Member* m : rigModules()) {
					m->askReset();
					m->wake();
					pressedAt = frameNow();
					meet();
				}
			}
			e.consume(this);
			return;
		}
		Widget::onButton(e);
	}
	/** Whether the word is up this frame, painting its own patch of bracket over
	the name: on a run that holds anything to reset, while the rig is off the
	line, the word hovered, or a press is being answered. Any member answers
	alike. `lit` the hover, any member's, `o` off the line, `pf` the press's
	flash. */
	bool speaking(bool& lit, bool& o, float& pf) {
		lit = o = false;
		pf = 0.f;
		if (!resettable())
			return false;
		ModuleWidget* mw = panel();
		const std::vector<ModuleWidget*>* run = mw ? runOf(mw) : nullptr;
		if (!run || run->size() < 2)
			return false;
		double pressed = -1e9;
		for (BracketReset* rs : met())
			if (std::find(run->begin(), run->end(), rs->panel()) != run->end()) {
				lit = lit || rs->hovered;
				pressed = std::max(pressed, rs->pressedAt);
			}
		o = off();
		// A press answers with a flash of its own, the word bright and
		// glowing and fading back over a moment, in line or not.
		pf = pressFlash(pressed, PRESS_FLASH);
		// The bracket's warning has the name's place while it is up: the
		// breath and the flash of a fall stand down, a hover or a press not.
		if (!lit && pf <= 0.f && !hintState(run->front()) && warningOf(run->front()))
			return false;
		return o || lit || pf > 0.f;
	}
	bool speaking() {
		bool lit, o;
		float pf;
		return speaking(lit, o, pf);
	}
	void drawLayer(const DrawArgs& args, int layer) override {
		bool lit, o;
		float pf;
		if (layer != 1 || !speaking(lit, o, pf))
			return;
		ModuleWidget* mw = panel();
		// The hover is any member's; the first member drawn draws it, and
		// its own flash.
		if (!paintsForRun(this, *runOf(mw), RESET_JOB))
			return;
		const float fl = trace::recording() ? 0.f : std::max(o && !lit ? flash() : 0.f, pf);
		float x0, w, left, right;
		if (!rigSpan(mw, x0, w) || !place(left, right))
			return;
		std::shared_ptr<Font> font = plateFont();
		if (!font)
			return;
		NVGcontext* vg = args.vg;
		const float h = box.size.y, room = settings::rackBrightness;
		const NVGcolor grey = dimmed(BRACKET_NAME_INK, room);
		// How far into RESET the breath is: nought ATOMIC, one RESET, a cosine
		// between, by the frame's clock as a Seq's PREVIEW breathes; held on
		// RESET under the pointer and through the flash.
		// A traced frame is taken at the top of the breath.
		const float sync = lit || trace::recording() ? 1.f : std::max(o ? breath(BREATH, 0.f) : 0.f, fl);
		const NVGcolor red = SCHEME_RED;
		nvgSave(vg);
		nvgResetScissor(vg);
		// The bracket's own face over the name, as dark as the room has made it.
		nvgBeginPath(vg);
		nvgRect(vg, left, 1.f, right - left, h - 2.f);
		nvgFillPaint(vg, bracketFace(vg));
		nvgFill(vg);
		const float base = BracketName::base(h);
		nvgFontFaceId(vg, font->handle);
		nvgFontSize(vg, 7.5f);
		nvgTextLetterSpacing(vg, BracketName::LS);
		// ATOMIC, as `paintBracket` sets it, fading as RESET comes.
		if (sync < 1.f) {
			const BracketName name(x0, w);
			// and gone in the bracket's hint state, as the name is (`hintState`)
			nvgGlobalAlpha(vg, hintState(mw) ? 0.f : 1.f - sync);
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
			nvgFillColor(vg, grey);
			name.paint(vg, h);
		}
		if (sync > 0.f) {
			const float sx = (left + right) / 2.f + 1.6f; // half a letter's spacing trails it
			nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
			// The flash's glow, the word blurred under itself, bright
			// whatever the room.
			if (fl > 0.f) {
				nvgGlobalAlpha(vg, fl);
				nvgFontBlur(vg, 3.f);
				nvgFillColor(vg, nvgRGBA(0xff, 0x30, 0x20, 0xc0));
				nvgText(vg, sx, base, "RESET", nullptr);
				nvgFontBlur(vg, 0.f);
			}
			nvgGlobalAlpha(vg, sync);
			nvgFillColor(vg, lit ? red : fl > 0.f ? rig::over(grey, red, fl) : grey);
			nvgText(vg, sx, base, "RESET", nullptr);
		}
		nvgRestore(vg);
	}
};

/** NO AUDIO on the bracket while the engine stands still (`engineSilent`), in
place of the bracket's name, once a run, bright red and bold, since a dim word in
the bracket's own grey does not catch the eye: the screens are not broken, the engine is not running. Gone the frame the engine steps
again. Drawn by the first member of the run drawn, over RESET's breath if that
is up, which the same member draws. */
struct BracketNoAudio : TransparentWidget, Unpowered {
	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer != 1 || !engineSilent())
			return;
		ModuleWidget* mw = dynamic_cast<ModuleWidget*>(getParent());
		const std::vector<ModuleWidget*>* run = mw ? runOf(mw) : nullptr;
		if (!run || run->size() < 2 || !paintsForRun(this, *run, NO_AUDIO_JOB))
			return;
		float x0, w;
		if (!rigSpan(mw, x0, w))
			return;
		std::shared_ptr<Font> font = plateFont();
		if (!font)
			return;
		NVGcontext* vg = args.vg;
		const float h = box.size.y;
		const float ls = BracketName::LS;
		nvgSave(vg);
		nvgResetScissor(vg);
		nvgFontFaceId(vg, font->handle);
		nvgFontSize(vg, 7.5f);
		nvgTextLetterSpacing(vg, ls);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		// The word's advance, the last letter's trailing spacing taken off,
		// with a letter's spacing of air either side and the bracket's face
		// under it, so no dot of the bracket touches a letter.
		const float wide = nvgTextBounds(vg, 0.f, 0.f, "NO AUDIO", nullptr, nullptr) - ls;
		const float cx = x0 + w / 2.f, half = wide / 2.f + mm2px(2.5f);
		nvgBeginPath(vg);
		nvgRect(vg, cx - half, 1.f, 2.f * half, h - 2.f);
		nvgFillPaint(vg, bracketFace(vg));
		nvgFill(vg);
		// Bold by drawing it three times a little apart, since the plate's
		// one face is the boldest Nunito there is; red in the lit layer, so it
		// stays bright when the room darkens.
		nvgFillColor(vg, SCHEME_RED);
		for (float dx : {-0.25f, 0.f, 0.25f})
			nvgText(vg, cx + ls / 2.f + dx, BracketName::base(h), "NO AUDIO", nullptr); // half a spacing trails it, as RESET's
		nvgRestore(vg);
	}
};

/** The line every tooltip over a module of ours ends with while the engine
stands still, which is what the bracket's NO AUDIO says. Kept
here rather than with the modules' words, since it is the window's and never
the engine's. */
const char* const NO_AUDIO_TIP = "No audio device selected, so Rack's engine is stopped.";

/** A widget laid over the whole scene, its size kept the scene's as the
window changes, or the scene's draw would pass it by as standing outside
what it draws: the line under a tooltip (`NoAudioTips`) and the swap menu's
picture (`SwapMenuOverlay`). */
struct SceneOverlay : TransparentWidget {
	void step() override {
		if (parent)
			box.size = parent->box.size;
		TransparentWidget::step();
	}
};

/** Puts `NO_AUDIO_TIP` under whatever tooltip is showing over one of our
modules while the engine stands still, and takes it off again when it runs.
Rack's own tooltips write their words afresh in every step, so the line is
added in the draw, after every step and before the tooltip's own draw (this
stands in the scene before any tooltip, made by the first of ours to step),
and the box made to fit it as a tooltip's own step fits it. The words a
module's params and jacks are given are left alone, so a capture of them is
the same with the engine running or not. The same draw stands each tooltip
where it belongs (`placeTip`, Tips.hpp), there being no later moment before
it is drawn. */
struct NoAudioTips : SceneOverlay {
	void draw(const DrawArgs& args) override {
		if (!APP->scene || !APP->event)
			return;
		const std::string tail = std::string("\n\n") + NO_AUDIO_TIP;
		bool ours = false;
		if (engineSilent())
			for (Widget* w = APP->event->getHoveredWidget(); w; w = w->parent)
				if (ModuleWidget* mw = dynamic_cast<ModuleWidget*>(w)) {
					ours = mw->model && mw->model->plugin == pluginInstance;
					break;
				}
		for (Widget* c : APP->scene->children) {
			ui::Tooltip* tip = dynamic_cast<ui::Tooltip*>(c);
			if (!tip)
				continue;
			placeTip(tip);
			const bool has = tip->text.size() >= tail.size() &&
			                 tip->text.compare(tip->text.size() - tail.size(), tail.size(), tail) == 0;
			if (ours == has)
				continue;
			if (ours)
				tip->text += tail;
			else
				tip->text.resize(tip->text.size() - tail.size());
			tip->box.size.x = bndLabelWidth(args.vg, -1, tip->text.c_str()) + 10.f;
			tip->box.size.y = bndLabelHeight(args.vg, -1, tip->text.c_str(), INFINITY);
		}
	}
};

/** The scene's one `NoAudioTips`, made on the first call. */
inline void noAudioTips() {
	if (!APP->scene)
		return;
	for (Widget* c : APP->scene->children)
		if (dynamic_cast<NoAudioTips*>(c))
			return;
	NoAudioTips* t = new NoAudioTips;
	t->box.size = APP->scene->box.size;
	APP->scene->addChild(t);
}

inline void addBracketHint(ModuleWidget* w); // below

/** The bracket over the top screws, which step aside for it: see TopScrew. */
inline void addBracket(ModuleWidget* w) {
	Bracket* b = new Bracket;
	b->box.size = Vec(w->box.size.x, RACK_GRID_WIDTH);
	w->addChild(b);
	BracketReset* s = new BracketReset;
	s->box.size = b->box.size;
	w->addChild(s);
	BracketNoAudio* q = new BracketNoAudio;
	q->box.size = b->box.size;
	w->addChild(q);
	addBracketHint(w);
}

/** Where a panel of ours would have a screw it has the mark instead, at the
bracket bolt's size, centred where the stock screw's head was. */
struct AtomScrew : Widget, StaticPart {
	AtomScrew() {
		box.size = Vec(RACK_GRID_WIDTH, RACK_GRID_WIDTH);
	}
	void draw(const DrawArgs& args) override {
		if (!dev().statics)
			return;
		paintAtom(args.vg, box.size.x / 2.f, box.size.y / 2.f);
	}
};

/** The top screw, which steps aside while its module stands in a rig. The
bracket is painted once, by the first member drawn, and a screw of a later
member would otherwise be drawn on top of it; and a screw under a bracket is a
screw nobody sees, so it is not drawn rather than covered. Alone, the module
keeps it. */
struct TopScrew : AtomScrew {
	void step() override {
		ModuleWidget* mw = getAncestorOfType<ModuleWidget>();
		float x0, w;
		visible = !(mw && rigSpan(mw, x0, w));
		AtomScrew::step();
	}
};

inline void addScrews(ModuleWidget* w); // with the ground it lays, in Ground.hpp

/** Params of `mine`'s module set as `writesOf` says for it, or with `wholeRun`
those of every module of its model under its bracket, each asked for its own, bypassed or
not (`runOf`, a GAP parting nothing), as one undo named `name`: a hand's one gesture over several
modules, which only the bracket makes. A Seq's BLEP and Oversampling, so a rig
of Seqs in hertz keeps them alike unless a hand asks otherwise, each Seq writing the pair in force
where it stands (`Seq::bandWrites`). */
inline void setAlongRun(ModuleWidget* mine,
                        const std::function<void(Module*, std::vector<std::pair<int, float>>&)>& writesOf, bool wholeRun,
                        const std::string& name) {
	if (!mine || !mine->module)
		return;
	std::vector<Module*> them{mine->module};
	if (wholeRun)
		// The rig, the bracket's span, so a GAP parts nothing: what "the
		// rig's" says is true, as the bracket's RESET acts across a GAP.
		if (const std::vector<ModuleWidget*>* run = runOf(mine))
			for (ModuleWidget* mw : *run)
				if (mw->module && mw->module != mine->module && mw->model == mine->model)
					them.push_back(mw->module);
	GestureChanges g;
	std::vector<std::pair<int, float>> writes;
	for (Module* m : them) {
		writes.clear();
		writesOf(m, writes);
		for (const std::pair<int, float>& w : writes)
			if (w.first >= 0 && w.first < (int)m->params.size() && m->paramQuantities[w.first]) {
				g.note(m, w.first);
				m->paramQuantities[w.first]->setValue(w.second);
			}
	}
	g.push(name);
}

/** Param `param` of `me` set to `v`, or with `block` of every module of its
kind touching it (`touchingOf`), the block a Seq walks it in, as one undo
named `name`: a jack's variant set on every step alike or, with command, on
one step (`StepArrows`). */
template <class T>
inline void setAlongBlock(ModuleWidget* mine, T* me, int param, float v, bool block, const std::string& name) {
	if (!mine || !me)
		return;
	GestureChanges g;
	for (T* m : block ? touchingOf(mine, me) : std::vector<T*>(1, me))
		if (m->paramQuantities[param]) {
			g.note(m, param);
			m->paramQuantities[param]->setValue(v);
		}
	g.push(name);
}

/** Where a pulse jack's gate pie stands, the one rule for every pulse jack:
on the top corner of the block its jack opens, the block opening at
`blockY`, as the ATN's clamp stands (`cornerTab`), on the right (`side` 1)
or, where the right corner is another lamp's (the ATN's clamp), the left.
Above the jack's ring, so the variant arrows beside the jack keep the edge
level with it; where their strip reaches into the pie's box the pie, added
after them, takes the hand. */
inline EdgeTab gatePieTab(float blockY, int side = 1) {
	EdgeTab t = cornerTab(blockY, side);
	t.pie = true;
	return t;
}

/** A gate pie's part: an edge lamp on the pie of the member `whose` names
(`Member::gatePie`), asked every frame before the lamp steps, so a pie on
one panel can be a handle on another module's pie as it stands now, the
SEQ's on its block's leftmost TRG's; on its own module's pie `whose` names
that module always. None named, it has no module, and is not there.

The module is read afresh (`fresh`) as the frame begins and as every event
reaches the pie, before anything touches it: a module deleted by a key while
the pointer rests on the pie leaves `whose` naming none at once, so no
hover, tooltip, press or stroke reaches a module that is gone. The drawing
and the tooltip's own step come after the frame's. */
struct GatePie : EdgeLampParam {
	std::function<Member*()> whose;
	void fresh() {
		Member* m = whose();
		module = m;
		if (m)
			paramId = m->gatePie;
	}
	void step() override {
		fresh();
		EdgeLampParam::step();
	}
	void onHover(const HoverEvent& e) override {
		fresh();
		EdgeLampParam::onHover(e);
	}
	void onEnter(const EnterEvent& e) override {
		fresh();
		EdgeLampParam::onEnter(e);
	}
	void onLeave(const LeaveEvent& e) override {
		fresh();
		EdgeLampParam::onLeave(e);
	}
	void onHoverKey(const HoverKeyEvent& e) override {
		fresh();
		EdgeLampParam::onHoverKey(e);
	}
	void onHoverScroll(const HoverScrollEvent& e) override {
		fresh();
		EdgeLampParam::onHoverScroll(e);
	}
	void onButton(const ButtonEvent& e) override {
		fresh();
		EdgeLampParam::onButton(e);
	}
	void onDoubleClick(const DoubleClickEvent& e) override {
		fresh();
		EdgeLampParam::onDoubleClick(e);
	}
	void onDragStart(const DragStartEvent& e) override {
		fresh();
		EdgeLampParam::onDragStart(e);
	}
	void strokeMove(const DragMoveEvent& e) override {
		fresh();
		EdgeLampParam::strokeMove(e);
	}
	void onDragEnd(const DragEndEvent& e) override {
		fresh();
		EdgeLampParam::onDragEnd(e);
	}
};

/** The gate pie of the member `whose` names, on the top corner of the
block opening at `blockY` (`gatePieTab`) or wherever `tab` says, shown while
`shown` says the jack puts out triggers and a step they are a share of is
known (`Member::stepKnownShown`, the member's own), the one rule for every
pie, so no module adds its own: a value alone (`EdgeLampParam`), its rim the
share of the step, shift on the tenths, and the same length on every module
of its kind touching it (`touchingOf`, the walk `setAlongBlock` takes for a
jack's variant), in the stroke's one undo: with `cmd` held, or, where
`cmdAlone`, unless `cmd` is held, a step's pie being set on its whole block
as its variant arrows set it. A double click's reset reaches the same
modules. The panel draws its tab (`drawOutBlock`) wherever it is shown. */
inline GatePie* addGatePie(ModuleWidget* w, std::function<Member*()> whose, EdgeTab tab, std::function<bool()> shown,
                           const Gesture& cmd, std::function<NVGcolor()> colorOf, bool cmdAlone = false) {
	Member* now = whose();
	GatePie* e = addEdgeLamp<GatePie>(w, now, now ? now->gatePie : 0, -1, tab, nullptr, colorOf);
	e->whose = whose;
	// Asked only while it has a module (`EdgeLampParam::step`), a member.
	e->shown = [e, shown]() { return static_cast<Member*>(e->module)->stepKnownShown() && shown(); };
	e->tenths = &G_GATE_TENTHS;
	e->tenthsBy = GATE_TENTH;
	e->strokeGain = PIE_STROKE_GAIN;
	e->gainOff = &G_GATE_TENTHS;
	e->fromDefault = GATE_FULL / 2; // a double click on the trigger, a half-step gate
	e->bitten = true;
	(cmdAlone ? e->aloneBy : e->gangBy) = &cmd;
	e->fillOf = [e]() { return e->module->params[e->paramId].getValue() / (float)GATE_FULL; };
	e->gang = [w, e](GestureChanges& g, float v) {
		for (Member* m : touchingOf(w, static_cast<Member*>(e->module)))
			if (m != e->module && m->paramQuantities[e->paramId]) {
				g.note(m, e->paramId);
				m->paramQuantities[e->paramId]->setValue(v);
			}
	};
	return e;
}
/** `mod`'s own gate pie, where it puts out the pulses itself. */
inline GatePie* addGatePie(ModuleWidget* w, Member* mod, EdgeTab tab, std::function<bool()> shown, const Gesture& cmd,
                           std::function<NVGcolor()> colorOf, bool cmdAlone = false) {
	return addGatePie(w, [mod]() { return mod; }, tab, shown, cmd, colorOf, cmdAlone);
}

/** A step's jacks' variants, a CV's, a CRV's, a TRG's, a QNT's and an ATN's
alike: the arrows round its OUT and round its IN, on offer while a Seq steps
the module, the title saying the word of the variant just set for a moment
(`ModeFlash`), and the words the jacks' captions read, OUT and IN standing
alone whatever is set. The widget adds them (`add`) and steps them (`step`),
its panel draws `flash`, `word` and `inWord`; a panel whose title flashes a
variant of its own too (the QNT's, the ATN's) draws whichever flash came
last (`latest`). */
struct StepArrows {
	VariantArrows outs, ins;
	ModeFlash flash;
	Cartridge* m = nullptr;
	int inWas = -1;
	/** The gate pie on the top corner of OUT's block (`addGatePie`), shown
	while OUT puts out triggers: under TRG, or whenever `pieWhen`, set before
	`add`, says so (a TRG's own pulses). Every step's OUT stands at the foot,
	in the block opening at `BLOCK_Y`; the pie on its right corner, or on
	the left where `pieSide`, set before `add`, says the right is another
	lamp's (the ATN's clamp). */
	EdgeLampParam* pie = nullptr;
	std::function<bool()> pieWhen;
	int pieSide = 1;
	bool pieOn() const { return pie && pie->visible; }
	/** The tab the panel draws for the pie, with any of its own. */
	std::vector<EdgeTab> tabs(std::vector<EdgeTab> own = {}) const {
		if (pieOn())
			own.push_back(gatePieTab(BLOCK_Y, pieSide));
		return own;
	}
	static const char* outWordOf(int v) {
		static const char* const words[STEP_OUTS] = {"OUT", "TRG"};
		return words[clamp(v, 0, STEP_OUTS - 1)];
	}
	static const char* inWordOf(int v) {
		static const char* const words[STEP_INS] = {"SET", "JUMP"};
		return words[clamp(v, 0, STEP_INS - 1)];
	}
	const char* word() const { return outWordOf(m ? m->stepOutShown() : STEP_OUT); }
	/** Of the title's own flash `own` and mine, the one set last. */
	const ModeFlash& latest(const ModeFlash& own) const { return flash.changedAt > own.changedAt ? flash : own; }
	/** IN's caption: IN as ever, JUMP while a trigger there jumps. */
	const char* inWord() const { return m && m->stepInShown() == STEP_JUMP ? inWordOf(STEP_JUMP) : "IN"; }
	uint64_t version() const {
		return ((flash.stamp() * STEP_OUTS + (uint64_t)(m ? m->stepOutShown() : STEP_OUT)) * STEP_INS +
		        (uint64_t)(m ? m->stepInShown() : STEP_SET)) * 2 + (pieOn() ? 1 : 0);
	}
	template <class T>
	void add(ModuleWidget* w, T* mod, Vec out, Vec in, const char* title) {
		m = mod;
		for (VariantArrows* a : {&outs, &ins})
			a->offered = [mod]() { return mod && mod->steppedNow(); };
		// A click sets the whole block, the common wish; command the one step.
		outs.addAround(
		    w, out, STEP_OUTS, [mod]() { return mod ? mod->stepOutSet() : STEP_OUT; },
		    [w, mod, title](int to, bool one) {
			    if (mod)
				    setAlongBlock(w, mod, mod->stepOutParam, (float)to, !one, std::string(title) + " out variant: " + outWordOf(to));
		    },
		    "Every step of the block: OUT the value; TRG a trigger as a playhead lands, channel n for playhead n.", &G_VARIANT_ONE);
		ins.addAround(
		    w, in, STEP_INS, [mod]() { return mod ? mod->stepInSet() : STEP_SET; },
		    [w, mod, title](int to, bool one) {
			    if (mod)
				    setAlongBlock(w, mod, mod->stepInParam, (float)to, !one, std::string(title) + " in variant: " + inWordOf(to));
		    },
		    "Every step of the block: SET the cable sets the step; JUMP a trigger sends the SEQ's playhead there, a poly cable's channel n playhead n.", &G_VARIANT_ONE);
		if (mod && mod->gatePie >= 0) {
			std::function<bool()> when = pieWhen;
			pie = addGatePie(w, mod, gatePieTab(BLOCK_Y, pieSide),
			                 [mod, when]() { return mod->stepOutShown() != STEP_OUT || (when && when()); }, G_GATE_ONE,
			                 []() { return SCHEME_YELLOW; }, true);
			pie->inBrowser = false;
		}
	}
	void step(Widget* w) {
		// An older save still owed its steps is mid-load: what they set is
		// the save's, no change to flash.
		if (!m || !m->olderSave) {
			const int o = m ? m->stepOutSet() : STEP_OUT, i = m ? m->stepInSet() : STEP_SET;
			flash.see(o * STEP_INS + i, inWas >= 0 && i != inWas ? inWordOf(i) : outWordOf(o));
			inWas = i;
		}
		outs.show(w);
		ins.show(w);
	}
};

/** The widget every module of ours is: a ModuleWidget that can be drawn
with one of its layers stood down, so the DEV module can measure what a
layer costs.

Which layer a widget is in is decided by `StaticPart`, and the static half
needs no help here: every paint function a static thing goes through (the
plate, the captions, the ground, the glass, the bracket) asks `dev()` itself,
so turning statics off empties them wherever they are drawn. What is left
for this is the live half, and the live half cannot be found among the
module's own children: a screen is ground, and therefore static, but the
readout, the bar, the rings and the playheads are its children. Hiding the
screen would take its contents with it and leave the panel measuring
nothing. So the walk goes all the way down and stands down every widget that
is not static, wherever it hangs, and the ground it stands on stays.

With every switch on, which is how it always is outside a benchmark, this is
Rack's own ModuleWidget and nothing else. */
inline void makeWrites(Member* m); // Writes.hpp
/** The bracket's gestures (Words.hpp): the menu key over a module opens the
swap menu, which a player knows as the Atomic menu ("Swap" tells nobody what the
key opens), and with the pointer on the bracket Delete takes the rig and the
duplicate keys copy it, shift adding its cables. Shift held with the menu's key,
a click on the head deletes the module (`SwapMenu`, Swap.hpp): said beside the
key on the title, and alone on the menu's head once it is open. */
inline const Gesture G_BRACKET_SWAP =
    declare(On::Key, Mod::Command, Rank::Invented, "Hold " RACK_MOD_CTRL_NAME ": Atomic menu");
inline const Gesture G_SWAP_DELETE =
    declare(On::Click, Mod::Shift, Rank::Invented, RACK_MOD_SHIFT_NAME "+" RACK_MOD_CTRL_NAME "-click: delete module");
inline const Gesture G_BRACKET_DELETE = declare(On::Key, Mod::None, Rank::Known, "Delete: remove rig");
inline const Gesture G_BRACKET_DUP = declare(On::Key, Mod::Command, Rank::Known, RACK_MOD_CTRL_NAME "-D: duplicate rig");
inline const Gesture G_BRACKET_CABLES = declare(On::Key, Mod::Shift, Rank::Rare, RACK_MOD_SHIFT_NAME " too: with its cables");
struct SwapMenu;
inline SwapMenu* swapMenu(); // Swap.hpp
inline bool deleteRigAt(ModuleWidget* mw, const event::HoverKey& e); // Swap.hpp
inline bool duplicateRigAt(ModuleWidget* mw, const event::HoverKey& e); // Swap.hpp
inline void hintFrame();                                // below
inline void forgetHint(ModuleWidget* mw);              // below
inline void appendHelp(ModuleWidget* mw, ui::Menu* menu);     // below
inline void appendSettings(ModuleWidget* mw, ui::Menu* menu); // below
inline void followEco(Member* m, int& seen);              // below
inline void patchEnded();                                 // below, with the Optimizer

/** Whether the bracket's warning that Smart Rearrangement is off is quieted
for this patch, and how many of our modules stand in it. Rack gives a plugin
no name for a patch, so this patch is the stretch while any Atomic module
stands: a panel counts itself on its first step and uncounts itself when it
goes, and the last one going (a new patch, any patch opened, Rack's own
autosave loaded at its start, or every Atomic module deleted) ends the patch
(`patchEnded`): the quiet ends, so the next Atomic module to come shows the
warning again, and an Optimizer turned off comes back on. Saved in no
patch and no preset, so a copy pasted or a rig loaded never carries it. */
struct SqueezeQuiet {
	bool on = false;
	int members = 0;
};
inline SqueezeQuiet& squeezeQuiet() {
	static SqueezeQuiet q;
	return q;
}
inline ModuleWidget* spawnApart(ModuleWidget* mw, Model* model); // Swap.hpp

/** What the rack and the scene carry of ours, one of each however many
modules stand: the swap menu, the tooltips' NO AUDIO line and the cables'
glow, each made the first time it is looked for and not found. Looked for once
a frame, by the first of ours to step, as `hintFrame` is: asked by every
module, each of the three was a search of the rack's or the scene's children
for every module, every frame. */
inline void rackParts() {
	static FrameId at;
	const FrameId now = frameId();
	if (!(now != at))
		return;
	at = now;
	swapMenu();
	noAudioTips();
	cableGlow();
}

struct MemberWidget : ModuleWidget, HintSource {
	/** What the panel itself says, under the pointer where no part does:
	on the title, the key that opens the swap menu over it, and the chord
	that deletes from it; on the bracket, nothing, so the hand meeting it
	finds it as it stands, the mark and the RESET word, to drag the rig by
	(its keys, `G_BRACKET_DELETE` and its kin, are Rack's own on a module,
	read through `Hand` in Swap.hpp); elsewhere what a module's panel says of a place with no widget of its own
	(`partHinted`). Unpowered the hand meets no control
	(`unpowered`), so nothing but the title's keys, which still work, says a
	stroke: one rule for every module, the dark tooltip naming the control
	(`sayOwn`) and the line under it saying why (`NoAudioTips`). */
	const Hinted* hinted() final {
		static Hinted title;
		if (title.gestures.empty()) {
			title.gestures = {&G_BRACKET_SWAP, &G_SWAP_DELETE};
			title.hint = hintOf(title.gestures);
		}
		if (!APP || !APP->scene || !APP->scene->rack)
			return nullptr;
		const float y = APP->scene->rack->getMousePos().y - box.pos.y;
		if (y < mm2px(BRACKET_H))
			return nullptr;
		if (y >= mm2px(BRACKET_H) && y < mm2px(SCREEN_Y))
			return &title;
		return unpowered() ? nullptr : partHinted();
	}
	/** What a place on the panel with no widget of its own says, a margin
	of a screen; none by default. */
	virtual const Hinted* partHinted() { return nullptr; }
	/** The usual opening of a module's widget: the module, a panel of the
	usual width, its plate, and the screws and ground every panel has. */
	void open(Module* m, Widget* panel) {
		setModule(m);
		box.size = Vec(mm2px(PANEL_W), RACK_GRID_HEIGHT);
		addPanel(this, panel);
		addScrews(this);
	}
	/** Everything worked out once a frame (the runs, each module's ground,
	the run's picture) holds module widgets by pointer, so a widget going
	makes the frame a new one: deleted in a step, before the draw of the frame
	that had already sorted the runs, it would be drawn from the list it had
	left (found by a test host that draws after every step). */
	bool counted = false; // in `squeezeQuiet`'s count of our modules standing
	~MemberWidget() override {
		if (counted && --squeezeQuiet().members == 0)
			patchEnded();
		resetGroundMarks();
		forgetTips(module);
		forgetHint(this);
	}
	/** Every module's menu ends with two submenus the same on each, Atomic
	Help and then Atomic Global Settings, below a separator, after whatever the
	module sets for itself: its own items above the line, the plugin's below
	it. A module adding its own items calls this after them, on every path. */
	void appendContextMenu(ui::Menu* menu) override {
		menu->addChild(new ui::MenuSeparator);
		appendHelp(this, menu);
		appendSettings(this, menu);
	}
	void onHoverKey(const HoverKeyEvent& e) override {
		if (deleteRigAt(this, e) || duplicateRigAt(this, e))
			return;
		if (!unpowered())
			ModuleWidget::onHoverKey(e);
		else if (!toPowered(this, &Widget::onHoverKey, e)) {
			SetAside aside(this);
			ModuleWidget::onHoverKey(e);
		}
	}

	/* The unpowered face: the entire rig says plainly that there is no
	electricity. While the engine stands still (`engineSilent`) every module of ours draws
	its ground and nothing standing on it: the plate, its captions and the
	glass stay, and every digit, ghost, curve, lamp, playhead, fader and
	button goes, the hole it stood in black. What it keeps is what keeps its
	power: the static parts that are no ground (the panel, the tile, the
	bracket, the screws), the jacks, unlit, and what is marked `Unpowered`;
	a control with a face of its own while unpowered draws it (`DarkFace`).
	The hand meets only the same: a press, a drag, a scroll, a hover goes to
	a jack or the bracket under it, or else to the module as Rack's own
	plate, never to a control. Nothing a module holds changes, so on the
	frame the engine steps again the face is the one it left. One walk for
	every module, the drawing's and the hand's, so no module can be half
	dark; its per-module part is what a ground part paints while unpowered
	(a Qnt's roll keeps its lanes and loses its notes, `KeyCell::rollColor`)
	and a `DarkFace`. */
	bool unpowered() { return module && engineSilent(); }
	/** Whether `c` keeps its power unpowered. */
	static bool keepsPower(Widget* c) {
		if (castTo<GroundPart>(c))
			return false;
		return castTo<StaticPart>(c) || castTo<PortWidget>(c) || castTo<app::SvgScrew>(c) || castTo<Unpowered>(c);
	}
	/** Rack's `drawChild` for the unpowered walk: what keeps its power drawn
	as ever, a jack in the plain layer alone, its lit centre being the
	engine's; a ground part its ground; a `DarkFace` its own; and on down
	through everything else, which draws nothing itself, for the ground and
	the jacks standing in it. A screen keeps what stands on it clipped to its
	glass, as `Screen::mineOnly` does. */
	static void drawUnpowered(Widget* w, const DrawArgs& args, int layer) {
		for (Widget* c : w->children) {
			if (!c->isVisible() || !args.clipBox.intersects(c->box))
				continue;
			DrawArgs ca = args;
			ca.clipBox = args.clipBox.intersect(c->box);
			ca.clipBox.pos = ca.clipBox.pos.minus(c->box.pos);
			nvgSave(args.vg);
			nvgTranslate(args.vg, c->box.pos.x, c->box.pos.y);
			if (keepsPower(c)) {
				if (layer == 0)
					c->draw(ca);
				else if (!castTo<PortWidget>(c))
					c->drawLayer(ca, layer);
			}
			else {
				GroundPart* g = castTo<GroundPart>(c);
				if (g && g->isGround())
					paintGroundPart(c, g, ca, layer);
				if (DarkFace* d = castTo<DarkFace>(c)) {
					if (layer == 0)
						d->drawDark(ca);
				}
				else {
					if (castTo<Screen>(c))
						nvgIntersectScissor(args.vg, 0.f, 0.f, c->box.size.x, c->box.size.y);
					drawUnpowered(c, ca, layer);
				}
			}
			nvgRestore(args.vg);
		}
	}
	/** `ModuleWidget::draw` with the unpowered walk for its children: the
	scissor, a bypassed module's fade and the selection's red, and no CPU
	meter, there being no engine to measure. */
	void drawUnpowered(const DrawArgs& args) {
		nvgScissor(args.vg, RECT_ARGS(args.clipBox));
		if (module->isBypassed())
			nvgAlpha(args.vg, 0.33f);
		drawUnpowered(this, args, 0);
		if (APP->scene && APP->scene->rack && APP->scene->rack->isSelected(this)) {
			nvgBeginPath(args.vg);
			nvgRect(args.vg, 0.f, 0.f, box.size.x, box.size.y);
			nvgFillColor(args.vg, nvgRGBAf(1.f, 0.f, 0.f, 0.25f));
			nvgFill(args.vg);
			nvgStrokeWidth(args.vg, 2.f);
			nvgStrokeColor(args.vg, nvgRGBAf(1.f, 0.f, 0.f, 0.5f));
			nvgStroke(args.vg);
		}
		nvgResetScissor(args.vg);
	}
	/** A positional event handed, as Rack's recursion hands it, to what
	keeps its power under the pointer, wherever it stands in the tree (a
	TRG's jacks stand in its screen). Whether one took it. */
	template <class TEvent>
	static bool toPowered(Widget* w, void (Widget::*f)(const TEvent&), const TEvent& e) {
		for (auto it = w->children.rbegin(); it != w->children.rend() && e.isPropagating(); it++) {
			Widget* c = *it;
			if (!c->isVisible() || !c->box.contains(e.pos))
				continue;
			TEvent e2 = e;
			e2.pos = e.pos.minus(c->box.pos);
			if (keepsPower(c))
				(c->*f)(e2);
			else
				toPowered(c, f, e2);
		}
		return !e.isPropagating();
	}
	/** Every child hidden for as long as Rack's own handling of an event
	takes, so what is left is the module itself (its drag, its menu, its
	selection, its keys), and shown again; the ground's walk still counts
	them (`setAside`). */
	struct SetAside {
		std::vector<Widget*>& held = setAside();
		size_t from;
		SetAside(Widget* w) : from(held.size()) {
			for (Widget* c : w->children)
				if (c->isVisible()) {
					c->setVisible(false);
					held.push_back(c);
				}
		}
		~SetAside() {
			for (size_t i = from; i < held.size(); i++)
				held[i]->setVisible(true);
			held.resize(from);
		}
	};
#define MEMBER_UNPOWERED_EVENT(Event, On)                     \
	void On(const Event& e) override {                      \
		if (!unpowered())                                   \
			return ModuleWidget::On(e);                     \
		if (toPowered(this, &Widget::On, e))                \
			return;                                         \
		SetAside aside(this);                               \
		ModuleWidget::On(e);                                \
	}
	MEMBER_UNPOWERED_EVENT(HoverEvent, onHover)
	/** And a left press on the ground is held, so the glass stays the
	instrument rather than the plate, unpowered as powered (`FlatScreen`):
	a stroke on a dark screen neither moves a control nor the module. */
	void onButton(const ButtonEvent& e) override {
		if (!unpowered())
			return ModuleWidget::onButton(e);
		if (toPowered(this, &Widget::onButton, e))
			return;
		if (e.button == GLFW_MOUSE_BUTTON_LEFT && e.action == GLFW_PRESS)
			for (const GroundRect& g : groundOf(this))
				if (g.depth == 0 && g.lip && g.r.contains(e.pos)) {
					e.consume(nullptr); // taken, and nothing dragged
					return;
				}
		SetAside aside(this);
		ModuleWidget::onButton(e);
	}
	MEMBER_UNPOWERED_EVENT(HoverScrollEvent, onHoverScroll)
	MEMBER_UNPOWERED_EVENT(HoverTextEvent, onHoverText)
	MEMBER_UNPOWERED_EVENT(DragHoverEvent, onDragHover)
	MEMBER_UNPOWERED_EVENT(PathDropEvent, onPathDrop)
#undef MEMBER_UNPOWERED_EVENT
	/** Every widget in the subtree that is not static, hidden. Hiding rather
	than skipping, so Rack's own drawing (the scissor, the bypassed panel,
	the selection) is the stock one and only the children change. */
	static void standDownLive(Widget* w, std::vector<Widget*>& hid) {
		for (Widget* c : w->children) {
			if (!c->isVisible())
				continue;
			if (dynamic_cast<StaticPart*>(c)) {
				standDownLive(c, hid); // static, but its children may not be
				continue;
			}
			c->setVisible(false);
			hid.push_back(c);
		}
	}
	void drawLayers(const DrawArgs& args, bool wantLive, int layer) {
		std::vector<Widget*> hid;
		if (!wantLive)
			standDownLive(this, hid);
		if (layer < 0)
			ModuleWidget::draw(args);
		else
			ModuleWidget::drawLayer(args, layer);
		for (Widget* c : hid)
			c->setVisible(true);
	}
	void draw(const DrawArgs& args) override {
		if (unpowered())
			return drawUnpowered(args);
		drawLayers(args, dev().live, -1);
	}
	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer >= 0 && unpowered())
			return drawUnpowered(this, args, layer);
		if (layer != 1) {
			ModuleWidget::drawLayer(args, layer);
			return;
		}
		drawLayers(args, dev().liveLit, layer);
	}
	/** A dark control says it is dark in a tooltip: unpowered, the hand
	meets no control and the module itself is what is hovered, so the
	control under the pointer is found here, one path for every part of
	every module, and named (`DARK_TIP`); `NoAudioTips` adds why. A roll's
	row says it too: it keeps quiet powered only so as not to stand in the
	way of painting, and dark there is no painting to stand in the way of.
	The same tip says what the panel itself says on a lone module, its title
	band or a screen's margin, once the pointer has rested (`hintInTip`),
	the part having no tooltip of its own: one tip for the module's own
	surface. */
	HoverTip ownTip;
	static ParamWidget* darkAt(Widget* w, Vec pos) {
		for (auto it = w->children.rbegin(); it != w->children.rend(); it++) {
			Widget* c = *it;
			if (!c->isVisible() || !c->box.contains(pos) || keepsPower(c))
				continue;
			if (ParamWidget* p = dynamic_cast<ParamWidget*>(c))
				return p;
			if (ParamWidget* p = darkAt(c, pos.minus(c->box.pos)))
				return p;
		}
		return nullptr;
	}
	void sayOwn() {
		const bool mine = APP->event->getHoveredWidget() == this;
		ParamWidget* c = nullptr;
		if (mine && unpowered() && APP->scene && APP->scene->rack)
			c = darkAt(this, APP->scene->rack->getMousePos().minus(box.pos));
		engine::ParamQuantity* pq = c ? c->getParamQuantity() : nullptr;
		if (!mine || (!pq && !hintInTip)) {
			ownTip.tipHide();
			return;
		}
		const std::string said = pq ? pq->getLabel() + DARK_TIP : std::string();
		ownTip.tip ? ownTip.tipKeep(said) : ownTip.tipShow(said);
	}
	int ecoSeen = 0; // the plugin's Eco as I last gave it my module (`followEco`)
	/** Every frame the module names what it is now, in its tooltips, and
	makes the writes the engine asked for. */
	void step() override {
		if (module && !counted) {
			counted = true;
			squeezeQuiet().members++;
		}
		if (Member* m = dynamic_cast<Member*>(module)) {
			m->upgradeOlderSave(); // an older save's steps, once (Layouts.hpp)
			followEco(m, ecoSeen); // the plugin's Eco, never the save's
			m->retipAll();
			makeWrites(m);
		}
		hintFrame(); // the hovered part's gestures on our panels, once a frame
		keepManualMode(); // the Manual item opens in the panels' mode
		sayOwn();
		showTips(module); // the lesson after a rest, the essentials at once
		rackParts(); // the rack's and the scene's, looked for once a frame
#ifdef ATOMIC_DEV
		followTools(); // the tools plugin's DEV and PAL, once a frame
#endif
		ModuleWidget::step();
	}
};

/* The hint line: a part's hidden gestures shown on our own panels.

Rack's tooltips can be switched off in its View menu, and that switch is
the player's: we never override it. What a hand cannot guess, a modifier's
stroke, is shown instead on the panels, in a line of small letters while the
pointer is over the part, along the bracket of its rig (`HintPlace`), the
bracket's name giving way to it. A line longer than its place runs through it
as a ticker from the place's left (`HintLine`), and a bonded module's tooltip
says no gesture. A module standing alone has no bracket, and its title band
is too small for a line, so the same words go into the hovered part's own
tooltip, under its value, once the pointer has rested (`hintInTip`,
Words.hpp), its title band saying nothing. Always on: the hints are the
one place a hidden gesture is said, so there is no switch to lose them by,
and the keys a switch for them was once kept under in Atomic.json
(`hintBracket`, `hintRail`, `hintStrip`) are left there unread. Drawn in the
lit layer (`BracketHint`) by one member of the rig, the last the rack draws
of those the line crosses, so no neighbour's lit layer lies over it. */

/** Atomic Help, the first of the two submenus at the foot of every module's
menu, the same on each, under the module's own items, built here alone. Its
first item is the plugin's first lesson: a RIG to learn from the factory's
rigs, stood apart to the right of the rig the menu was opened on
(`spawnApart`, Swap.hpp), so a rig being built is never touched; a new RIG
shows the factory (`RigWidget::placeShowing`). On a RIG itself there is
nothing to spawn, and the item is a line saying where its factory rigs are.
Under a separator, the module's own page of the manual (its model's
`manualUrl`, kept in the panels' mode), each film that teaches it, started at
its own chapter (`filmsFor`, Manual.cpp, one table of films), then the way to
the plugin's website (the manifest's `pluginUrl`). */
inline void appendHelp(ModuleWidget* mw, ui::Menu* menu) {
	menu->addChild(createSubmenuItem("Atomic Help", "", whileStanding(mw, [](ModuleWidget* w, ui::Menu* sub) {
		if (w->model == modelRig)
			sub->addChild(createMenuLabel("Factory rigs: Load factory rig above, or the factory icon on the screen, then the arrows"));
		else
			sub->addChild(createMenuItem("Spawn RIG to learn from factory presets", "",
			                             whileStanding(w, [](ModuleWidget* o) { spawnApart(o, modelRig); })));
		sub->addChild(new ui::MenuSeparator);
		const std::string page = w->model->manualUrl;
		sub->addChild(createMenuItem(w->model->slug + " in the manual", "", [page] { system::openBrowser(page); }));
		for (const FilmLink& f : filmsFor(w->model->slug))
			sub->addChild(createMenuItem("Tutorial: " + f.title, f.from, [f] { system::openBrowser(f.url); }));
		sub->addChild(createMenuItem("Official website", "", [] { system::openBrowser(pluginInstance->pluginUrl); }));
	})));
}
/** The user's mouse sensitivity, one factor for every screen and pie, a
slider standing first in Atomic Global Settings, its own words saying it is
the mouse's. */
// The slider travels in octaves, 1 in its middle, so a quarter of it
// either way halves or doubles the speed; its number shows the factor.
struct MouseSensitivityQuantity : Quantity {
	void setValue(float v) override {
		mouseSensitivity() = math::clamp(std::exp2(v), MOUSE_SENSITIVITY_LO, MOUSE_SENSITIVITY_HI);
		saveMouseSensitivity();
	}
	float getValue() override { return std::log2(mouseSensitivity()); }
	float getMinValue() override { return std::log2(MOUSE_SENSITIVITY_LO); }
	float getMaxValue() override { return std::log2(MOUSE_SENSITIVITY_HI); }
	float getDefaultValue() override { return 0.f; }
	float getDisplayValue() override { return mouseSensitivity(); }
	void setDisplayValue(float d) override {
		if (d > 0.f)
			setValue(std::log2(d));
	}
	std::string getLabel() override { return "Mouse sensitivity"; }
	std::string getUnit() override { return "x"; }
	int getDisplayPrecision() override { return 2; }
};
struct MouseSensitivitySlider : ui::Slider {
	MouseSensitivitySlider() {
		quantity = new MouseSensitivityQuantity;
		box.size.x = 220.f;
	}
	~MouseSensitivitySlider() { delete quantity; }
};
inline void appendMouseSensitivity(ui::Menu* menu) {
	menu->addChild(new MouseSensitivitySlider);
}

/** The Optimizer, Eco in the code: in Atomic Global Settings under the mouse's sensitivity,
the one switch a user has over the engine's trades of exactness for CPU. It
is the plugin's, not a patch's: set on any module, it holds for every Atomic
module in every patch, so a rig loaded is played as the machine is set.
Every module of ours has the item, a RIG and a GAP included; nothing here
names a module, so a new one has it by being a `MemberWidget`. A build
without Eco (`ECO_BUILT`) has none at all.

The switch is on unless the user has turned it off, and off lasts for this
patch alone: it is held in memory and saved nowhere, Rack starts with it on,
and the end of the patch (`patchEnded`, the same moment the bracket's
warning comes back) turns it on again, so a switch-off made by accident and
forgotten never reaches the next patch. The keys an earlier dev build kept
it under in Atomic.json, `optimizer` and the experimental `eco`, are unread.

The options (Eco.hpp, `ECO_OPTIONS`) are no user's: no menu shows them, and
they stand at their defaults, held here in memory and saved nowhere. This
struct is the one place they are set from, `setEcoOpt` for one or
`setEcoOpts` for the whole word, for a troubleshooting module in the tools
plugin (tools/, read once a frame by `followTools`, Follow.hpp, as the DEV's
switches are), which would write what its switches say through them; a
member takes them up as it takes the switch (`followEco`). `epoch` moves at
every change, so each member takes it up once and never polls. */
struct EcoSettings {
	bool on = true;
	EcoOpts opts = 0; // each bit an option moved off its default
	int epoch = 1;
};
inline EcoSettings& ecoSettings() {
	static EcoSettings s;
	return s;
}
/** A member takes the plugin's Optimizer up whenever it has moved, and once
when it first steps, over whatever a save of it carried. */
inline void followEco(Member* m, int& seen) {
	if (!ECO_BUILT || seen == ecoSettings().epoch)
		return;
	seen = ecoSettings().epoch;
	const EcoSettings& s = ecoSettings();
	for (int o = 0; o < ECO_OPTION_COUNT; o++)
		m->carryEcoOpt((EcoOpt)o, ((s.opts & ecoBit((EcoOpt)o)) != 0) != ECO_OPTION[o].byDefault);
	m->carryEco(s.on);
}
inline void setEco(bool on) {
	EcoSettings& s = ecoSettings();
	if (on == s.on)
		return;
	s.on = on;
	s.epoch++;
}
/** This patch is over (`squeezeQuiet`): what was chosen for it alone ends,
the warning's quiet and an Optimizer turned off. */
inline void patchEnded() {
	squeezeQuiet().on = false;
	setEco(true);
}
/** An option's state, its default turned over where its bit is set; and
setting it, for every member at once, saved nowhere. */
inline bool ecoOptOf(EcoOpt o) { return ((ecoSettings().opts & ecoBit(o)) != 0) != ECO_OPTION[o].byDefault; }
inline void setEcoOpts(EcoOpts opts) {
	EcoSettings& s = ecoSettings();
	if (opts == s.opts)
		return;
	s.opts = opts;
	s.epoch++;
}
inline void setEcoOpt(EcoOpt o, bool on) {
	const EcoOpts opts = ecoSettings().opts;
	setEcoOpts(on != ECO_OPTION[o].byDefault ? opts | ecoBit(o) : opts & ~ecoBit(o));
}
inline void appendEco(ui::Menu* menu) {
	if (!ECO_BUILT)
		return;
	menu->addChild(tipBoolMenuItem(
	    "Optimizer",
	    "Lighter on the CPU, for every Atomic module. Keep it on; off is only for debugging, or if it is suspect, "
	    "and lasts until the next patch.",
	    [] { return ecoSettings().on; }, [](bool on) { setEco(on); }));
}
/** Atomic Global Settings, the second submenu at the foot of every module's
menu, the same on each: what holds for every Atomic module at once, saved
in no module and no patch. The mouse's sensitivity first, then the Optimizer, with
no line explaining what global means. Anything plugin-wide goes in here and
never on one module's menu; the GAP's skin is the one exception, chosen
where it is seen, on any GAP's own menu, and the RIG's folder, being where
the RIG loads from, stands beside its loads. */
inline void appendSqueezeQuiet(ui::Menu* menu); // below, with the warning
inline void appendSettings(ModuleWidget* mw, ui::Menu* menu) {
	menu->addChild(createSubmenuItem("Atomic Global Settings", "", [](ui::Menu* sub) {
		appendMouseSensitivity(sub);
		appendEco(sub);
		appendSqueezeQuiet(sub);
	}));
}

/** The bracket's height and where its line stands: the letters' middle on the
bracket's middle, clear of the bolts at each end. */
const float HINT_BRACKET_H = RACK_GRID_WIDTH;
/** The baseline of letters `size` tall, their middle on the bracket's. */
inline float hintBracketBase(float size) { return HINT_BRACKET_H / 2.f + size * 0.36f; }
const float HINT_BRACKET_BASE = hintBracketBase(HintLine::SIZE);
const float HINT_BRACKET_CLEAR = mm2px(5.08f);
/** The ground under a line, beyond its ink at each end. */
const float HINT_PAD = mm2px(1.f);

/** Where a module's hint line stands, in its own pixels: `lo..hi` the
stretch its ink may take, `base` its baseline, its ground `top` and `h`
tall, and `faceL..faceR` the face laid over what the line replaces while it
is up: the bracket, between the bolts, the face from clear of one bolt's mark
to clear of the other's, the grip running from 5.2 mm to 4.8 mm short of the
ends (`paintBracket`). A module standing alone has none. */
struct HintPlace {
	float lo = 0.f, hi = 0.f;
	float base = 0.f;
	float top = 0.f, h = 0.f;
	float faceL = 0.f, faceR = 0.f;
};
inline bool hintPlaceOf(ModuleWidget* mw, HintPlace& p) {
	if (!mw)
		return false;
	float x0, w;
	if (!rigSpan(mw, x0, w))
		return false;
	const float bolt = mm2px(2.54f) + ATOM_R + mm2px(0.3f);
	p.lo = x0 + HINT_BRACKET_CLEAR;
	p.hi = x0 + w - HINT_BRACKET_CLEAR;
	p.base = HINT_BRACKET_BASE;
	p.top = 1.f;
	p.h = HINT_BRACKET_H - 2.f;
	p.faceL = x0 + bolt;
	p.faceR = x0 + w - bolt;
	return true;
}

/** What the panels show of the hovered part this frame: the module it
stands on, its place, and the line laid out in that module's own pixels. */
struct HintNow {
	ModuleWidget* mw = nullptr;
	HintPlace place;
	HintLine line;
	ModuleWidget* by = nullptr; // which member paints it (`hintPainter`)
	double since = 0.0; // when the part was first hovered, for the ticker
	/** Seconds since then, nought in a traced frame, which is written down
	to be compared and so is taken before the ticker moves. */
	double held() const { return trace::recording() ? 0.0 : frameNow() - since; }
};
inline HintNow& hintNow() {
	static HintNow h;
	return h;
}
/** The warning on the bracket while Rack's View > Smart Rearrangement is off
(`settings::squeezeModules`): without it a module dropped into a rig does
not push its neighbours aside, so building a rig fights the hand. It takes
the name's place while the bracket has nothing else to say: the hint line's
idle content, laid out and painted by the same `HintLine`, in red, in the
plugin's heaviest cut (`blockFont`) and nearly twice the hints' size
(`SQUEEZE_WARNING_SIZE`), on a patch of the bracket's face that hides the
name and the grip under it. Where the sentence fits it is centred where the
name stands and never moves; where it does not, WARNING stands still at the
place's left and the rest runs beside it as the hint line's ticker, still
for its first seconds and then through and back, so a rig of any size says
the whole and says first that it is a warning. A line hovered on the rig
puts the bracket in its hint state and covers it; it is back the frame the
line goes. RESET under the pointer or answering a press has the name's place
over it, and its breath stands down while the warning is up; NO AUDIO, the
louder word, has it too. Rack tells nobody when a setting changes, so the
idle face reads it as it draws, one bool beside the drawing it does anyway;
laid out once a frame for each rig while it is up, under the rig's first
member. */
const char* const SQUEEZE_WARNING_HEAD = "WARNING:";
const char* const SQUEEZE_WARNING_REST =
    "VCV Menu > View > Smart Rearrangement is OFF (recommended ON when using Atomic)";
// As large as the bracket's 15 px holds with a descender clear of its foot:
// at the hints' size it was too small to be seen.
const float SQUEEZE_WARNING_SIZE = 12.5f;
struct BracketWarning {
	FrameId at;
	HintPlace place;
	HintLine line; // the whole sentence where it fits, else WARNING alone
	HintLine rest; // the rest, ticking beside WARNING, where it does not
	ModuleWidget* by = nullptr; // which member paints it, as `HintNow::by`
	double since = 0.0;         // when it went up on this rig, for the ticker
	/** Seconds since then, nought in a traced frame, as `HintNow::held`. */
	double held() const { return trace::recording() ? 0.0 : frameNow() - since; }
	float left() const { return line.left(); }
	float right() const { return rest.ticking() ? rest.right() : line.right(); }
};
inline std::map<const ModuleWidget*, BracketWarning>& bracketWarnings() {
	static std::map<const ModuleWidget*, BracketWarning> by; // by the run's first member
	return by;
}
/** When the warning went up on each rig, by its first member. Kept apart
from the layouts, which go every frame with the runs (`runsMade` moves each
frame), or the ticker's clock would start afresh every frame and never pass
its dwell. */
inline std::map<const ModuleWidget*, double>& warningSince() {
	static std::map<const ModuleWidget*, double> by;
	return by;
}
inline void forgetWarning(ModuleWidget* mw) {
	warningSince().erase(mw);
	std::map<const ModuleWidget*, BracketWarning>& all = bracketWarnings();
	for (auto it = all.begin(); it != all.end();)
		it = it->first == mw || it->second.by == mw ? all.erase(it) : std::next(it);
}
inline void forgetHint(ModuleWidget* mw) {
	if (hintBracketFront() == mw)
		hintBracketFront() = nullptr;
	if (hintNow().mw == mw || hintNow().by == mw)
		hintNow() = HintNow();
	forgetWarning(mw);
}

/** The member that paints a line from `x0` to `x1` in `mw`'s pixels: of
those it crosses, the last the rack draws, so no lit layer of a neighbour's
drawn after it lies over a letter. */
inline ModuleWidget* hintPainter(ModuleWidget* mw, float x0, float x1) {
	ModuleWidget* by = mw;
	const std::vector<ModuleWidget*>* run = runOf(mw);
	if (!run || !APP->scene || !APP->scene->rack)
		return by;
	const float a0 = mw->box.pos.x + x0, a1 = mw->box.pos.x + x1;
	for (Widget* c : APP->scene->rack->getModuleContainer()->children) {
		ModuleWidget* o = dynamic_cast<ModuleWidget*>(c);
		if (!o || o->box.pos.x >= a1 || o->box.pos.x + o->box.size.x <= a0)
			continue;
		if (std::find(run->begin(), run->end(), o) != run->end())
			by = o;
	}
	return by;
}

/** Once a frame, from the first of our widgets to step: the part under the
pointer, or being dragged, its hint, and how much of it its place can show. */
inline void hintFrame() {
	static FrameId at;
	const FrameId now = frameId();
	if (!(now != at))
		return;
	at = now;
	HintNow& h = hintNow();
	h = HintNow();
	hintBracketFront() = nullptr;
	hintInTip = nullptr;
	if (!APP || !APP->event || !APP->window || !APP->window->vg)
		return;
	// The pointer decides:
	// what is under it, and what is being dragged only where nothing under
	// it says anything, the pointer having strayed off the part mid-stroke.
	Widget* pw = nullptr;
	const Hinted* hq = hintedOf(APP->event->getHoveredWidget(), pw);
	if (!hq || hq->hint.empty())
		hq = hintedOf(APP->event->getDraggedWidget(), pw);
	MemberWidget* mw = dynamic_cast<MemberWidget*>(pw);
	if (HintSource* hs = !mw ? dynamic_cast<HintSource*>(pw) : nullptr)
		mw = dynamic_cast<MemberWidget*>(hs->hintsFor());
	if (!mw && pw)
		mw = pw->getAncestorOfType<MemberWidget>();
	static const Hinted* was = nullptr;
	static ModuleWidget* wasOn = nullptr;
	static double since = 0.0;
	if (!hq || hq->hint.empty() || !mw) {
		was = nullptr;
		return;
	}
	if (hq != was || mw != wasOn) {
		was = hq;
		wasOn = mw;
		since = frameNow();
	}
	// Alone, no line: the title band is too small for one, so the part's own
	// tooltip says the hint once the pointer has rested (`hintInTip`).
	float x0, w;
	if (!rigSpan(mw, x0, w)) {
		if (learning())
			hintInTip = hq;
		return;
	}
	h.since = since;
	h.mw = mw;
	NVGcontext* vg = APP->window->vg;
	std::shared_ptr<Font> font = APP->window->uiFont;
	// The part's middle in my pixels, through the rack for a source that
	// stands outside me (`hintsFor`).
	Widget* rack = APP->scene ? APP->scene->rack : nullptr;
	float cx = pw == mw || pw->isDescendantOf(mw) || !rack
	               ? pw->getRelativeOffset(pw->box.size.div(2.f), mw).x
	               : pw->getRelativeOffset(pw->box.size.div(2.f), rack).x - mw->getRelativeOffset(Vec(), rack).x;
	if (hintPlaceOf(mw, h.place)) {
		// A fine stroke's readout first, so it is never what does not fit:
		// on the line of the part it is dragged on, or of the module it is
		// dragged in, where the widget dragged stands over the part hovered
		// (a QNT's reshaping catch over its keys, `QntShaper::say`).
		const Hand::Readout& r = Hand::readoutNow();
		const bool readout = r.by && !r.text.empty() && r.by == APP->event->getDraggedWidget() &&
		                     (pw == r.by || const_cast<Widget*>(r.by)->isDescendantOf(mw));
		h.line.layout(vg, font, readout ? r.text + "\n" + hq->hint : hq->hint, h.place.lo, h.place.hi, cx);
	}
	if (h.line.pieces || h.line.ticking()) {
		h.by = hintPainter(mw, h.line.left() - HINT_PAD, h.line.right() + HINT_PAD);
		// The bracket of the rig the line is up on is in its hint state.
		hintBracketFront() = runOf(mw)->front();
	}
}

/** The warning of the rig `front` leads, in `front`'s pixels, or null. */
inline const BracketWarning* warningOf(ModuleWidget* front) {
	if (settings::squeezeModules || squeezeQuiet().on || !front || engineSilent() || !APP->window || !APP->window->vg) {
		// Down: the next time it goes up, its ticker starts from its dwell.
		warningSince().clear();
		return nullptr;
	}
	std::map<const ModuleWidget*, BracketWarning>& all = bracketWarnings();
	static uint64_t made = 0;
	if (made != runsMade()) {
		made = runsMade();
		all.clear();
	}
	const double since = warningSince().emplace(front, frameNow()).first->second;
	BracketWarning& wn = all[front];
	const FrameId now = frameId();
	if (now != wn.at) {
		wn = BracketWarning();
		wn.at = now;
		wn.since = since;
		float x0, w;
		std::shared_ptr<Font> font = blockFont();
		wn.line.size = wn.rest.size = SQUEEZE_WARNING_SIZE;
		if (font && rigSpan(front, x0, w) && hintPlaceOf(front, wn.place)) {
			wn.place.base = hintBracketBase(SQUEEZE_WARNING_SIZE);
			const BracketName name(x0, w);
			NVGcontext* vg = APP->window->vg;
			const std::string whole = std::string(SQUEEZE_WARNING_HEAD) + " " + SQUEEZE_WARNING_REST;
			wn.line.layout(vg, font, whole, wn.place.lo, wn.place.hi, (name.left + name.right) / 2.f);
			if (wn.line.ticking()) {
				// WARNING still at the left, the rest a word's space on.
				wn.line.layout(vg, font, SQUEEZE_WARNING_HEAD, wn.place.lo, wn.place.hi, wn.place.lo);
				nvgSave(vg);
				nvgFontFaceId(vg, font->handle);
				nvgFontSize(vg, SQUEEZE_WARNING_SIZE);
				const float space = nvgTextBounds(vg, 0.f, 0.f, "W W", nullptr, nullptr) -
				                    nvgTextBounds(vg, 0.f, 0.f, "WW", nullptr, nullptr);
				nvgRestore(vg);
				const float from = wn.line.right() + space;
				if (wn.line.pieces && from < wn.place.hi)
					wn.rest.layout(vg, font, SQUEEZE_WARNING_REST, from, wn.place.hi, from);
				else // a place too short even for WARNING: the whole runs
					wn.line.layout(vg, font, whole, wn.place.lo, wn.place.hi, wn.place.lo);
			}
			wn.by = hintPainter(front, wn.left() - HINT_PAD, wn.right() + HINT_PAD);
		}
	}
	return wn.by ? &wn : nullptr;
}

/** The painter of the hint lines, one on every module, in the lit layer:
the one `hintFrame` chose for a line draws it, in the hovered module's
pixels, the scissor taken off as the bracket's own words take it. */
struct BracketHint : TransparentWidget, Unpowered {
	/** The hint state (`hintState`): a face over what the line replaces,
	the bracket's grip and name between the bolts, which stay. Painted by the member that paints the line, before it, or with no
	line on this rig by the first of the run. While RESET speaks it paints
	its own patch over the name, so the face here leaves the name's stretch
	to it. */
	void cover(NVGcontext* vg, ModuleWidget* mine) {
		const std::vector<ModuleWidget*>* run = runOf(mine);
		HintPlace p;
		if (!run || !hintState(run->front()) || !hintPlaceOf(mine, p))
			return;
		ModuleWidget* front = run->front();
		const HintNow& h = hintNow();
		const bool lineHere = h.by && std::find(run->begin(), run->end(), h.mw) != run->end();
		if ((lineHere ? h.by : front) != mine)
			return;
		bool reset = false;
		for (Widget* c : front->children)
			if (BracketReset* rs = castTo<BracketReset>(c))
				reset = reset || rs->speaking();
		nvgSave(vg);
		nvgResetScissor(vg);
		nvgBeginPath(vg);
		if (reset) {
			float x0, w;
			rigSpan(mine, x0, w);
			const BracketName name(x0, w);
			const float n0 = name.left - mm2px(1.f), n1 = name.right + mm2px(1.f);
			nvgRect(vg, p.faceL, p.top, n0 - p.faceL, p.h);
			nvgRect(vg, n1, p.top, p.faceR - n1, p.h);
		}
		else
			nvgRect(vg, p.faceL, p.top, p.faceR - p.faceL, p.h);
		nvgFillPaint(vg, bracketFace(vg));
		nvgFill(vg);
		nvgRestore(vg);
	}
	/** The warning (`warningOf`), by the member chosen to paint it, while no
	line has the bracket; red in the lit layer as NO AUDIO is, so it stays
	bright when the room darkens. */
	void warn(NVGcontext* vg, ModuleWidget* mine) {
		const std::vector<ModuleWidget*>* run = runOf(mine);
		if (!run || hintState(run->front()))
			return;
		ModuleWidget* front = run->front();
		const BracketWarning* wn = warningOf(front);
		if (!wn || wn->by != mine)
			return;
		// RESET hovered or answering a press has the name's place.
		for (Widget* c : front->children)
			if (BracketReset* rs = castTo<BracketReset>(c)) {
				bool lit, o;
				float pf;
				if (rs->speaking(lit, o, pf) && (lit || pf > 0.f))
					return;
			}
		nvgSave(vg);
		nvgResetScissor(vg);
		nvgTranslate(vg, front->box.pos.x - mine->box.pos.x, front->box.pos.y - mine->box.pos.y);
		std::shared_ptr<Font> bold = blockFont();
		const double t = wn->held();
		wn->line.paint(vg, bold, wn->place.base, SCHEME_RED, bracketFace(vg), wn->place.top, wn->place.h, HINT_PAD, t);
		if (wn->rest.ticking())
			wn->rest.paint(vg, bold, wn->place.base, SCHEME_RED, bracketFace(vg), wn->place.top, wn->place.h, HINT_PAD, t);
		nvgRestore(vg);
	}
	void drawLayer(const DrawArgs& args, int layer) override {
		const HintNow& h = hintNow();
		ModuleWidget* mine = dynamic_cast<ModuleWidget*>(getParent());
		if (layer != 1 || !mine)
			return;
		NVGcontext* vg = args.vg;
		const float room = settings::rackBrightness;
		cover(vg, mine);
		std::shared_ptr<Font> font = APP->window->uiFont;
		if (!font)
			return;
		warn(vg, mine);
		if (!h.mw || h.by != mine)
			return;
		nvgSave(vg);
		nvgResetScissor(vg);
		nvgTranslate(vg, h.mw->box.pos.x - mine->box.pos.x, h.mw->box.pos.y - mine->box.pos.y);
		// On the place's own face, darkened with the room as the plate is.
		h.line.paint(vg, font, h.place.base, dimmed(HINT_WORDS, room),
		             bracketFace(vg), h.place.top,
		             h.place.h, HINT_PAD, h.held());
		nvgRestore(vg);
	}
};
inline void addBracketHint(ModuleWidget* w) {
	BracketHint* r = new BracketHint;
	r->box.size = w->box.size;
	w->addChild(r);
}
/** The switch that quiets the warning (`squeezeQuiet`), in Atomic Global
Settings while the warning applies, Smart Rearrangement being off, and
gone once it is on. It holds for this patch alone, so a user who keeps the
setting off says so again in every new patch, and one who turned it off by
accident is told again. */
// Hidden until a user asks for it: the warning is the one nag, and a way to quiet it waits for a need.
constexpr bool SQUEEZE_QUIET_OFFERED = false;
inline void appendSqueezeQuiet(ui::Menu* menu) {
	if (!SQUEEZE_QUIET_OFFERED || settings::squeezeModules)
		return;
	menu->addChild(tipBoolMenuItem(
	    "Suppress the Smart Rearrangement warning in this patch",
	    "Hides the red warning on the bracket until a new patch is started or opened. Smart Rearrangement "
	    "(View menu) is recommended on with Atomic.",
	    [] { return squeezeQuiet().on; }, [](bool on) { squeezeQuiet().on = on; }));
}

} // namespace rig

// The rest of the run, each in a header of its own standing on this one:
// how it is painted, how it is edited, and the engine's writes made as the
// hand's. They define what the bracket and MemberWidget above declare ahead.
#include "Ground.hpp"
#include "Swap.hpp"
#include "Writes.hpp"
