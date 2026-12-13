// Atomic, a VCV Rack plugin. Copyright (C) 2026 Jakub Ciupinski.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Engine.hpp"
#include <cstring>

/** The rig, computed. One member does the work for all of them: the leftmost
module of the run, the host. It walks the expander pointers once
to learn who its members are, parses them into the tree, keeps both until
the topology epoch moves, and every sample decides whether anything changed.
When something did, it evaluates the tree in rig order and every member's
jacks, lights and screen atomics are written by that. Nothing is passed
between modules and nothing waits a sample: the rig resolves where it
stands.

Deciding whether anything changed is three things and no more, and none of
them asks a module how it behaves. The tick subscribers go first: the short
list of members with state of their own to advance, a clock's ramp or a
glide, which is asked for after every wake (`retick`). Then the watch
table, one flat sweep of every number arriving from outside: every channel
of every connected jack every sample, every param every control period.
Then the pokes, for what the user interface has written behind the rig's
back, behind a bell that says whether there can be any. Anything the sweep marks is given its own sample of private work as
well, so a module that was not subscribed cannot miss an edge on a jack that
has only just moved. */

namespace rig {

static std::atomic<uint32_t> epoch{1};
static std::atomic<uint32_t> cables{1};
static std::atomic<uint32_t> bell{1};

uint32_t topology() {
	return relaxed(epoch);
}
void bumpTopology() {
	epoch.fetch_add(1, std::memory_order_relaxed);
}
uint32_t wiring() {
	return relaxed(cables);
}
void bumpWiring() {
	cables.fetch_add(1, std::memory_order_relaxed);
}
uint32_t rung() {
	return bell.load(std::memory_order_acquire);
}
void ring() {
	bell.fetch_add(1, std::memory_order_release);
}


/** The table, written down. A port's voltages are a plain array inside the
module and a param's value a plain float, so a pointer into either is good
for that module's life; only the membership and the cables can move them,
and each of those has an epoch of its own. */
void Host::buildWatch() {
	jacks.clear();
	knobs.clear();
	buttons.clear();
	rests.clear();
	counts.clear();
	liveCounts.clear();
	for (Member* m : members) {
		m->wired();
		for (size_t i = 0; i < m->inputs.size(); i++) {
			Input& in = m->inputs[i];
			// Every jack's channel count, cabled or not: it is a byte, it is
			// swept on the control period, and it is what tells the table a
			// cable has arrived without trusting anybody to have said so. The
			// wiring epoch makes that immediate rather than true. A cabled
			// jack's count is swept every sample with its volts: a cable that
			// grows from one channel to eight carries its new channels from
			// the sample it grows, where a count swept with the params would
			// leave them unwatched for up to a control period, and the gated
			// rig would hear a Trg's new rings late and the ungated one not.
			// An empty jack's is swept with the params, which is what notices
			// a cable arriving.
			const int ch = (int)in.getChannels();
			(ch > 0 ? liveCounts : counts).push_back(ChanWatch{&in.channels, (uint8_t)ch, m});
			if (ch <= 0)
				continue; // no cable, no voltage to sweep, no cost
			for (int c = 0; c < std::min(ch, m->channelsHeard((int)i)); c++)
				jacks.push_back(Watch{&in.voltages[c], in.voltages[c], m});
		}
		for (size_t i = 0; i < m->params.size(); i++) {
			if (!m->watches((int)i))
				continue;
			ParamQuantity* q = i < m->paramQuantities.size() ? m->paramQuantities[i] : nullptr;
			const bool edge = q && !q->randomizeEnabled; // a momentary button: see Watch
			(edge ? buttons : knobs).push_back(Watch{&m->params[i].value, m->params[i].value, m});
			if (m->restsOn((int)i))
				rests.push_back(Watch{&m->params[i].value, m->params[i].value, m});
		}
	}
}

/** Whether every setting of `m` stands as the table last saw it, for the
quiet check. */
static bool sweptStands(const Member* m, const std::vector<Watch>& table) {
	for (const Watch& w : table)
		if (w.owner == m && *w.at != w.last)
			return false;
	return true;
}

/** Who wants the sample tick. What a member answers by is its own state,
which only its own code moves, its jacks and its settings; so after a wake
that swept no knob and wrote no table (`all` false) only the members whose
code ran on this sample (`worked`) are asked, the others standing as they
answered, and the list is written again only if an answer moved, in the
members' order as ever. A long rig with one end awake asked every member
at every wake, a virtual call each. A new table, a parse, a reset and the
control period ask everybody, which is where a cable arriving and a knob a
hand moved are seen: a setting moved between two looks of the table is the
table's to find, as it is in a rig that sleeps. Under the quiet check a
member left out with its settings as the table saw them is asked anyway,
and counted where it would have answered otherwise. */
void Host::retick(bool all) {
	bool moved = all;
	for (Member* m : members) {
		if (!all && !m->worked) {
			if (tree::checkQuiet && m->wantsTick() != m->subscribed && sweptStands(m, knobs) && sweptStands(m, buttons) &&
			    tree::quietBroken++ < 5)
				fprintf(stderr, "checkQuiet: a tick left unasked would have moved %s %d\n", m->nodeName().c_str(), m->place + 1);
			continue;
		}
		const bool wants = m->wantsTick();
		moved = moved || wants != m->subscribed;
		m->subscribed = wants;
	}
	if (!moved)
		return;
	tickers.clear();
	for (Member* m : members)
		if (m->subscribed)
			tickers.push_back(m);
}

/** A member's own sample, once a frame however many ask for it: the tick, a
stir, a restart. What it answers. */
static inline bool tick(Member* m, const Module::ProcessArgs& args) {
#ifdef ATOMIC_DEV
	ticked++;
#endif
	m->worked = true;
	m->tickedAt = args.frame;
	return m->everySample(args);
}

/** For the quiet check: a member at rest asked anyway, and whether it asked
for a wake or moved a jack, which a sample it rested through must not. */
static bool restBroken(Member* m, const Module::ProcessArgs& args) {
	std::vector<float> before;
	for (Output& o : m->outputs)
		before.insert(before.end(), o.voltages, o.voltages + PORT_MAX_CHANNELS);
	bool broken = tick(m, args);
	size_t k = 0;
	for (Output& o : m->outputs)
		for (int c = 0; c < PORT_MAX_CHANNELS; c++)
			broken = broken || std::memcmp(&before[k++], &o.voltages[c], sizeof(float)) != 0;
	return broken;
}

/** A member the sweep has found moving, marked once however many of its
numbers moved. */
static inline void stir(Member* m, std::vector<Member*>& stirs) {
	if (!m->stirred) {
		m->stirred = true;
		stirs.push_back(m);
	}
}
/** One table swept: every number that moved takes its new value and stirs
its owner. One loop, no virtual calls, nothing but the comparison. */
template <typename W>
static inline bool sweep(std::vector<W>& table, std::vector<Member*>& stirs, bool settings = false) {
	bool any = false;
	for (W& w : table) {
		const auto v = *w.at;
		if (v == w.last)
			continue;
		w.last = v;
		any = true;
		if (settings)
			w.owner->settingsMove();
		stir(w.owner, stirs);
	}
	return any;
}

/** The RIG whose molecule the rig hosted by `self` stands in, or none: the
bonds walked leftward from the host, each read from both its ends as a rig's
own are (`bondedRight`), over the members of the sections before mine and the
GAPs between them, to the RIG that starts the molecule; a bypassed module
ends it, as it ends the RIG's own walk (`RigCore::eachInMolecule`). Walked
only when the topology has moved, which every module of ours rings for,
the bonders too. */
static Recaller* recallerLeftOf(Member* self) {
	Module* at = self;
	for (int guard = 0; guard < 4096; guard++) {
		Module* l = at->leftExpander.module;
		if (!l || l->rightExpander.module != at || l->isBypassed())
			return nullptr;
		if (Recaller* r = dynamic_cast<Recaller*>(l))
			return r;
		if (!isFamily(l) && !(isBonder(l) && bondsToLeft(l)))
			return nullptr;
		at = l;
	}
	return nullptr;
}

void Host::meet(Member* self, int64_t frame) {
	Recaller* r = recallerLeftOf(self);
	if (r == recaller && (!r || r->born == recallerBorn))
		return;
	recaller = r;
	recallerBorn = r ? r->born : 0;
	recallerMet = frame;
	askOwed = r != nullptr;
	askTaken = restartsTaken = 0;
}

bool Host::takeAsk() {
	if (!recaller || !(askOwed || relaxed(recaller->askedNow) != askTaken))
		return false;
	bool restart = false;
	if (!recaller->answer(members, recallerMet, askTaken, restartsTaken, restart))
		return false; // the bank is held: the next sample asks again
	askOwed = false;
	restartOwed = restartOwed || restart;
	return true;
}

void Member::process(const ProcessArgs& args) {
	// Who hosts is settled by the pointers, so it is worked out once and kept
	// until the topology moves; the sample of a member that hosts nothing is
	// then two loads and a return, and so that it is no more, with no
	// register saved for work it will not do, the rest is kept out of line.
	if (topology() == knownEpoch && !host)
		return;
	hostOrMoved(args);
}

void Member::hostOrMoved(const ProcessArgs& args) {
	const bool slow = (args.frame % CONTROL_PERIOD) == 0;
	const uint32_t now = topology();
	const bool moved = now != knownEpoch;
	if (!moved && host && host->dozes(args.frame)) {
#ifdef ATOMIC_DEV
		dozed++;
#endif
		return; // Eco's sleep: nothing the rig would do on this sample
	}
	if (moved) {
		knownEpoch = now;
		// A bypassed module of ours is no member of any rig: it splits the
		// rig hard where it stands, two rigs that know nothing of each other
		// (`inRig`). Rack steps no bypassed module, so one is never the host.
		Module* left = leftExpander.module;
		// A module that has stopped hosting must not keep a vector of nodes
		// that may point at modules now deleted, so it keeps no rig at all.
		if (inRig(left) && bondedRight(left) == this)
			host.reset();
		else if (!host) {
			host.reset(new Host);
			host->bond(this);
		}
		else if (host->regrouped(this))
			host->bond(this);
		if (host)
			host->meet(this, args.frame);
		// Woken either way: a wake reads the neighbours as they stand (an
		// Atn alone or not), which a move beside the rig changes with its
		// parse unchanged.
		wake();
	}
	if (!host)
		return;
	// What a RIG asks of my rig, made here, on my thread, before anything of
	// this sample reads a param: the parse's question below, the sweep, a
	// member's own sample.
	const bool recalled = host->takeAsk();
	host->askedNow = recalled;
	// A member whose setting is a change of the parse has its rig parsed
	// again, here and nowhere else: no bump, which would ring every other
	// rig. Asked on the control period while the topology stands; on a
	// sample it moved `regrouped` has asked the same of the members standing
	// now, with the params as they were before the ask, so it is asked again
	// only if an ask was answered.
	// And on any sample a Seq's drive cable carries another count of
	// channels, its playheads (`Seq::headsWanted`): asked here, at the head
	// of the sample, since a parse falling on that sample for any other
	// reason reads the count as it stands then, and a reparse is silent.
	bool counted = false;
	for (Member* m : host->pooled)
		counted = counted || m->headsStale();
	if (moved ? recalled : slow || counted)
		for (Member* m : host->members)
			if (m->parseStale()) {
				host->bond(this); // a fresh table, which stirs the whole rig
				break;
			}
	host->sample(args, slow); // nobody else hosts this rig
	// Every member's jacks lit, by the host, after the rig is computed: the
	// host is the one thread that writes them, so it sees every sample they
	// carry, where a member looking at its own jacks in its own process, on
	// another of Rack's threads perhaps, could read them before or after
	// this sample's wake and miss a trigger one sample long (`JackGlow`).
	// A member none of whose code ran on this sample (`Node::worked`) has
	// written no jack, and its light is told so, or, on a sample where such
	// a light does nothing, not asked at all: an idle rig of ten passed ten
	// lights a sample for nothing.
	const bool looks = JackGlow::looksUnwritten(args.frame);
	for (Member* m : host->members) {
		if (!m->hidden && (m->worked || looks))
			m->tickJacks(m, args, m->worked);
		m->worked = false;
	}
}

bool Host::regrouped(Member* self) {
	walked.clear();
	walked.push_back(self);
	self->pushHeads(walked, false);
	for (Member* m = bondedRight(self); m; m = bondedRight(m)) {
		walked.push_back(m);
		m->pushHeads(walked, false);
	}
	if (walked != members)
		return true;
	for (Member* m : walked)
		if (m->parseOwed.load(std::memory_order_acquire) || m->parseStale())
			return true;
	return false;
}

void Host::bond(Member* self) {
	parses++;
	members.clear();
	nodes.clear();
	tickers.clear();
	jacks.clear();
	knobs.clear();
	buttons.clear();
	rests.clear();
	counts.clear();
	liveCounts.clear();
	knownWiring = 0; // whatever the cables are doing, the table is stale
	bellKnown = false;
	// The run, and room for the most it can grow to with every playhead a
	// cable can add (`pushHeads`), so a channel count moving while the patch
	// plays bonds again and allocates nothing.
	walked.clear();
	walked.push_back(self);
	for (Member* m = bondedRight(self); m; m = bondedRight(m))
		walked.push_back(m);
	size_t most = 0, heads = 0, ins = 0, ps = 0;
	for (Member* m : walked) {
		const size_t k = 1 + (size_t)m->headsMost();
		most += k;
		heads += k - 1;
		ins += k * m->inputs.size();
		ps += k * m->params.size();
	}
	members.reserve(most);
	nodes.reserve(most);
	walked.reserve(most);
	if (heads > 0) {
		jacks.reserve(ins * PORT_MAX_CHANNELS);
		counts.reserve(ins);
		liveCounts.reserve(ins);
		knobs.reserve(ps);
		buttons.reserve(ps);
		rests.reserve(ps);
	}
	driven.clear();
	driven.reserve(walked.size());
	pooled.clear();
	pooled.reserve(walked.size());
	for (Member* m : walked) {
		if (heads > 0)
			m->roomForHeads(most);
		members.push_back(m);
		if (m->pushHeads(members, true) > 0)
			driven.push_back(m);
		if (m->headsMost() > 0)
			pooled.push_back(m);
	}
	// What was owed is paid by this parse; anything owed after it rings again.
	for (Member* m : members)
		m->parseOwed.exchange(false, std::memory_order_acquire);
	// The tree is parsed on the same trigger as the member list and kept as
	// long: the graph does not change shape while the patch plays, only
	// values move through it.
	nodes.assign(members.begin(), members.end());
	// Room for what the parse and the wakes after it work in, made here,
	// once for a rig no longer than before: a bond on a hand's change (an
	// ACROSS flipped) and the fine group worked out after it then allocate
	// nothing on the audio thread.
	Member::behindScratch().reserve(most);
	fine.reserve(most);
	stirs.reserve(most);
	tickers.reserve(most);
	restarts.reserve(most);
	tree::build(nodes);
	// A member whose row is decided by what the parse finds (an Atn standing
	// alone in its rig, `Atn::standaloneWanted`) asks for another at once, so
	// no wake plays the row it has just left. An Atn decides by what its
	// right reads of it, so a change runs leftwards one Atn a parse: four
	// unlit Atns before a Seq took four, and with a bound of three the
	// leftmost stood out of the Seq's block until the control period's look
	// at `parseStale` found it, the block a step short meanwhile. As many
	// parses as members settle any row; the bound is only a guard.
	for (size_t again = 0; again < members.size(); again++) {
		bool stale = false;
		for (Member* m : members)
			stale = stale || m->parseStale();
		if (!stale)
			break;
		tree::build(nodes);
	}
	fineStale = true; // the group is worked out afresh on the next wake for it
	// What the bracket asks of the rig is the parse's, not the wake's: which
	// nodes a RESET restarts, and so whether there is anything to sync.
	restarts.clear();
	for (tree::Node* n : nodes)
		if (n->traits & tree::T_RESTART)
			restarts.push_back(static_cast<Member*>(n));
	lines.reserve(most);
	linesWas.reserve(most);
	linesKnown = false;
	bracketOff = bracketResettable = -1;
}

/** Whether the engine rests after this sample, the last of the block it is
stepping: Rack steps a block and then stands still until the next is asked
for, and a frame is drawn in between far more often than not, so what stands
published then is what a screen sees. Asked of the engine stepping me, once
a block: its frames only move forward, so a frame inside the block last asked
is in that block still. The headless tests step the rigs themselves and say
where their block ends (`blockLast`). */
#ifdef ATOMIC_DEV
thread_local int64_t blockLast = -1;
thread_local double predictQuiet = -1.0;
thread_local bool leanOff = false;
thread_local long long leanTicked = 0;
thread_local long long dozed = 0;
thread_local long long ticked = 0;
thread_local long long ringPlayed = 0;
#endif
bool Host::blockEnds(int64_t frame) {
	if (frame >= blockFrom && frame < blockTo)
		return frame + 1 >= blockTo;
	if (const Context* c = contextGet())
		if (engine::Engine* e = c->engine) {
			blockFrom = e->getBlockFrame();
			blockTo = blockFrom + e->getBlockFrames();
			return frame + 1 >= blockTo;
		}
#ifdef ATOMIC_DEV
	return frame >= blockLast;
#else
	return true;
#endif
}

void Host::sample(const Module::ProcessArgs& args, bool slow) {
	dozeUntil = 0;
	// What the hidden members hear of the members that brought them, before
	// the table is read or anybody ticks: their jacks are then ordinary
	// jacks, watched as any are.
	for (Member* m : driven)
		m->mirror(slow);
	const uint32_t wire = wiring();
	bool fresh = false;
	if (wire != knownWiring) {
		knownWiring = wire;
		buildWatch();
		retick(true);
		fresh = true;
	}

	bool wake = !ran;
	stirs.clear();
	// The subscribers first. What one of them advances can itself be a
	// number in the table, so the sweep below sees this sample's value and
	// there is no second mechanism here: being ticked is simply how some
	// entries get new values.
	// A wake asked only for a writer's ramp (`fineTick`) runs only the
	// readers that play it, and nothing else may have asked.
	bool coarse = false;
	auto ask = [&](Member* m) {
		if (tick(m, args)) {
			if (m->fineTick)
				m->markRamp();
			else
				m->markDirty();
			wake = true;
			coarse = coarse || !m->fineTick;
		}
	};
	for (Member* m : tickers)
		// At rest nothing of its own moves on this sample (`restUntil`),
		// unless the table is new: a cable that arrived on this sample
		// stands in it at the volts it came with, and stirs nobody.
		if (fresh || args.frame >= m->restUntil)
			ask(m);
	// A setting a rest stands on has moved: its member is asked after all,
	// on the sample, as it read the setting itself while it was asked every
	// sample.
	for (Watch& w : rests) {
		const float v = *w.at;
		if (v == w.last)
			continue;
		w.last = v;
		if (w.owner->subscribed && w.owner->tickedAt != args.frame)
			ask(w.owner);
	}
	// The table, and the buttons beside it, because a press is an edge and
	// an edge missed is a trigger that never happened.
	sweep(jacks, stirs);
	sweep(buttons, stirs, true);
	// A count that moved under a cable that stayed: other channels now.
	bool rewire = sweep(liveCounts, stirs);
	if (slow) {
		sweep(knobs, stirs, true);
		rewire |= sweep(counts, stirs);
	}
	// The pokes and the bracket's RESET, looked for only when the bell has
	// rung since the last look: every write of either flag rings it (`rung`).
	// A RESET pressed, or a restart a RIG asked for with the ask just
	// answered (`takeAsk`, which needs no bell: it is this host's own),
	// restarts every node it restarts, nearest the right end first.
	bool synced = restartOwed;
	restartOwed = false;
	const uint32_t bellNow = rung();
	const bool bell = bellNow != knownBell || !bellKnown;
	if (bell) {
		knownBell = bellNow;
		bellKnown = true;
		// Eco moved, on, off or an option: every member wakes on this
		// sample, so none sleeps on through a switch to the exact engine.
		if (tellEco())
			for (Member* m : members)
				stir(m, stirs);
		for (Member* m : members)
			if (taken(m->poke)) {
				m->settingsMove();
				stir(m, stirs);
			}
		for (Member* m : members)
			if (taken(m->resetAsked))
				synced = true;
	}
	// The frame the rig started on, its first sample or a reset taken, for a
	// RIG to my left telling a start's own pulse from the patch's
	// (`RigCore::echoOfStart`).
	if (synced || !ran)
		for (Member* m : members)
			m->startedAt.store(args.frame, std::memory_order_relaxed);
	if (synced)
		for (size_t i = restarts.size(); i-- > 0;) {
			Member* r = restarts[i];
			r->worked = true;
			// A subscriber at rest is asked first, as it was before its
			// restart on every sample it was asked.
			if (r->subscribed && r->tickedAt != args.frame && tick(r, args))
				r->markDirty();
			r->onRestart();
			r->settingsMove();
			stir(r, stirs);
		}
	// A Clock's RESET jack is the Clock's own business: it sends the reset to
	// the Seqs of its group in what it sends them (`Count::resets`), whatever
	// cable clocks them, in the wake its jack makes.
	if (rewire) {
		buildWatch();
		fresh = true;
	}
	// A table just written down reads every number as unchanged, because it
	// has only this moment written them down. So the first sample after one
	// is built stirs the whole rig: whatever was already standing in a jack
	// when the cable arrived is new to everybody, and the same is true of the
	// very first sample a rig ever computes.
	if (fresh || !ran)
		for (Member* m : members) {
			m->settingsMove();
			stir(m, stirs);
		}
	// Everything the sweep marked: dirty, and given its own sample of
	// private work if it was not subscribed, so an edge arriving at a jack
	// of a sleeping module is seen on the sample it arrives.
	for (Member* m : stirs) {
		m->stirred = false;
		m->markDirty();
		wake = true;
		if (m->tickedAt != args.frame)
			tick(m, args);
	}
	// Under the quiet check a subscriber still at rest, which nothing of
	// its own has asked on this sample, is asked anyway.
	if (tree::checkQuiet)
		for (Member* m : tickers)
			if (m->tickedAt != args.frame && restBroken(m, args) && tree::quietBroken++ < 5)
				fprintf(stderr, "checkQuiet: %s %d at rest had something to say at frame %lld\n", m->nodeName().c_str(),
				        m->place + 1, (long long)args.frame);
	if (!wake) {
		// The run of wakes has ended on a late one: its look, now.
		if (looksOwed) {
			looksOwed = false;
			tree::look(nodes);
		}
		if (slow)
			retick(true); // a wake asks after it instead
		bracketLines(args); // a comparison owed by a wake that came before it was due
		dozeUntil = dozeFrom(args);
		return;
	}

	// Eco's prediction: any touch ends it here, on the sample it is seen.
	predict(args, fresh || synced || bell || askedNow || !stirs.empty() || !ran);
	// A sample that swept no knob, rebuilt no table and took no reset: what
	// it marked is all that moved. Then a wake asked for the ramps alone is
	// the fine group's, and one asked for more still leaves each node its
	// own answer to whether more than its ramp moved (`tree::evaluate`).
	// Predicting, the control period's sweep that found nothing moved (else
	// it would have ended the prediction above) is such a sample too.
	const bool plain = ran && !fresh && !synced && (!slow || predicting);
	const bool fineOnly = plain && !coarse && stirs.empty();
	if (fineOnly && fineStale) {
		fineStale = false;
		tree::fineGroup(nodes, fine);
	}
	ran = true;
	// A wake on the sample after a wake is one of a run, a cable at audio
	// rate or a ramp played every sample, and what it would publish is a
	// sample old before any screen is drawn: it is late, its publish left to
	// the look that ends the run (above), the control period or the block,
	// whichever comes first. So a rig that wakes now and then publishes
	// every wake as it always did, the first wake of a run does, and nothing
	// is owed when the engine rests or when the control period's own
	// measurements are taken on the sample after its last.
	// Predicting, the screens are handed a look every `DOZE_LOOK` samples
	// instead, and still whenever the engine rests, and the run coasts
	// between.
	const int look = predicting ? DOZE_LOOK : Member::CONTROL_PERIOD;
	const bool late = args.frame == wokeAt + 1 && (args.frame + 1) % look != 0 && !blockEnds(args.frame);
	wokeAt = args.frame;
	looksOwed = late;
	// A wake that is not late evaluates, and what it leaves may coast.
	if (!late)
		coastHeld = false;
	// Predicting, a wake that could not coast holds back only itself: its
	// walks cross a place or land many times a look, each one sample's
	// evaluation, and the run coasts again on the next.
	if (tree::evaluate(nodes, args, fineOnly, plain, late, predicting ? nullptr : &coastHeld))
		fineStale = true;
	linesOwed = true;
	bracketLines(args);
	// A wake is what changes who has state to advance: a clock told to run,
	// a glide set going, a pulse just fired.
	retick(!plain);
}

bool Host::tellEco() {
	bool on = false;
	EcoOpts opts = 0;
	for (Member* m : members) {
		on = on || m->ecoCarried.load(std::memory_order_relaxed);
		opts |= m->ecoOptsCarried.load(std::memory_order_relaxed);
	}
	bool moved = false;
	for (Member* m : members) {
		moved = moved || m->ecoRig != on || m->ecoOptsRig != opts;
		m->ecoRig = on;
		m->ecoOptsRig = opts;
	}
	return moved;
}

/** Whether my rig predicts on this sample: in Eco with the prediction on,
and nothing touched for `QUIET_SECONDS`, so a hand dragging a knob a frame
at a time, or a cable being patched, never leaves the exact engine between
two of its moves, and the rig settles into the prediction a moment after the
hand has gone. The members hear only when it flips. */
void Host::predict(const Module::ProcessArgs& args, bool touched) {
	bool now = false;
	if (!members.empty() && members[0]->ecoOn(ECO_PREDICT)) {
		if (touched)
			quietFrom = args.frame;
		double quiet = QUIET_SECONDS;
#ifdef ATOMIC_DEV
		if (predictQuiet >= 0.0)
			quiet = predictQuiet;
#endif
		now = (double)(args.frame - quietFrom) >= quiet * (double)args.sampleRate;
	}
	if (now == predicting)
		return;
	predicting = now;
	coastHeld = false;
	bool lean = now;
#ifdef ATOMIC_DEV
	lean = lean && !leanOff;
#endif
	for (Member* m : members) {
		m->predictNow = now;
		m->leanNow = lean;
	}
}

/** Eco's sleep (`ECO_SLEEP`, notes/eco-ledger.md), asked at the end of a
sample that woke nobody: the frame up to which a sample whose tables stand
does nothing. Every subscriber resting past it (`restUntil`), so no tick is
asked; before the next control period, whose sweep and lights' look are a
sample of the rig's, and never the sample after a look, which the lights
also see (`JackGlow::looksUnwritten`); before a comparison owed to the
bracket falls due; and nothing a member's sample brings, no hidden member
to mirror, no restart and no look owed. Not under the quiet check, which
asks every resting member on every sample and must find it so. */
int64_t Host::dozeFrom(const Module::ProcessArgs& args) const {
	static_assert(JackGlow::JACK_LOOK == Member::CONTROL_PERIOD, "the lights' look is the control period's sample");
	const int64_t f = args.frame;
	if (tree::checkQuiet || members.empty() || !members[0]->ecoOn(ECO_SLEEP) || !driven.empty() || restartOwed || looksOwed ||
	    f % Member::CONTROL_PERIOD == 0)
		return 0;
	int64_t until = f - f % Member::CONTROL_PERIOD + Member::CONTROL_PERIOD;
	for (const Member* m : tickers)
		until = std::min(until, m->restUntil);
	if (linesOwed)
		until = std::min(until, linesDue);
	return until;
}

/** Whether a sample is the rig's to sleep through (`dozeUntil`): before the
frame, and nothing the host watches moved since the sample that said so,
no cable, no bell, no RIG's ask, no jack, button or channel count, no
setting a rest stands on. What moved is left to the sample's own sweep,
which takes it as ever. */
template <typename W>
static bool stands(const std::vector<W>& table) {
	for (const W& w : table)
		if (*w.at != w.last)
			return false;
	return true;
}
bool Host::dozes(int64_t frame) const {
	return frame < dozeUntil && wiring() == knownWiring && rung() == knownBell &&
	       !(recaller && (askOwed || relaxed(recaller->askedNow) != askTaken)) && stands(rests) && stands(jacks) &&
	       stands(buttons) && stands(liveCounts);
}

/** The SYNC on the bracket is only a light, so the walks are compared at most
every `LINES_MS` of samples rather than after every wake, which a rig of Seqs
at audio rate, landing on nearly every sample, felt: a walk that moved is told the members up to that much later.
The first wake after a parse and the first at a new sample rate compare at
once, and a comparison owed when it falls due is made on that sample, a wake
or not, since a walk moves only in a wake and stands as it was left. */
static constexpr int LINES_MS = 20;

void Host::bracketLines(const Module::ProcessArgs& args) {
	if (!linesOwed)
		return;
	if (args.sampleRate != linesRate) {
		linesRate = args.sampleRate;
		linesEvery = std::max(1, wholeOf(args.sampleRate) * LINES_MS / 1000);
	}
	else if (linesKnown && args.frame < linesDue)
		return;
	linesOwed = false;
	linesDue = args.frame + linesEvery;
	// Whether anything is off the line, for the bracket: two or more walks of
	// one count standing as no Sync could leave them (`inLine`). Told the
	// members only when it moves, and once after every parse.
	lines.clear();
	for (Member* r : restarts) {
		WalkLine l;
		if (r->lineOf(l))
			lines.push_back(l);
	}
	// `inLine` is a function of the walks alone, and a walk moves only when
	// it lands, so a wake that leaves every walk where it was keeps the last
	// answer rather than comparing every pair again, which a rig of nine
	// Seqs on a running Clock felt.
	if (!linesKnown || !sameWalks(lines, linesWas)) {
		linesOff = !inLine(lines);
		linesWas = lines;
		linesKnown = true;
	}
	const bool off = linesOff;
	const bool resettable = !restarts.empty();
	if ((int)off != bracketOff || (int)resettable != bracketResettable) {
		bracketOff = off;
		bracketResettable = resettable;
		for (Member* m : members) {
			m->rigOffNow.store(off, std::memory_order_relaxed);
			m->rigResettableNow.store(resettable, std::memory_order_relaxed);
		}
	}
}

} // namespace rig
