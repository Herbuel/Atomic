// Eco's options, the one table. Eco is the code's name for what the menu calls
// the Optimizer. Every strategy that trades exactness for CPU is one line of
// ECO_OPTIONS below, and the setters a troubleshooting tool would use
// (`setEcoOpt`, `EcoSettings`, Bracket.hpp), an older save's load
// (`Member::ecoFromJson`) and the question a member's code asks (`Member::ecoOn`) are all made from it, so a
// new strategy is its line here and its use site, and nothing else. Included
// by Member.hpp; it names no window and no engine.
#pragma once

#include <cstdint>

namespace rig {

/** Whether this build has Eco at all. A release built with
`make ATOMIC_ECO=0` has none: no menu item, and every question a member
asks (`Member::eco`, `Member::ecoOn`) is false at compile time, so the
branches behind it are not even built. What a save carries of Eco is still
read and written back unchanged, never acted on: a patch passing through
such a build and back into one with Eco keeps the switches it was saved
with, which dropping them would quietly lose, and a build without Eco
plays the exact engine whatever the patch says. */
#ifdef ATOMIC_NO_ECO
constexpr bool ECO_BUILT = false;
#else
constexpr bool ECO_BUILT = true;
#endif

/** Eco's options, a line each: the name the code asks it by (`ECO_name`),
the key an older save may carry it under, its label and its tip for a
troubleshooting tool to show, and its default, how every member plays it
unless such a tool moves it (no menu shows them). A key is saved only
while its option is moved off the default, so a save made before the option
existed reads the default, and a save with every option at its default is the
save it was. A key, once saved by a release, keeps its name and its meaning;
a new option is appended at the end, since its place is its bit. */
#define ECO_OPTIONS(OPTION)                                                                                                  \
	OPTION(LINE, "ecoLine", "Straight-line saws", "In Eco, a saw on a straight CRV is drawn as a line between its edges.", \
	       true)                                                                                                         \
	OPTION(PREDICT, "ecoPredict", "Prediction",                                                                          \
	       "In Eco, a rig left alone for a moment plays on without its usual checks, and is exact again at a touch.", true)  \
	OPTION(CONTROL, "ecoControl", "Control rate",                                                                        \
	       "In Eco, a slow ramp (a walk under twenty steps a second) is worked out every 16 samples and held between; "  \
	       "steps, triggers and touches still land on their sample.",                                                   \
	       true)                                                                                                         \
	OPTION(SLEEP, "ecoSleep", "Sleep between events",                                                                    \
	       "In Eco, a SEQ with nothing due sleeps until its next step, pulse or stair, and the rig with it; "            \
	       "a touch or a cable still wakes it on its sample.",                                                          \
	       true)                                                                                                         \
	OPTION(LONG, "ecoLong", "Long stairs",                                                                               \
	       "In Eco at Control rate, a slow ramp is worked out every 64 samples, where it stands at the middle of "      \
	       "each, rather than every 16; steps, triggers and touches still land on their sample.",                       \
	       true)                                                                                                         \
	OPTION(RING, "ecoRing", "Ring table",                                                                                \
	       "In Eco with Prediction, the ring a saw's edge leaves in its band-limit is read from a table, a hair "       \
	       "off what working it out gives; a touch still plays it whole on its sample.",                                \
	       true)                                                                                                         \
	OPTION(REST, "ecoRest", "Resting SEQs",                                                                              \
	       "In Eco at Control rate, a SEQ holding its stair sits out a wake another module asked for, its lanes "       \
	       "kept lit; a touch, a cable, a step or a trigger still wakes it on its sample.",                             \
	       true)

enum EcoOpt : int {
#define ECO_ENUM(name, key, label, tip, byDefault) ECO_##name,
	ECO_OPTIONS(ECO_ENUM)
#undef ECO_ENUM
	ECO_OPTION_COUNT
};

struct EcoOption {
	const char* key;
	const char* label;
	const char* tip;
	bool byDefault;
};
constexpr EcoOption ECO_OPTION[ECO_OPTION_COUNT] = {
#define ECO_ROW(name, key, label, tip, byDefault) {key, label, tip, byDefault},
    ECO_OPTIONS(ECO_ROW)
#undef ECO_ROW
};

/** A set of options, a bit each, set where the option is moved off its
default, so no bit set is every option as it was. */
using EcoOpts = uint32_t;
static_assert(ECO_OPTION_COUNT <= 32, "Eco's options are a bit each of one word");
constexpr EcoOpts ecoBit(EcoOpt o) { return EcoOpts(1) << o; }

/** Control rate's stair (`ECO_CONTROL`): a held walk reads its along afresh
this many frames after it last did (Seq.cpp, `controlWork`). */
constexpr int ECO_STAIR = 16;
/** Long stairs (`ECO_LONG`): a held walk's stair, read at its middle
(Seq.cpp, `stairFrames`, `stairAhead`). */
constexpr int ECO_LONG_STAIR = 64;
} // namespace rig
