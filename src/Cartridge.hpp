// Atomic, a VCV Rack plugin. Copyright (C) 2026 Jakub Ciupinski.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Member.hpp"
#include "Arc.hpp"
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

/** The cartridge: a member of its kind's block (a CV, a Qnt, an Atn, a
Trg or a CRV) with the peer chain, the evaluate template (prepare, act, shape,
publishJack), who reads its block, the Poly's feed, the preview hold, and
the published half its screens read. */

namespace rig {

/** The most playheads one block registers (`addLane`): each a lane with
its colour, its light and its halo, one for every channel a cable can carry,
so a poly cable's channel n always names a lane of its own. */
constexpr int MAX_LANES = PORT_MAX_CHANNELS;
/** The lanes a member's screen is told of (`packLanes`), four bits of colour
each in one word: past them a playhead plays and is not drawn. */
constexpr int MAX_DRAWN_LANES = 7;
/** A bit a lane. */
using LaneBits = uint16_t;
static_assert(MAX_LANES <= 16, "LaneBits holds a bit a lane");

/** What the Seqs walking a member route into it (`MemberFace::route`), kept a
lane each, so every Seq's word stands until that Seq changes it: two Seqs
walking one block of Qnts or Atns, one with a cable in its IN and one
without, wrote one shared switch, and whichever woke last won it, so the
gated rig (only the first Seq woken) and the ungated one (both, the second
last) parted. What the member plays is the
sum of the lanes routing it, added in lane order so it never depends on
which Seq woke first, as many voices as the widest, a mono lane held across
the others' voices as an Atn holds a mono route; one lane alone is that
lane's volts exactly. A parse keeps it, on trust, as it keeps a CV's word
(`Atn::settle`): the router speaks at the Seq's wake, after mine, so a parse
that forgot it would play my first wake after it unrouted, a click of one
sample on my jack and on whatever gathers it. Over the finished parse the
lanes no Seq was dealt are forgotten (`keepDealt`), and each lane dealt is
replaced by the first word its Seq says, at the first wake every node of a
fresh parse is at; the same word again moves nothing. */
struct Routed {
	LaneBits on = 0; // a bit per lane routing me
	/** A lane's word: how many voices, and their volts. */
	struct Lane {
		int n = 0;
		float v[PORT_MAX_CHANNELS] = {};
	};
	// Every lane's word, a kilobyte at sixteen lanes, kept out of line: held
	// inline it pushed every field after it a kilobyte on in every cartridge,
	// and a rig of Qnts that routes nothing ran half again slower for it.
	std::unique_ptr<Lane[]> lanes{new Lane[MAX_LANES]()};
	int n = 1;                     // the sum's voices
	float v[PORT_MAX_CHANNELS] = {}; // the sum
	bool any() const { return on != 0; }
	/** Lane `lane`'s word, `to` routing `k` voices of `volts` or not;
	whether the sum changed. A Seq past the last lane routes nothing, as it
	stands on nothing it could light. */
	bool take(int lane, bool to, const float* volts, int k) {
		if (lane < 0 || lane >= MAX_LANES)
			return false;
		k = clamp(k, 1, PORT_MAX_CHANNELS);
		const LaneBits bit = (LaneBits)(1u << lane);
		if (to == ((on & bit) != 0) && (!to || (k == lanes[lane].n && std::equal(volts, volts + k, lanes[lane].v))))
			return false;
		on = to ? (LaneBits)(on | bit) : (LaneBits)(on & ~bit);
		lanes[lane].n = k;
		std::copy(volts, volts + k, lanes[lane].v);
		sum();
		return true;
	}
	/** Over a finished parse, `dealt` lanes walking me: the words of the
	lanes past them, which no Seq will say again, forgotten. */
	void keepDealt(int dealt) {
		const LaneBits keep = dealt >= MAX_LANES ? on : (LaneBits)(on & ((1u << std::max(dealt, 0)) - 1u));
		if (keep == on)
			return;
		on = keep;
		sum();
	}
	void clear() { on = 0; }

private:
	/** The lanes routing, lowest first, by their bits alone. */
	void sum() {
		n = 1;
		for (unsigned m = on; m; m &= m - 1)
			n = std::max(n, lanes[__builtin_ctz(m)].n);
		bool first = true;
		for (unsigned m = on; m; m &= m - 1) {
			const Lane& l = lanes[__builtin_ctz(m)];
			for (int c = 0; c < n; c++) {
				const float x = l.n == 1 ? l.v[0] : c < l.n ? l.v[c] : 0.f;
				v[c] = first ? x : v[c] + x;
			}
			first = false;
		}
	}
};

/** What each lane has fired for its reader's serial of steps begun, so a
landing re-aimed inside its window with no step begun fires nothing that
lane already fired for that serial, as the reader's own jack does not (one
pulse, one decision): a Trg's rings' own jacks and a step's TRG alike. */
struct Strikes {
	uint32_t began[MAX_LANES] = {};
	int fired[MAX_LANES] = {};
	/** Of the bits `m` lane `lane` strikes for serial `b`, re-aimed where
	`again`, those that fire. */
	int take(int lane, int m, uint32_t b, bool again) {
		const int l = clamp(lane, 0, MAX_LANES - 1);
		const bool same = began[l] == b;
		if (again && same)
			m &= ~fired[l];
		fired[l] = same ? fired[l] | m : m;
		began[l] = b;
		return m;
	}
};

/** A step's output jack, as its variant says while a Seq steps the member
(`Cartridge::writeStepJack`): OUT the value, as standing alone; TRG a
trigger as a playhead lands on the step, one channel a playhead, channel n
playhead n as JUMP numbers them. */
enum StepOut { STEP_OUT, STEP_TRG, STEP_OUTS };
/** A step's IN jack, as its variant says while a Seq steps the member
(`Cartridge::hearJumps`): SET the cable sets the step, as standing alone;
JUMP a trigger sends the Seq's playhead to this step, the cable lent and
carrying no value. */
enum StepIn { STEP_SET, STEP_JUMP, STEP_INS };

/** A cartridge: a member of its kind's block, the peer chain; acting when
nobody has claimed it, which is shaping the window of what stands to its right
if it is a shaper, and whatever its own jack does with its own cable. It never
takes anything arriving from its left as its input: the rig carries no signal.
Subclasses prepare, shape, act and publish their jack. */
struct Cartridge : Member, MemberFace {
	manifest::Id row; // my row of the manifest, which an Atn in OUT changes at the parse
	float out = 0.f;     // what it makes of nothing arriving, for its jack
	// For the screen, written once per sample so a draw never sees halves.
	// Both of these are read by screens, so they follow the three-pass rule:
	// worked out in the wake as plain fields, handed over in publishReads.
	// Stored as they were computed, they would run a pass ahead of the colour
	// and the lanes a screen reads beside them, and a frame drawn in between
	// would see a module un-dim before the playhead that un-dimmed it.
	bool actingWork = true;
	std::atomic<bool> actingNow{true};
	int shownColorWork = -1; // the same, as this wake's publish worked it out
	std::atomic<int> shownColorNow{-1};
	std::atomic<uint32_t> readersPacked{0}; // count in the low 4 bits, then 4 bits per colour
	// The playhead lanes over my whole block: how many Seqs walk it, which
	// colour each lane wears, and which lanes are standing on me right now.
	// Count in the low 4 bits, then a lit bit per lane from bit 4, then a
	// 4-bit colour per lane from bit 11, then a halo bit per lane from bit
	// 39, and bit 46 for a lane past the drawn ones lit here (`UNDRAWN_LIT`).
	// The count is the block's, the same on every member, and so are the
	// slots while every lane fits; past seven, the slots are this member's
	// own, the lanes standing on it as `chooseSlots` picks them, so a poly
	// cable's ghosts never push a Seq's playhead off.
	std::atomic<uint64_t> lanesPacked{0};
	static constexpr uint64_t UNDRAWN_LIT = (uint64_t)1 << 46;
	static_assert(39 + MAX_DRAWN_LANES <= 46, "the halo bits end before UNDRAWN_LIT");
	// And how strongly each lane's playhead stands here, where a Seq in Fade
	// weighs two members of the block (`weigh`): nine bits a lane from bit
	// 9 x lane, how far it is dimmed in 255ths, nought full, and whether its
	// halo is dimmed with its line. Nought, every lane full, is every
	// playhead undimmed. Two words, so published with the lanes
	// under a generation counter, odd while being written, whenever either
	// this wake's or the last's is not nought (`packLanes`).
	std::atomic<uint64_t> weightsPacked{0};
	std::atomic<uint32_t> lanesGen{0};
	uint64_t weightsWas = 0;
	uint64_t lanesSeen = 0, weightsSeen = 0; // the UI's last whole copy
	// The cable in the cartridge's own jack, read every sample so an
	// audio-rate signal gets through; what a lone member makes of it is
	// the member's business.
	JackWatch cv;
	/** Whether I carry a signal of my own as a Seq's step, or only my
	setting: a cable in my jack, or what an Atn's lit arrow takes. What a
	Seq's OUT says it gives over Atns (`Seq::atnCarry`). */
	virtual bool carriesSignal() { return cv.live(); }
	// The mouse held on the screen, for a Seq's preview.
	std::atomic<bool> touched{false};
	/** A hand on one of my screens, from the UI: held for a Seq's preview,
	and the rig woken to hear it. */
	void touch() {
		touched.store(true, std::memory_order_relaxed);
		wake();
	}
	// The pointer resting on a Qnt, for a Seq's preview alone: a Qnt
	// previews on hover as well as under a hand.
	std::atomic<bool> hovered{false};
	void hover() {
		hovered.store(true, std::memory_order_relaxed);
		wake();
	}
	int64_t holdUntil = -1; // frame until which the hold lasts
	int64_t hoverUntil = -1; // and the hover

	// The window and the Poly slots, found by name once: a Trg has no window,
	// so the index is the kind's and not the family's, and minus one where
	// the kind has none.
	int sWindow = -1, sPoly = -1;
	explicit Cartridge(manifest::Id id) : row(id) {
		sWindow = slotNamed("window");
		sPoly = slotNamed("poly");
	}
	/** Whether `poly` is the Poly that feeds me: the nearest to my left. */
	bool fedBy(const Member* poly) { return sPoly >= 0 && at(sPoly) == poly; }

	/** A press on a screen holds for a tenth of a second, and the moment it
	ends is a change like any other: the only thing here the rig cannot see
	as a jack or a param, so it is the only thing the hold subscribes for.
	The press itself arrives as a poke from the widget that wrote it. */
	bool wantsTick() final { return busy() || trigs.any() || pulsesTick(); }
	/** What asks the tick besides a pulse: a member's own (its glides, its
	meter) beside the press and the hover. */
	virtual bool busy() { return holdUntil >= 0 || hoverUntil >= 0; }
	/** A member's own pulses beside its step's (a Trg's rings): whether any
	stands, and the first frame one of them moves by itself. */
	virtual bool pulsesTick() { return false; }
	virtual int64_t pulsesNext(int64_t frame) { return INT64_MAX; }
	/** A member's own sample, after mine. */
	virtual bool sample(const ProcessArgs& args) { return false; }
	/** Each sample: the base, then the member's own; and with Eco's sleep
	(`ECO_SLEEP`), where a pulse standing is the only thing that asks the
	tick, a rest until the first of them moves, a fall being an event as a
	rise is, so a pulse a gate pie holds long keeps no rig awake. Nothing
	standing, no rest: the tick is not asked at all; and IN heard for JUMP
	hears every sample, so it never rests. */
	bool everySample(const ProcessArgs& args) final {
		const bool woke = baseSample(args) | sample(args);
		const bool onlyPulses = (trigs.any() || pulsesTick()) && !busy() && !cv.lent && stepIn() != STEP_JUMP;
		restUntil = !woke && onlyPulses && ecoOn(ECO_SLEEP) ? std::max(std::min(trigs.next(), pulsesNext(args.frame)), args.frame + 1) : 0;
		return woke;
	}
	bool baseSample(const ProcessArgs& args) {
		// A step's jacks cost a test each where their variants are off: no
		// pulse high, and IN neither in JUMP nor lent to it, where
		// `hearJumps` would only find nothing to hear (`jumpHigh` is
		// nought whenever the cable is not lent).
		tickStepJack(args);
		bool ended = (cv.lent || stepIn() == STEP_JUMP) && hearJumps(args);
		if (holdUntil >= 0 && args.frame >= holdUntil) {
			holdUntil = -1;
			ended = true;
		}
		if (hoverUntil >= 0 && args.frame >= hoverUntil) {
			hoverUntil = -1;
			ended = true;
		}
		return ended;
	}
	/** The readers' colours, unpacked for a draw. Returns how many. */
	int readers(int* cols) {
		uint32_t p = relaxed(readersPacked);
		int n = p & 0xf;
		for (int i = 0; i < n; i++)
			cols[i] = (p >> (4 + 4 * i)) & 0xf;
		return n;
	}
	/** The playheads to draw on this member, line and halo apart: every
	lane lit here or anchored here, in lane order, with whether its line
	stands here (the step playing) and whether its halo does (the walk's own
	step, before a phase turn). With no turn the two are the same lanes, both
	on. Returns how many. */
	int playheadLanes(int* cols, bool* line, bool* halo, float* lineK = nullptr, float* haloK = nullptr) {
		// A whole copy of the lanes and their weights, or the last one.
		for (int attempt = 0; attempt < 4; attempt++) {
			const uint32_t g0 = lanesGen.load(std::memory_order_acquire);
			if (g0 & 1)
				continue;
			const uint64_t lp = relaxed(lanesPacked), wp = relaxed(weightsPacked);
			std::atomic_thread_fence(std::memory_order_acquire);
			if (relaxed(lanesGen) == g0) {
				lanesSeen = lp;
				weightsSeen = wp;
				break;
			}
		}
		const uint64_t p = lanesSeen, wts = weightsSeen;
		const int n = (int)(p & 0xf);
		int m = 0;
		for (int i = 0; i < n; i++) {
			const bool l = (p >> (4 + i)) & 1, h = (p >> (39 + i)) & 1;
			if (!l && !h)
				continue;
			cols[m] = (int)((p >> (11 + 4 * i)) & 0xf);
			line[m] = l;
			halo[m] = h;
			// The strength: full, exactly one, where nothing dims it.
			const int dim = (int)((wts >> (9 * i)) & 0xff);
			const float k = dim == 0 ? 1.f : (float)(255 - dim) / 255.f;
			if (lineK)
				lineK[m] = k;
			if (haloK)
				haloK[m] = (wts >> (9 * i + 8)) & 1 ? k : 1.f;
			m++;
		}
		return m;
	}
	// ---- A step's jacks ------------------------------------------------------
	// A member whose output jack has variants under a Seq says which jack and
	// which param (`stepJacks`); standing alone, or past every Seq, the jack is
	// its OUT as ever, the param kept for when a Seq steps it again.
	int stepOutJack = -1, stepOutParam = -1;
	void stepJacks(int jack, int outParam) {
		stepOutJack = jack;
		stepOutParam = outParam;
	}
	/** Whether a Seq steps my block, as the parse dealt the lanes; and, for a
	screen, as the last wake published them. */
	bool stepped() const { return nlanes > 0; }
	bool steppedNow() const { return (relaxed(lanesPacked) & 0xf) > 0; }
	/** The variant of the output jack in force: the param's, an integer at
	its source, while a Seq steps me, OUT otherwise. And the same for a
	screen. */
	int stepOut() const { return stepped() ? stepOutSet() : STEP_OUT; }
	int stepOutShown() const { return steppedNow() ? stepOutSet() : STEP_OUT; }
	int stepOutSet() const {
		return stepOutParam >= 0 ? clamp(wholeOf(params[stepOutParam].value), 0, STEP_OUTS - 1) : STEP_OUT;
	}
	// The pulses, one a playhead, lane n's standing by my gate pie over the
	// pulse the Seq striking me fires (`Seq::fireFrames`), so a step no pulse
	// is high on asks nothing of a sample.
	Gates<MAX_LANES> trigs = Gates<MAX_LANES>::keepingLongest(); // a step's trigger always kept the later fall
	Strikes stepStrikes;
	/** The jack written whole as the variant says, from the triggers as they
	stand: at a publish, a strike, a preview and a trigger's end alike, so
	whichever comes last in a sample is the jack. Under TRG it is a channel
	a playhead walking my block, channel n the lane the parse numbered n,
	which is the playhead a poly cable's channel n jumps (`walkedBy`): one
	Seq, one channel. Under OUT it writes nothing, the member's own publish
	being the jack. */
	void writeStepJack() {
		if (stepOut() != STEP_OUT)
			writeTriggers();
	}
	/** The same, the variant known to be TRG. */
	void writeTriggers() {
		if (stepOutJack < 0)
			return;
		Output& o = outputs[stepOutJack];
		const int n = std::max(nlanes, 1);
		o.setChannels(n);
		for (int c = 0; c < n; c++)
			o.setVoltage((trigs.mask() >> c) & 1 ? TRIG_VOLTS : 0.f, c);
	}
	/** A member's publish: whether the variant wrote the jack, so the
	member writes its OUT only where it did not. */
	bool stepJackWrites() {
		if (stepOut() == STEP_OUT) {
			trigs.clear(); // a pulse left over from a Seq gone or a variant turned
			return false;
		}
		writeTriggers();
		return true;
	}
	/** Lane `lane`'s pulse fired by `f`, standing by my gate pie; a rest
	said before it is over, as the pulse moves on its own now. */
	void fireStep(int lane, const Fire& f) {
		if (lane < 0 || lane >= nlanes)
			return;
		written();
		trigs.fireOne(lane, f, gatePercent());
		restUntil = 0;
		writeStepJack();
	}
	void struck(int lane, int sub, const Fire& f, uint32_t began, bool again, bool held, bool cycles) override {
		if (stepOut() == STEP_OUT || !stepStrikes.take(lane, 1, began, again))
			return;
		fireStep(lane, f);
	}
	void previewed(int lane, const Fire& f) override {
		if (stepOut() != STEP_OUT)
			fireStep(lane, f);
	}
	// The IN jack's variant, the same way: SET standing alone or past every
	// Seq, the param kept.
	int stepInParam = -1;
	void stepIns(int inParam) { stepInParam = inParam; }
	int stepInSet() const {
		return stepInParam >= 0 ? clamp(wholeOf(params[stepInParam].value), 0, STEP_INS - 1) : STEP_SET;
	}
	int stepIn() const { return stepped() ? stepInSet() : STEP_SET; }
	int stepInShown() const { return steppedNow() ? stepInSet() : STEP_SET; }
	// In JUMP, a trigger on any channel of IN: the channels standing high (a
	// Schmitt trigger a bit each, TRIG_LOW and TRIG_HIGH, low while no cable
	// is lent, so a cable that arrives already high is an edge).
	uint16_t jumpHigh = 0;
	// The Seqs walking me, told at the parse (`walkedBy`), each with the
	// playhead a poly cable's channel addresses, and the jumps heard for each
	// and not yet taken, a bit a walker. A jump is an ask of the Seq, as its
	// own reset is: heard, it marks the Seq for a whole wake and waits for a
	// whole walk to take it (`takeJump`), so a wake the Seq makes for its
	// ramp alone, a glide, BLEP's tail, a block of CRVs, can never let it
	// pass. Kept as a stamp of the frame it rose on, it was lost on every
	// such wake, and a self-patched jump always arrives on one.
	tree::Node* walkers[MAX_LANES] = {};
	int walkerLane[MAX_LANES] = {};
	int nwalkers = 0;
	LaneBits jumpWaiting = 0;
	/** At the parse, after `addLane`: `seq` walks me as playhead `lane`,
	counted from nought as the rig numbers them, -1 past the last. */
	void walkedBy(tree::Node* seq, int lane) {
		if (nwalkers >= MAX_LANES)
			return;
		walkers[nwalkers] = seq;
		walkerLane[nwalkers++] = lane;
	}
	/** Whether a step my pulses are a share of is known (`Member::clocksSteps`):
	a Seq walking me knows its own, so standing alone, or walked by none
	that is driven, I know none. */
	bool stepKnown() const {
		for (int i = 0; i < nwalkers; i++)
			if (static_cast<const Member*>(walkers[i])->clocksSteps)
				return true;
		return false;
	}
	/** On every sample my IN moves, and on every stir, which a variant
	turned and a parse both are: the cable lent while JUMP is in force, the
	watch table built again to hear every channel of it, and the rises
	taken, a mono cable's for every playhead and a poly one's channel n for
	playhead n. Whether a trigger rose, to wake the rig. */
	bool hearJumps(const ProcessArgs& args) {
		const bool lend = stepIn() == STEP_JUMP;
		if (lend != cv.lent) {
			cv.lent = lend;
			bumpWiring(); // `channelsHeard` moved
		}
		if (!lend || !cv.cabled()) {
			jumpHigh = 0;
			return false;
		}
		const int n = std::max(cv.port->getChannels(), 1);
		uint16_t high = 0;
		for (int c = 0; c < n; c++) {
			const float v = cv.port->getVoltage(c);
			if ((jumpHigh >> c) & 1 ? v > TRIG_LOW : v >= TRIG_HIGH)
				high |= (uint16_t)(1u << c);
		}
		const uint16_t rose = high & ~jumpHigh;
		jumpHigh = high;
		if (!rose)
			return false;
		for (int i = 0; i < nwalkers; i++) {
			const int l = walkerLane[i];
			if (n == 1 || (l >= 0 && l < PORT_MAX_CHANNELS && ((rose >> l) & 1))) {
				jumpWaiting |= (LaneBits)(1u << i);
				walkers[i]->markJump();
			}
		}
		return true;
	}
	/** Whether a jump waits here for `seq`, taking it. */
	bool takeJump(const tree::Node* seq) {
		for (int i = 0; i < nwalkers; i++)
			if (walkers[i] == seq && ((jumpWaiting >> i) & 1)) {
				jumpWaiting &= (LaneBits) ~(1u << i);
				return true;
			}
		return false;
	}
	/** The jack's channels a member listens to on IN: a JUMP's every one. */
	int jumpHeard(int own) const { return cv.lent ? PORT_MAX_CHANNELS : own; }
	/** A cable in my jack carrying its value, for a screen: lent to JUMP, it
	carries none. */
	std::atomic<bool> lentNow{false};
	bool pluggedNow() { return fedJack().cabled() && !relaxed(lentNow); }

	/** The channels my jack means, its own `own` under OUT (`channelsMeant`). */
	int stepWidth(int own) const { return stepOut() == STEP_TRG ? std::max(nlanes, 1) : own; }
	/** The pulses fallen, or risen where owed, on their frames. */
	void tickStepJack(const ProcessArgs& args) {
		if (trigs.any() && trigs.tick(args.frame))
			writeStepJack();
	}

	// ---- The graph ---------------------------------------------------------
	// Two slots every kind but the Trg has: the peer of my own kind, claimed,
	// a block being a chain of them at distance one; and the shaper my window
	// arrives through. A member claimed by its peer or by a playhead stands
	// down, passing the window through; the rightmost of an unwalked block
	// acts. The peer is the first slot of every kind; the window is found by
	// name, because a Trg has none.
	enum { S_PEER = 0 };
	ROW_SLOT_IS(M_QNT, S_PEER, "peer");
	ROW_SLOT_IS(M_CV, S_PEER, "peer");
	ROW_SLOT_IS(M_ATN, S_PEER, "peer");
	ROW_SLOT_IS(M_TRG, S_PEER, "peer");
	ROW_SLOT_IS(M_CRV, S_PEER, "peer");
	ROW_SLOT_IS(M_OUT, S_PEER, "peer"); // a lit Atn: its peer makes it one of a block a Seq walks
	ROW_SLOT_IS(M_VCA, S_PEER, "peer");
	Sealed winIn, winOut;
	int nlanes = 0;      // playheads walking my block, registered at build
	int laneColor[MAX_LANES] = {};
	bool laneLit[MAX_LANES] = {};
	bool laneBase[MAX_LANES] = {}; // the walk's own step before a phase turn, for the halo
	uint8_t laneDim[MAX_LANES] = {}; // a fade's weight, how far dimmed in 255ths, nought full (`weigh`)
	bool laneDimHalo[MAX_LANES] = {}; // and the halo dimmed with the line
	bool laneGhost[MAX_LANES] = {}; // a poly channel's playhead, not a Seq's own (`addLane`)
	// The lane each drawn slot shows this wake, -1 for none (`packLanes`).
	int8_t slotLane[MAX_DRAWN_LANES] = {-1, -1, -1, -1, -1, -1, -1};
	Routed routed; // what the Seqs walking me route into me, a lane each
	// What this wake makes of the screens, kept plain until it is published.
	// Two colours and not one: `colorWork` is what the cartridge made of the
	// signal reaching it, which is its own and survives a wake it sits out,
	// and `colorRead` is the colour of whoever read it, which is a reader's
	// and is dropped at the top of every wake for the readers to write
	// afresh. The gate is why they are two: a cartridge the gate leaves out
	// does not run to write its own back.
	uint32_t readersWork = 0;
	int colorWork = -1;
	int colorRead = -1;
	/** The colour a member shows with nobody reading it and nothing of the
	rig's passing through it: the unread yellow for most, and a Qnt's own,
	one a Qnt counted along the rig, so quantizers standing side by side
	say at a glance that they are not one thing. */
	virtual int restColor() const { return -1; }
	bool heldNow = false; // the mouse is held on me, for a preview
	bool hoveredNow = false; // the pointer rests on me, a Qnt, for a preview alone

	const std::vector<tree::SlotDecl>& declarations() const override { return manifest::decls(row); }
	uint32_t announce() override { return manifest::spec(row).traits; }
	int manifestId() const override { return (int)row; }

	/** The peer touching me on the left, or null: the block is the chain of
	these, the slot reaching no farther than one. */
	Cartridge* peer() { return static_cast<Cartridge*>(at(S_PEER)); }
	/** The block a reader walks, from its rightmost member `right` along the
	peer chain, at most `most` of it, leftmost first. */
	static void blockFrom(Member* right, int most, std::vector<Cartridge*>& out) {
		out.clear();
		for (Cartridge* c = static_cast<Cartridge*>(right); c && (int)out.size() < most; c = c->peer())
			out.push_back(c);
		std::reverse(out.begin(), out.end());
	}
	/** Who uses my window or my value, as they have said (`usedBy`), kept
	by who they are; before any has spoken since the parse, the parse's word
	that something reads my window or takes my value. */
	struct User {
		const void* by;
		bool on;
	};
	static constexpr int MAX_USERS = 16;
	User users[MAX_USERS];
	int nusers = 0;
	void usedBy(const void* by, bool on) override {
		int i = 0;
		while (i < nusers && users[i].by != by)
			i++;
		if (i < nusers && users[i].on == on)
			return;
		if (i == nusers) {
			if (nusers == MAX_USERS)
				return;
			nusers++;
		}
		users[i] = {by, on};
		written();
		wake();
	}
	bool usedNow() const {
		if (nusers == 0)
			return (told() & (tree::TOLD_WINDOW | tree::TOLD_BLOCK)) != 0;
		for (int i = 0; i < nusers; i++)
			if (users[i].on)
				return true;
		return false;
	}
	int useTold = -1; // what I last told my own window's child, as a holder
	void settle() override {
		nusers = 0;
		useTold = -1;
		nlanes = 0;
		nwalkers = 0;
		jumpWaiting = 0;
		// `routed` is kept through the parse (`Routed`, `parsed`).
		// Whoever fed me is settling too, and feeds me again if still there.
		feedSeen = false;
		unfeed();
	}
	/** A Poly with a cable in IN sets the members to its right from that
	cable, the mirror of `bundle`: as many channels as the member would
	bundle, taken in rig order, each set as though it had arrived in the
	member's own jack. Returns how many were taken. The Poly stands to my left
	and runs first, and I read it through my poly slot, so a change in its
	cable wakes me in the same pass and nothing needs poking. The default is
	the one jack most members have; a Trg takes its gates. An Atn takes a
	channel counted among the Atns alone, and shapes the windows of the
	members after it besides, so a channel fed to a CV after it is scaled as
	its own jack would be. Pulled, not pushed: at the top of my evaluate I ask
	the Poly for its channels (`feedOut`) and take mine, at the offset the
	members it feeds before me add up to (`fedBefore`, found at the parse,
	their widths read live since a Trg's rings can change without one).
	Nothing writes into a node to its right. */
	virtual int feed(const float* v, int n) {
		if (n < 1)
			return 0;
		fedJack().feed(v[0]);
		return 1;
	}
	virtual void unfeed() { fedJack().unfeed(); }
	/** Whether a Poly feeds my jack, as the last wake left it: what a screen
	or a tooltip reads, never the jack's own working `fed`, which the audio
	thread writes as it pulls the feed. */
	std::atomic<bool> fedNow{false};
	std::atomic<float> fedVNow{0.f};
	/** A cable in my jack or a Poly feeding it, for the screens: the cable
	is Rack's port, the feed the published one. */
	bool jackLiveNow() { return relaxed(fedNow) || pluggedNow(); }
	/** And the voltage my jack holds, the same way (`JackWatch::get`). */
	float jackNow() {
		JackWatch& j = fedJack();
		return pluggedNow() ? sane(j.port->getVoltage()) : relaxed(fedNow) ? relaxed(fedVNow) : 0.f;
	}
	/** The one jack a Poly's channel stands in for. */
	virtual JackWatch& fedJack() { return cv; }
	/** How many of a Poly's channels I take: the one jack, or a Trg's rings. */
	virtual int feedWidth() { return 1; }
	/** The param that says a hand has set my Poly's channel aside, a CV's
	OWN, minus one where nothing can be: a new cable in my Poly's IN puts it
	back to nought (`PolyWidget::giveBack`). */
	virtual int setAsideParam() { return -1; }
	/** A Poly offers me channels this wake, whether I follow them or set
	them aside by hand (`pullFeed`), and the same as the last wake published
	it, for the screens. */
	bool feedSeen = false;
	std::atomic<bool> feedSeenNow{false};
	bool offeredNow() { return relaxed(feedSeenNow); }
	/** Fed by a Poly and following it, for a screen: the feed published and
	no cable of my own over it; a member set aside by hand never is, its feed
	being refused. A Trg says so of its rings. */
	virtual bool followingNow() { return relaxed(fedNow) && !pluggedNow(); }
	std::vector<Cartridge*> fedBefore; // the members my Poly feeds before me, in rig order
	int feedAt = -1; // the first channel of the Poly I took this wake, minus one for none
	bool feederCabled = false; // my Poly has a cable in IN this wake, whether or not it reached me
	void pullFeed() {
		takeFeed();
		letGoOfHand();
	}
	/** A member set aside by hand (`setAsideParam`) whose channels go, its
	Poly's cable pulled, its channels fewer than it reaches or the Poly gone,
	lets go of the hand: the param goes back to nought, posted (`postWrite`)
	as the feed's own let-go is, so the channels returning are followed again
	and nothing remembers a feed that is not there. Only once the member has
	been seen set aside over a live feed, so a patch loading, its cables
	arriving a wake after its modules, keeps the hand. The values it plays
	stay as the hand left them. */
	bool handOverFeed = false;
	void letGoOfHand() {
		const int own = setAsideParam();
		const bool setAside = own >= 0 && params[own].getValue() > 0.5f;
		if (setAside && feedSeen)
			handOverFeed = true;
		else if (setAside && handOverFeed) {
			handOverFeed = false;
			postWrite(own, 0.f, "lose the feed", feederCabled);
		}
		else
			handOverFeed = false;
	}
	/** A cable let go leaves its param where it held it: the travel it last
	gave is written into the param, one undo, as the engine writes anything
	(`postWrite`), and read in the param's place until the write lands. The
	param moving off where it stood at the letting go, the write landing or a
	hand, ends that. A Poly's feed let go, its cable pulled, the Poly gone or
	my channel gone from it, is a cable of mine let go too, as though the Poly
	were sixteen unseen cables, so the param keeps what the channel last gave;
	while the feed is still there my hand set it aside, and the stroke stands.
	A CV's fader and a CRV's start keep what their cable left alike. */
	struct CableLeft {
		bool wasLive = false, wasFedOnly = false;
		float liveTravel = 0.5f, letGo = -1.f, letGoFrom = 0.f;
		/** The travel the param is owed, read in its place until it lands. */
		bool owed() const { return letGo >= 0.f; }
		/** The cable holds the param, or what it left is owed: no glide. */
		bool holding() const { return wasLive || owed(); }
	};
	void keepWhatTheCableLeft(CableLeft& k, int param, bool live) {
		const float p = params[param].getValue();
		if (live) {
			k.wasLive = true;
			k.wasFedOnly = !cv.plugged();
			k.letGo = -1.f;
			return;
		}
		// Lent to JUMP, the cable is still there and set nothing: the hand's
		// setting stands, and nothing is kept.
		if (cv.lent) {
			k.wasLive = false;
			k.letGo = -1.f;
			return;
		}
		if (k.wasLive && k.wasFedOnly && feedSeen) {
			k.wasLive = false;
			k.letGo = -1.f;
		}
		else if (k.wasLive) {
			k.wasLive = false;
			k.letGo = k.liveTravel;
			k.letGoFrom = p;
			// A feed whose Poly still has its cable lost my channel: the
			// patch performing, not a hand pulling a cable.
			const bool performed = k.wasFedOnly && feederCabled;
			postWrite(param, k.letGo, k.wasFedOnly ? "lose the feed" : "keep the value", performed);
		}
		else if (k.letGo >= 0.f && p != k.letGoFrom)
			k.letGo = -1.f;
	}
	void takeFeed() {
		if (sPoly < 0)
			return;
		Member* p = at(sPoly);
		const float* v = nullptr;
		// The cable alone, offered to the CVs and Trgs, which count among
		// themselves; a Poly's channels are taken by no Atn but the OUT
		// strips after it, readers.
		const int n = p ? p->feedOut(v) : -1;
		const bool cabled = n >= 0;
		int k = 0;
		for (Cartridge* c : fedBefore)
			k += c->feedWidth();
		feedAt = -1;
		feederCabled = cabled;
		feedSeen = n >= 0 && k < n && feedWidth() > 0;
		if (feedSeen) {
			feedAt = k;
			feed(v + k, n - k);
		}
		else
			unfeed();
	}
	const Sealed* windowOut() override { return (traits & tree::T_SHAPER) ? &winOut : nullptr; }
	/** Whose window I take: my window slot's, the nearest shaper to my left,
	whatever it serves. An Atn replaces what the Atn before it left
	(`shapeAtn`) and the window passes through a Qnt, so there is nothing to
	look past. */
	Member* windowChild() override { return at(sWindow); }

	// ---- Who reads my block: what the block was told. A reader's slot tells
	// the rightmost member what it is to the reader (a Seq's steps), a Poly
	// or a Mix tells every member it gathers, and the peer slot passes its
	// walkers on down the block (`tree::TOLD_RELAYED`).
	/** Whether anything reads my block at all, a Poly included. */
	bool readByAny() const { return (told() & tree::TOLD_BLOCK) != 0; }
	void parsed(const tree::Left& left, int pass) override {
		if (pass == 0) {
			routed.keepDealt(nlanes);
			fedBefore.clear();
			if (Member* p = at(sPoly))
				for (int i = p->place + 1; i < place; i++) {
					Cartridge* c = dynamic_cast<Cartridge*>(left[i]);
					if (c && c->fedBy(p))
						fedBefore.push_back(c);
				}
		}
	}
	/** The window arriving: my window source's lane, or plain. */
	const Sealed& windowArriving() {
		Member* c = windowSource();
		const Sealed* m = c ? c->laneOut() : nullptr;
		return m ? *m : Sealed::none();
	}
	bool holding() override { return heldNow; }
	bool previewing() override { return heldNow || hoveredNow; }
	int addLane(int col, bool across, bool ghost) override {
		if (nlanes >= MAX_LANES)
			return -1;
		laneColor[nlanes] = col;
		laneGhost[nlanes] = ghost;
		laneLit[nlanes] = false;
		laneBase[nlanes] = false;
		return nlanes++;
	}
	/** Whether a playhead is standing on me this wake: a lane of mine is
	lit, drawn or past the drawn ones. A claimed member is not acting on the
	rig, but the one a playhead stands on is the one the rig is hearing, so
	it shows live. */
	bool underPlayhead() const {
		const uint64_t p = relaxed(lanesPacked);
		return ((p >> 4) & 0x7f) != 0 || (p & UNDRAWN_LIT) != 0;
	}
	/** What every screen of a member asks before it dims itself: acting on
	the rig, or standing under a playhead. One rule, one place. */
	bool liveNow() const { return relaxed(actingNow) || underPlayhead(); }
	/** The lanes my drawn slots show this wake, into `slotLane`, in lane
	order. Where the block's lanes all fit, each is its own slot, as ever.
	Past that, of the lanes lit or haloed here, every Seq's own playhead is
	chosen first, then the poly channels' ghosts while room is left, each
	in lane order; so a second Seq's playhead is never pushed off by a
	first's poly heads, and ghosts are culled only on a member holding more
	than the slots. Returns whether a lit lane was left out. */
	bool chooseSlots() {
		if (nlanes <= MAX_DRAWN_LANES) {
			for (int s = 0; s < MAX_DRAWN_LANES; s++)
				slotLane[s] = (int8_t)(s < nlanes ? s : -1);
			return false;
		}
		LaneBits chosen = 0;
		int n = 0;
		bool left = false;
		for (int pass = 0; pass < 2; pass++)
			for (int i = 0; i < nlanes; i++) {
				if (laneGhost[i] != (pass == 1) || !(laneLit[i] || laneBase[i]))
					continue;
				if (n < MAX_DRAWN_LANES) {
					chosen |= (LaneBits)(1u << i);
					n++;
				} else
					left = left || laneLit[i];
			}
		int s = 0;
		for (int i = 0; i < nlanes; i++)
			if (chosen & (1u << i))
				slotLane[s++] = (int8_t)i;
		for (; s < MAX_DRAWN_LANES; s++)
			slotLane[s] = -1;
		return left;
	}
	/** The count stays the block's lanes up to the slots, the same on every
	member; each slot carries its chosen lane's colour, light, halo and
	weight, and a slot with none is dark. */
	void packLanes() {
		uint64_t lanes = 0, weights = 0;
		const int drawn = std::min(nlanes, MAX_DRAWN_LANES);
		const bool left = chooseSlots();
		for (int s = 0; s < MAX_DRAWN_LANES; s++) {
			const int i = slotLane[s];
			if (i < 0)
				break;
			lanes |= (uint64_t)clamp(laneColor[i], 0, MAX_COLORS - 1) << (11 + 4 * s);
			if (laneLit[i])
				lanes |= (uint64_t)1 << (4 + s);
			if (laneBase[i])
				lanes |= (uint64_t)1 << (39 + s);
			weights |= ((uint64_t)laneDim[i] | (laneDimHalo[i] ? 0x100u : 0u)) << (9 * s);
		}
		lanes |= (uint64_t)drawn;
		if (left)
			lanes |= UNDRAWN_LIT;
		// Nothing weighed now or last time: the lanes alone, one word.
		if (weights == 0 && weightsWas == 0) {
			lanesPacked.store(lanes, std::memory_order_relaxed);
			return;
		}
		{
			Writing<uint32_t> both(lanesGen);
			lanesPacked.store(lanes, std::memory_order_relaxed);
			weightsPacked.store(weights, std::memory_order_relaxed);
		}
		weightsWas = weights;
	}
	/** A Seq in Fade weighing its playhead on me (`Seq::soundStep`): lane
	`lane` stands here at strength `k`, nought to one, its halo too where
	`halo`. Unweighed, a lane is full. */
	void weigh(int lane, float k, bool halo) {
		written();
		if (lane < 0 || lane >= nlanes)
			return;
		laneDim[lane] = (uint8_t)(255 - wholeOf(clamp(k, 0.f, 1.f) * 255.f));
		laneDimHalo[lane] = halo;
	}
	void clearReads() override {
		for (int i = 0; i < nlanes; i++) {
			laneLit[i] = laneBase[i] = false;
			laneDim[i] = 0;
			laneDimHalo[i] = false;
		}
		readersWork = 0;
		colorRead = -1;
	}
	/** Everything a screen of mine reads, handed over at once. See
	`publishReads` in Tree.hpp for why it is not done as it is worked out. */
	void publishReads() override {
		packLanes();
		stepKnownNow.store(stepKnown(), std::memory_order_relaxed);
		readersPacked.store(readersWork, std::memory_order_relaxed);
		shownColorWork = colorRead >= 0 ? colorRead : colorWork >= 0 ? colorWork : restColor();
		shownColorNow.store(shownColorWork, std::memory_order_relaxed);
		actingNow.store(actingWork, std::memory_order_relaxed);
		fedNow.store(fedJack().fed && !fedJack().lent, std::memory_order_relaxed);
		lentNow.store(cv.lent, std::memory_order_relaxed);
		fedVNow.store(fedJack().fedV, std::memory_order_relaxed);
		// Lent to JUMP, no channel is offered to follow or set aside.
		feedSeenNow.store(feedSeen && !fedJack().lent, std::memory_order_relaxed);
	}
	/** A reader's colour on me: the leftmost, the first to write, owns it. */
	void readBy(int col) override {
		written();
		uint32_t p = readersWork;
		int n = p & 0xf;
		if (n < 7)
			p |= (uint32_t)clamp(col, 0, MAX_COLORS - 1) << (4 + 4 * n++);
		readersWork = (p & ~0xfu) | (uint32_t)n;
		if (colorRead < 0)
			colorRead = col;
	}
	void read(int lane, int col, int value) override {
		readBy(col);
		if (lane >= 0 && lane < nlanes)
			laneLit[lane] = true;
	}
	void anchor(int lane, int sub) override {
		written();
		if (lane >= 0 && lane < nlanes)
			laneBase[lane] = true;
	}
	const tree::Node* quantOf() override { return winIn->quantNode; }

	/** The subclass's state from the window arriving, handed under its seal:
	a Qnt's scale, a CV's map. */
	virtual void prepare(const Sealed& win, const ProcessArgs& args) {}
	/** The window transform of a shaper; nothing for a source. */
	virtual void shape(Mapping& m) {}
	/** The same on a fresh window, as though nothing stood to my left: an
	Atn's range laid again by a keyboard of the same lane. */
	virtual void shapeAfresh(Mapping& m) { shape(m); }
	/** What I make of `s` as a reader's step, or for a source the value put
	on it, returning what the jack shows, in semitones. The only signal a
	member is ever handed is a reader's cable, through `sound`; on its own
	wake it is handed none, and a transforming member returns what nought
	would become. */
	virtual float act(Signal& s, int color, int* value) { return 0.f; }
	/** The jack, from `out` and whatever the subclass keeps. */
	virtual void publishJack() {}

	int channelsOut(float* v) override { return bundle(v); }
	/** Whether a reader has claimed the block I stand in: a Seq took me, or took a peer whose chain runs back through me. Standing in a
	block claims every member but the last for the peer chain whether or not
	anything reads the block, and that is the difference this asks about. */
	bool claimedByReader() const { return tree::walked(told()); }

	/** A press on a screen holds for a moment, for a Seq's preview, and a
	hover the same: read at every wake of mine, whichever evaluate runs. */
	void takeHand(const ProcessArgs& args) {
		if (taken(touched))
			holdUntil = args.frame + (int64_t)(0.1f * args.sampleRate);
		heldNow = holdUntil >= 0 && args.frame < holdUntil;
		if (!heldNow)
			holdUntil = -1;
		if (taken(hovered))
			hoverUntil = args.frame + (int64_t)(0.1f * args.sampleRate);
		hoveredNow = hoverUntil >= 0 && args.frame < hoverUntil;
		if (!hoveredNow)
			hoverUntil = -1;
	}
	void evaluate(const ProcessArgs& args) override {
		pullFeed();
		winIn.take(windowArriving());
		prepare(winIn, args);
		takeHand(args);
		// What I make of nothing arriving, for my jack; and, acting, the
		// window I hand to my right.
		const bool acting = acts();
		Signal none;
		int value = -1;
		out = act(none, -1, &value);
		winOut.take(winIn);
		if (acting && shapes())
			shape(winOut.edit());
		actingWork = acting;
		colorWork = -1;
		publishJack();
	}
	/** Whether an acting member shapes the window at all this wake: every one
	does, whatever is in its jacks, since a cable never takes a module out of
	the rig. Kept as the one place a member could say
	otherwise, which only a statement from what holds it may justify. */
	virtual bool shapes() { return true; }
	/** Whether I act, my jack my own and the window mine to shape: unclaimed,
	or claimed only by what says its claim leaves me acting (an Atn beside a
	VCA, `Atn::acts`). */
	virtual bool acts() { return !claimed(); }
	/** The one rule for a Qnt with a cable in its own jack: the jack is what
	the member makes of the cable, and the screen lights in the first colour.
	A cable is an act, so a Qnt claimed by its block or walked by a Seq still
	quantizes its own cable, never sitting deaf with a cable in it. */
	bool ownCable() {
		if (!cv.live())
			return false;
		colorWork = std::max(restColor(), 0);
		actingWork = true;
		return true;
	}
	/** A reader's step. A transforming member is handed the reader's cable
	as `sig`, or sounds its own cable where the reader has none: a Seq over
	a block of Atns each fed a signal is a sequential switch, the step being
	that Atn's cable at that Atn's top. A source sets itself from its cable
	in `act` already. */
	void sound(int sub, const Signal& sig, int col, Sound& o) override { soundSignal(sub, sig, col, o); }
	/** The same, saying whether a signal was sounded at all, the reader's or
	my own cable's, for a Qnt, which sounds its keyboard where there was
	none. */
	bool soundSignal(int sub, const Signal& sig, int col, Sound& o) {
		o.takeWindow(winIn);
		Mapping& win = o.editWindow();
		shape(win);
		// A quantizer a reader walks hands on the reader's colour with its
		// scale, for the boxes of the steps it quantizes.
		if (traits & tree::T_QNT)
			win.quantColor = col;
		Signal s = sig;
		if (!s.present && cv.live() && !(traits & tree::T_SOURCE))
			s.setVolts(cv.get(), col, *Sealed::none());
		o.semis = act(s, col, &o.value);
		// A Qnt handed a signal sounds the note it snapped the signal to,
		// which `quantStage` made an integer and returned as a float, so the
		// round is exact; never its own note, which under a cable in ROUTE
		// would light C whatever played.
		o.note = (traits & tree::T_QNT) && s.present ? noteActed(o.semis) : litSemis(sub);
		o.band = litBand(sub);
		if (o.band != NO_BAND)
			o.volts = s.present ? s.voltsNow() : o.semis / 12.f;
		return s.present;
	}
	/** The whole semitone `act` snapped to, which a quantizer detuned by
	cents cannot give back by rounding what it sounds. */
	virtual int noteActed(float semis) { return wholeOf(semis); }
	int bundle(float* v) override {
		v[0] = out / 12.f;
		return 1;
	}
	int litSemis(int sub) override { return wholeOf(out); }
};

} // namespace rig
